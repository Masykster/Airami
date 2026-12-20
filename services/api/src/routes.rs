use std::sync::atomic::Ordering;
use std::sync::Arc;

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{Query, State};
use axum::http::{header, HeaderMap, HeaderValue, Method, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post};
use axum::{Json, Router};
use serde::{Deserialize, Serialize};
use serde_json::json;
use tower_http::compression::CompressionLayer;
use tower_http::cors::CorsLayer;
use tower_http::services::{ServeDir, ServeFile};

use crate::config::{constant_time_eq, MIN_DATASET_ROWS, OFFLINE_AFTER_S, SESSION_GAP_S};
use crate::db::{dataset_to_csv, history_to_csv, session_progress, summarize_history};
use crate::state::AppState;
use crate::telemetry::{now_unix_s, WsMessage, LABELS};

fn require_auth(state: &AppState, headers: &HeaderMap) -> Result<(), Response> {
    if let Some(expected) = &state.config.control_password {
        let provided = headers
            .get("x-control-password")
            .and_then(|v| v.to_str().ok())
            .unwrap_or("");
        if !constant_time_eq(provided, expected) {
            return Err((
                StatusCode::UNAUTHORIZED,
                Json(json!({ "error": "Invalid or missing control password" })),
            )
                .into_response());
        }
    }
    Ok(())
}

fn parse_range_s(raw: Option<&str>) -> f64 {
    match raw.unwrap_or("1h") {
        "15m" => 900.0,
        "1h" => 3600.0,
        "6h" => 21_600.0,
        "24h" => 86_400.0,
        "7d" => 604_800.0,
        _ => 3600.0,
    }
}

fn parse_source(raw: Option<&str>) -> Option<&'static str> {
    match raw {
        Some("device") => Some("device"),
        Some("sim") => Some("sim"),
        Some("all") | None => None,
        _ => None,
    }
}

pub fn build_router(state: Arc<AppState>) -> Router {
    let origins: Vec<HeaderValue> = state
        .config
        .cors_origins
        .iter()
        .filter_map(|o| HeaderValue::from_str(o).ok())
        .collect();

    let cors = CorsLayer::new()
        .allow_origin(origins)
        .allow_methods([Method::GET, Method::POST, Method::OPTIONS])
        .allow_headers([header::CONTENT_TYPE, header::HeaderName::from_static("x-control-password")]);

    let mut router = Router::new()
        .route("/api/health", get(health))
        .route("/api/status", get(status))
        .route("/api/live", get(live))
        .route("/api/history", get(history))
        .route("/api/history.csv", get(history_csv))
        .route("/api/simulator", post(set_simulator))
        .route("/api/command", post(command))
        .route("/api/dataset", get(dataset_summary))
        .route("/api/dataset.csv", get(dataset_csv))
        .route("/api/recording", post(set_recording))
        .route("/api/dataset/export", post(export_dataset))
        .route("/api/dataset/discard", post(discard_label))
        .route("/api/model", get(model_info))
        .route("/api/model/synthetic", post(model_generate_synthetic))
        .route("/api/model/train", post(model_train))
        .route("/api/model/edge.py", get(model_edge_download))
        .route("/api/model/export-edge", post(model_edge_export))
        .route("/api/assistant/context", get(assistant_context))
        .route("/api/assistant", post(assistant_chat))
        .route("/ws", get(ws_handler))
        .layer(CompressionLayer::new())
        .layer(cors)
        .with_state(state.clone());

    if let Some(dist) = &state.config.web_dist {
        if dist.is_dir() {
            let index = dist.join("index.html");
            let serve = ServeDir::new(dist)
                .append_index_html_on_directories(true)
                .fallback(ServeFile::new(index));
            router = router.fallback_service(serve);
        }
    }

    router
}

async fn health(State(state): State<Arc<AppState>>) -> impl IntoResponse {
    let st = state.status().await;
    Json(json!({
        "ok": true,
        "server_ts": now_unix_s(),
        "mqtt_connected": st.mqtt_connected,
        "ml_online": st.ml_online,
        "ws_clients": st.ws_clients,
    }))
}

async fn status(State(state): State<Arc<AppState>>) -> impl IntoResponse {
    let st = state.status().await;
    let metrics = state.cached_metrics.read().await.clone();
    Json(json!({
        "server_ts": now_unix_s(),
        "status": st,
        "metrics": metrics,
    }))
}

#[derive(Deserialize)]
struct LiveQuery {
    source: Option<String>,
}

async fn live(
    State(state): State<Arc<AppState>>,
    Query(query): Query<LiveQuery>,
) -> Response {
    let src = parse_source(query.source.as_deref()).map(str::to_string);
    let db = state.db.clone();
    let latest_res = tokio::task::spawn_blocking(move || db.latest(src.as_deref())).await;
    let latest = match latest_res {
        Ok(Ok(row)) => row,
        _ => return (StatusCode::INTERNAL_SERVER_ERROR, Json(json!({ "error": "database error" }))).into_response(),
    };
    let forecast = state.latest_forecast.read().await.clone();
    let st = state.status().await;
    Json(json!({
        "server_ts": now_unix_s(),
        "latest": latest,
        "forecast": forecast,
        "status": st,
    }))
    .into_response()
}

#[derive(Deserialize)]
struct HistoryQuery {
    range: Option<String>,
    source: Option<String>,
}

async fn history(
    State(state): State<Arc<AppState>>,
    Query(query): Query<HistoryQuery>,
) -> Response {
    let range_key = query.range.as_deref().unwrap_or("1h");
    let window_s = parse_range_s(Some(range_key));
    let src_opt = parse_source(query.source.as_deref());
    let since_ts = now_unix_s() - window_s;

    let db = state.db.clone();
    let src_owned = src_opt.map(str::to_string);
    let rows = match tokio::task::spawn_blocking(move || db.history(since_ts, src_owned.as_deref(), None)).await {
        Ok(Ok(r)) => r,
        _ => return (StatusCode::INTERNAL_SERVER_ERROR, Json(json!({ "error": "database error" }))).into_response(),
    };
    let summary = summarize_history(&rows);
    Json(json!({
        "range": range_key,
        "source": src_opt.unwrap_or("all"),
        "summary": summary,
        "rows": rows,
    }))
    .into_response()
}

async fn history_csv(
    State(state): State<Arc<AppState>>,
    Query(query): Query<HistoryQuery>,
) -> Response {
    let range_key = query.range.as_deref().unwrap_or("1h");
    let window_s = parse_range_s(Some(range_key));
    let src_opt = parse_source(query.source.as_deref());
    let since_ts = now_unix_s() - window_s;

    let db = state.db.clone();
    let src_owned = src_opt.map(str::to_string);
    let rows = match tokio::task::spawn_blocking(move || db.history(since_ts, src_owned.as_deref(), None)).await {
        Ok(Ok(r)) => r,
        _ => return (StatusCode::INTERNAL_SERVER_ERROR, "database error").into_response(),
    };
    let csv = history_to_csv(&rows);
    let filename = format!("airami-history-{}-{}.csv", src_opt.unwrap_or("all"), range_key);
    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "text/csv; charset=utf-8")
        .header(
            header::CONTENT_DISPOSITION,
            format!("attachment; filename=\"{filename}\""),
        )
        .body(csv.into())
        .unwrap_or_else(|_| StatusCode::INTERNAL_SERVER_ERROR.into_response())
}

#[derive(Deserialize)]
struct SimulatorRequest {
    running: Option<bool>,
    scenario: Option<String>,
}

async fn set_simulator(
    State(state): State<Arc<AppState>>,
    Json(req): Json<SimulatorRequest>,
) -> Response {
    if let Some(scenario) = &req.scenario {
        if !state.simulator.set_scenario(scenario) {
            return (
                StatusCode::BAD_REQUEST,
                Json(json!({ "error": format!("Unknown scenario '{scenario}'") })),
            )
                .into_response();
        }
    }

    let was_running = state.simulator.is_running();
    if let Some(running) = req.running {
        state.simulator.set_running(running);
        if running && !was_running {
            let s = state.clone();
            tokio::spawn(async move {
                let payload = s.simulator.step();
                s.ingest(payload, "sim").await;
            });
        }
    }

    state.broadcast_status().await;
    Json(json!({ "status": state.status().await })).into_response()
}

#[derive(Deserialize, Serialize)]
struct CommandRequest {
    command: String,
}

async fn command(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<CommandRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }

    let cmd = req.command.trim().to_ascii_uppercase();
    match state.send_command(&cmd).await {
        Ok(()) => Json(json!({ "ok": true, "command": cmd })).into_response(),
        Err((code, message)) => (code, Json(json!({ "ok": false, "error": message }))).into_response(),
    }
}

async fn dataset_summary(State(state): State<Arc<AppState>>) -> Response {
    let db = state.db.clone();
    let db2 = state.db.clone();
    let db3 = state.db.clone();
    let counts = tokio::task::spawn_blocking(move || db.label_counts())
        .await
        .ok()
        .and_then(Result::ok)
        .unwrap_or_default();
    let all_rows = tokio::task::spawn_blocking(move || db2.dataset_rows())
        .await
        .ok()
        .and_then(Result::ok)
        .unwrap_or_default();
    let latest_device = tokio::task::spawn_blocking(move || db3.latest(Some("device")))
        .await
        .ok()
        .and_then(Result::ok)
        .flatten();
    let device_online = latest_device
        .as_ref()
        .map(|r| (now_unix_s() - r.ts) <= OFFLINE_AFTER_S)
        .unwrap_or(false);
    let total: usize = counts.values().sum();
    let session = session_progress(&all_rows, SESSION_GAP_S);
    let tail_start = all_rows.len().saturating_sub(200);
    let recent_rows = all_rows[tail_start..].to_vec();
    let dataset_exists = state.config.dataset_path.is_file();

    Json(json!({
        "label_counts": counts,
        "total": total,
        "min_rows": MIN_DATASET_ROWS,
        "device_online": device_online,
        "recording_label": state.recording_label.read().await.clone(),
        "session": session,
        "dataset_path": state.config.dataset_path.to_string_lossy(),
        "dataset_exists": dataset_exists,
        "rows": recent_rows,
    }))
    .into_response()
}

async fn dataset_csv(State(state): State<Arc<AppState>>) -> Response {
    let db = state.db.clone();
    let rows = match tokio::task::spawn_blocking(move || db.dataset_rows()).await {
        Ok(Ok(r)) => r,
        _ => return (StatusCode::INTERNAL_SERVER_ERROR, "database error").into_response(),
    };
    let csv = dataset_to_csv(&rows);
    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "text/csv; charset=utf-8")
        .header(
            header::CONTENT_DISPOSITION,
            "attachment; filename=\"airami-dataset.csv\"",
        )
        .body(csv.into())
        .unwrap_or_else(|_| StatusCode::INTERNAL_SERVER_ERROR.into_response())
}

#[derive(Deserialize)]
struct RecordingRequest {
    label: Option<String>,
}

async fn set_recording(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<RecordingRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }

    match req.label {
        None => {
            *state.recording_label.write().await = None;
            state.broadcast_status().await;
            Json(json!({ "ok": true, "recording_label": serde_json::Value::Null })).into_response()
        }
        Some(raw) => {
            let label = raw.trim().to_ascii_uppercase();
            if !LABELS.contains(&label.as_str()) {
                return (
                    StatusCode::BAD_REQUEST,
                    Json(json!({ "error": format!("Unknown label '{raw}'") })),
                )
                    .into_response();
            }
            let is_switching = state.recording_label.read().await.is_some();
            if !is_switching {
                let db = state.db.clone();
                let latest_device = tokio::task::spawn_blocking(move || db.latest(Some("device")))
                    .await
                    .ok()
                    .and_then(Result::ok)
                    .flatten();
                let online = latest_device
                    .as_ref()
                    .map(|r| (now_unix_s() - r.ts) <= OFFLINE_AFTER_S)
                    .unwrap_or(false);
                if !online {
                    return (
                        StatusCode::SERVICE_UNAVAILABLE,
                        Json(json!({ "error": "The ESP32 must be online over MQTT to start recording." })),
                    )
                        .into_response();
                }
            }
            *state.recording_label.write().await = Some(label.clone());
            state.broadcast_status().await;
            Json(json!({ "ok": true, "recording_label": label })).into_response()
        }
    }
}

async fn export_dataset(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let db = state.db.clone();
    let rows = match tokio::task::spawn_blocking(move || db.dataset_rows()).await {
        Ok(Ok(r)) => r,
        _ => {
            return (
                StatusCode::INTERNAL_SERVER_ERROR,
                Json(json!({ "error": "database error" })),
            )
                .into_response()
        }
    };
    if rows.is_empty() {
        return (
            StatusCode::BAD_REQUEST,
            Json(json!({ "error": "No labelled ESP32 rows to export." })),
        )
            .into_response();
    }
    let csv = dataset_to_csv(&rows);
    let path = state.config.dataset_path.clone();
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }
    match std::fs::write(&path, csv) {
        Ok(()) => Json(json!({
            "ok": true,
            "rows": rows.len(),
            "path": path.to_string_lossy(),
        }))
        .into_response(),
        Err(err) => (
            StatusCode::INTERNAL_SERVER_ERROR,
            Json(json!({ "error": format!("Failed to write dataset CSV: {err}") })),
        )
            .into_response(),
    }
}

#[derive(Deserialize)]
struct DiscardRequest {
    label: String,
}

async fn discard_label(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<DiscardRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let label = req.label.trim().to_ascii_uppercase();
    if !LABELS.contains(&label.as_str()) {
        return (
            StatusCode::BAD_REQUEST,
            Json(json!({ "error": format!("Unknown label '{}'", req.label) })),
        )
            .into_response();
    }
    let db = state.db.clone();
    match tokio::task::spawn_blocking(move || db.clear_label(&label)).await {
        Ok(Ok(cleared)) => Json(json!({ "ok": true, "cleared": cleared })).into_response(),
        _ => (
            StatusCode::INTERNAL_SERVER_ERROR,
            Json(json!({ "error": "database error" })),
        )
            .into_response(),
    }
}

async fn model_info(State(state): State<Arc<AppState>>) -> Response {
    let metrics = state.ml.metrics().await.or(state.cached_metrics.read().await.clone());
    let datasets = state.ml.datasets().await;
    Json(json!({
        "ml_online": state.ml_online.load(Ordering::Relaxed),
        "min_rows": MIN_DATASET_ROWS,
        "control_locked": state.config.control_password.is_some(),
        "metrics": metrics,
        "datasets": datasets,
    }))
    .into_response()
}

async fn model_generate_synthetic(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let (code, body) = state.ml.proxy_post("/datasets/synthetic", json!({})).await;
    (code, Json(body)).into_response()
}

#[derive(Deserialize)]
struct TrainRequest {
    dataset: String,
}

async fn model_train(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<TrainRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let ds = req.dataset.trim().to_ascii_lowercase();
    if ds != "real" && ds != "synthetic" {
        return (
            StatusCode::BAD_REQUEST,
            Json(json!({ "error": "dataset must be 'real' or 'synthetic'" })),
        )
            .into_response();
    }
    let (code, body) = state.ml.proxy_post("/train", json!({ "dataset": ds })).await;
    if code.is_success() {
        state.refresh_ml_metadata().await;
        state.broadcast_status().await;
    }
    (code, Json(body)).into_response()
}

async fn model_edge_download(State(state): State<Arc<AppState>>) -> Response {
    let (code, body) = state.ml.proxy_get("/edge/render").await;
    if !code.is_success() {
        return (code, Json(body)).into_response();
    }
    let content = body
        .get("content")
        .and_then(|v| v.as_str())
        .unwrap_or("")
        .to_string();
    Response::builder()
        .status(StatusCode::OK)
        .header(header::CONTENT_TYPE, "text/x-python; charset=utf-8")
        .header(
            header::CONTENT_DISPOSITION,
            "attachment; filename=\"edge_model.py\"",
        )
        .body(content.into())
        .unwrap_or_else(|_| StatusCode::INTERNAL_SERVER_ERROR.into_response())
}

async fn model_edge_export(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let (code, body) = state.ml.proxy_post("/edge/export", json!({})).await;
    (code, Json(body)).into_response()
}

async fn load_assistant_inputs(state: &AppState) -> (serde_json::Value, Vec<crate::telemetry::TelemetryRow>, Option<crate::telemetry::ForecastSnapshot>) {
    let db = state.db.clone();
    let latest = tokio::task::spawn_blocking(move || db.latest(None))
        .await
        .ok()
        .and_then(Result::ok)
        .flatten();
    let history = if let Some(ref l) = latest {
        let db2 = state.db.clone();
        let src = l.source.clone();
        let since = now_unix_s() - 1800.0;
        tokio::task::spawn_blocking(move || db2.history(since, Some(&src), Some(400)))
            .await
            .ok()
            .and_then(Result::ok)
            .unwrap_or_default()
    } else {
        Vec::new()
    };
    let forecast = state.latest_forecast.read().await.clone();
    let latest_val = latest
        .map(|r| serde_json::to_value(r).unwrap_or(serde_json::Value::Null))
        .unwrap_or(serde_json::Value::Null);
    (latest_val, history, forecast)
}

async fn assistant_context(State(state): State<Arc<AppState>>) -> Response {
    let (latest_val, history, forecast) = load_assistant_inputs(&state).await;
    let payload = json!({
        "latest": latest_val,
        "history": history,
        "forecast": forecast,
        "messages": [],
    });
    let (code, body) = state.ml.proxy_post("/assistant", payload).await;
    (code, Json(body)).into_response()
}

#[derive(Deserialize)]
struct AssistantChatRequest {
    messages: Vec<serde_json::Value>,
}

async fn assistant_chat(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<AssistantChatRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let (latest_val, history, forecast) = load_assistant_inputs(&state).await;
    let payload = json!({
        "latest": latest_val,
        "history": history,
        "forecast": forecast,
        "messages": req.messages,
    });
    let (code, body) = state.ml.proxy_post("/assistant", payload).await;
    (code, Json(body)).into_response()
}

async fn ws_handler(
    ws: WebSocketUpgrade,
    State(state): State<Arc<AppState>>,
) -> impl IntoResponse {
    ws.on_upgrade(move |socket| handle_ws(socket, state))
}

async fn handle_ws(mut socket: WebSocket, state: Arc<AppState>) {
    state.ws_clients.fetch_add(1, Ordering::Relaxed);
    let mut rx = state.ws_tx.subscribe();

    // Send initial snapshot immediately so the UI renders with zero polling delay.
    let db = state.db.clone();
    let latest = tokio::task::spawn_blocking(move || db.latest(None))
        .await
        .ok()
        .and_then(Result::ok)
        .flatten();
    let recent = if let Some(ref l) = latest {
        let db2 = state.db.clone();
        let src = l.source.clone();
        let since = l.ts - 600.0;
        tokio::task::spawn_blocking(move || db2.history(since, Some(&src), Some(300)))
            .await
            .ok()
            .and_then(Result::ok)
            .unwrap_or_default()
    } else {
        Vec::new()
    };

    let snapshot = WsMessage::Snapshot {
        server_ts: now_unix_s(),
        status: state.status().await,
        latest,
        forecast: state.latest_forecast.read().await.clone(),
        recent,
        metrics: state.cached_metrics.read().await.clone(),
    };
    if let Ok(text) = serde_json::to_string(&snapshot) {
        if socket.send(Message::Text(text.into())).await.is_err() {
            state.ws_clients.fetch_sub(1, Ordering::Relaxed);
            return;
        }
    }

    state.broadcast_status().await;

    loop {
        tokio::select! {
            msg = rx.recv() => {
                match msg {
                    Ok(text) => {
                        if socket.send(Message::Text(text.into())).await.is_err() {
                            break;
                        }
                    }
                    Err(tokio::sync::broadcast::error::RecvError::Lagged(_)) => continue,
                    Err(tokio::sync::broadcast::error::RecvError::Closed) => break,
                }
            }
            incoming = socket.recv() => {
                match incoming {
                    Some(Ok(Message::Ping(bytes))) => {
                        if socket.send(Message::Pong(bytes)).await.is_err() {
                            break;
                        }
                    }
                    Some(Ok(Message::Close(_))) | None | Some(Err(_)) => break,
                    Some(Ok(_)) => {}
                }
            }
        }
    }

    state.ws_clients.fetch_sub(1, Ordering::Relaxed);
    state.broadcast_status().await;
}

#[cfg(test)]
mod tests {
    use super::*;
    use axum::body::Body;
    use axum::http::Request;
    use http_body_util::BodyExt;
    use tempfile::NamedTempFile;
    use tower::ServiceExt;

    use crate::config::AppConfig;
    use crate::db::Db;
    use crate::ml_client::MlClient;

    fn test_state(control_password: Option<&str>) -> (Arc<AppState>, NamedTempFile) {
        let tmp = NamedTempFile::new().expect("temp db");
        let db = Db::open(tmp.path()).expect("db open");
        let cfg = AppConfig {
            bind: "127.0.0.1:0".to_string(),
            db_path: tmp.path().to_path_buf(),
            dataset_path: tmp.path().with_extension("csv"),
            ml_url: "http://127.0.0.1:59999".to_string(),
            control_password: control_password.map(str::to_string),
            web_dist: None,
            cors_origins: vec!["http://localhost:5173".to_string()],
            mqtt: None,
            sim_autostart: false,
        };
        (AppState::new(cfg, db, MlClient::new("http://127.0.0.1:59999")), tmp)
    }

    #[tokio::test]
    async fn health_and_command_auth_guard() {
        let (state, _tmp) = test_state(Some("secret123"));
        let app = build_router(state);

        let resp = app
            .clone()
            .oneshot(Request::get("/api/health").body(Body::empty()).unwrap())
            .await
            .unwrap();
        assert_eq!(resp.status(), StatusCode::OK);

        // Missing password -> 401
        let resp_unauth = app
            .clone()
            .oneshot(
                Request::post("/api/command")
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(r#"{"command":"VENT_OPEN"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(resp_unauth.status(), StatusCode::UNAUTHORIZED);

        // Valid password, unknown command -> 400
        let resp_bad = app
            .clone()
            .oneshot(
                Request::post("/api/command")
                    .header(header::CONTENT_TYPE, "application/json")
                    .header("x-control-password", "secret123")
                    .body(Body::from(r#"{"command":"SELF_DESTRUCT"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(resp_bad.status(), StatusCode::BAD_REQUEST);

        // Valid password, valid command, no MQTT -> 503
        let resp_nomqtt = app
            .oneshot(
                Request::post("/api/command")
                    .header(header::CONTENT_TYPE, "application/json")
                    .header("x-control-password", "secret123")
                    .body(Body::from(r#"{"command":"VENT_OPEN"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(resp_nomqtt.status(), StatusCode::SERVICE_UNAVAILABLE);
    }

    #[tokio::test]
    async fn ws_receives_snapshot_and_broadcast_telemetry() {
        use futures_util::StreamExt;
        let (state, _tmp) = test_state(None);
        let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
        let addr = listener.local_addr().unwrap();
        let router = build_router(state.clone());
        let server = tokio::spawn(async move {
            let _ = axum::serve(listener, router).await;
        });

        let (mut ws, _) = tokio_tungstenite::connect_async(format!("ws://{addr}/ws"))
            .await
            .expect("ws connect");

        let first = ws.next().await.unwrap().unwrap();
        let first_json: serde_json::Value = serde_json::from_str(first.to_text().unwrap()).unwrap();
        assert_eq!(first_json["type"], "snapshot");

        let payload = serde_json::json!({
            "temperature": 30.2,
            "humidity": 60.0,
            "mq2": 1000.0,
            "light": 1800.0,
            "sg": 5.5,
            "sd": 0.0,
            "st": 12.9,
            "sh": 0.0,
            "sv": 0.0,
            "wrs": 4.3,
        });
        let t0 = std::time::Instant::now();
        state.ingest(payload, "sim").await;

        let mut got_telemetry = false;
        for _ in 0..5 {
            let msg = tokio::time::timeout(std::time::Duration::from_secs(2), ws.next())
                .await
                .unwrap()
                .unwrap()
                .unwrap();
            let v: serde_json::Value = serde_json::from_str(msg.to_text().unwrap()).unwrap();
            if v["type"] == "telemetry" {
                assert_eq!(v["row"]["temperature"], 30.2);
                assert!(t0.elapsed().as_millis() < 500);
                got_telemetry = true;
                break;
            }
        }
        assert!(got_telemetry, "expected telemetry push over WebSocket");
        server.abort();
    }

    #[tokio::test]
    async fn simulator_rejects_bad_scenario_and_starts() {
        let (state, _tmp) = test_state(None);
        let app = build_router(state);

        let bad = app
            .clone()
            .oneshot(
                Request::post("/api/simulator")
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(r#"{"scenario":"Volcano"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(bad.status(), StatusCode::BAD_REQUEST);

        let ok = app
            .oneshot(
                Request::post("/api/simulator")
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(r#"{"running":true,"scenario":"Incense"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(ok.status(), StatusCode::OK);
        let body = ok.into_body().collect().await.unwrap().to_bytes();
        let v: serde_json::Value = serde_json::from_slice(&body).unwrap();
        assert_eq!(v["status"]["simulator_running"], true);
        assert_eq!(v["status"]["scenario"], "Incense");
    }

    #[tokio::test]
    async fn recording_invariant_and_admin_auth() {
        let (state, _tmp) = test_state(Some("admin-pw"));
        let app = build_router(state.clone());

        // Recording endpoint requires auth
        let unauth = app
            .clone()
            .oneshot(
                Request::post("/api/recording")
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(r#"{"label":"AMAN"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(unauth.status(), StatusCode::UNAUTHORIZED);

        // Model train endpoint requires auth
        let unauth_train = app
            .clone()
            .oneshot(
                Request::post("/api/model/train")
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(r#"{"dataset":"synthetic"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(unauth_train.status(), StatusCode::UNAUTHORIZED);

        // Cannot start recording while ESP32 is offline
        let offline = app
            .clone()
            .oneshot(
                Request::post("/api/recording")
                    .header(header::CONTENT_TYPE, "application/json")
                    .header("x-control-password", "admin-pw")
                    .body(Body::from(r#"{"label":"AMAN"}"#))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(offline.status(), StatusCode::SERVICE_UNAVAILABLE);

        // Even if recording_label is set, simulated rows must NEVER receive a label
        *state.recording_label.write().await = Some("BERESIKO".to_string());
        let sim_row = state
            .ingest(serde_json::json!({"temperature": 29.0, "humidity": 60.0}), "sim")
            .await
            .unwrap();
        assert!(sim_row.label.is_none());

        let dev_row = state
            .ingest(serde_json::json!({"temperature": 29.0, "humidity": 60.0}), "device")
            .await
            .unwrap();
        assert_eq!(dev_row.label.as_deref(), Some("BERESIKO"));
    }
}
