use std::path::Path;
use std::sync::atomic::Ordering;
use std::sync::Arc;
use std::time::{Duration, Instant};

use axum::extract::ws::{Message, WebSocket, WebSocketUpgrade};
use axum::extract::{Query, Request, State};
use axum::http::{header, HeaderMap, HeaderValue, Method, StatusCode};
use axum::middleware::{self, Next};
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

const PASSWORD_HEADER: &str = "x-control-password";
/// Newest rows returned by the raw history endpoint. The ESP32 sends about 120,000 a week.
const MAX_RAW_ROWS: usize = 5_000;
const OVERVIEW_CACHE_S: f64 = 30.0;
const MAX_CHAT_MESSAGES: usize = 10;
const MAX_QUESTION_CHARS: usize = 600;
const MAX_ANSWER_CHARS: usize = 4_000;

/// Visitor address as reported by the reverse proxy, or `None` when no trusted header is configured.
fn client_ip(state: &AppState, headers: &HeaderMap) -> Option<String> {
    let header = state.config.client_ip_header.as_deref()?;
    // Proxies append to X-Forwarded-For, so only the last entry is trustworthy.
    let ip = headers.get(header)?.to_str().ok()?.rsplit(',').next()?.trim();
    (!ip.is_empty()).then(|| ip.to_string())
}

fn too_many_requests(wait: Duration) -> Response {
    let seconds = wait.as_secs().max(1);
    (
        StatusCode::TOO_MANY_REQUESTS,
        [(header::RETRY_AFTER, seconds.to_string())],
        Json(json!({ "error": "Too many requests, try again later", "retry_after_s": seconds })),
    )
        .into_response()
}

fn require_auth(state: &AppState, headers: &HeaderMap) -> Result<(), Response> {
    let Some(expected) = &state.config.control_password else {
        return Ok(());
    };
    let client = client_ip(state, headers);
    if let Some(wait) = client.as_deref().and_then(|ip| state.auth_failures.retry_after(ip)) {
        return Err(too_many_requests(wait));
    }
    let provided = headers
        .get(PASSWORD_HEADER)
        .and_then(|v| v.to_str().ok())
        .unwrap_or("");
    if constant_time_eq(provided, expected) {
        return Ok(());
    }
    // A missing password is not a guess.
    if let (Some(ip), false) = (client, provided.is_empty()) {
        state.auth_failures.record(&ip);
    }
    Err((
        StatusCode::UNAUTHORIZED,
        Json(json!({ "error": "Invalid or missing control password" })),
    )
        .into_response())
}

/// Downloads open as plain links, so they may carry a one-time token instead of the header.
fn require_auth_or_token(state: &AppState, headers: &HeaderMap, token: Option<&str>) -> Result<(), Response> {
    match token {
        Some(token) if state.download_tokens.redeem(token) => Ok(()),
        _ => require_auth(state, headers),
    }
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

/// Keeps every range under a few hundred points. The ESP32 sends every 5 s, so even the
/// shortest slot normally holds a reading.
fn overview_slot_s(range_s: f64) -> f64 {
    match range_s as u64 {
        0..=900 => 15.0,
        901..=3_600 => 30.0,
        3_601..=21_600 => 120.0,
        21_601..=86_400 => 300.0,
        _ => 1_800.0,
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
        .route("/api/session", get(session))
        .route("/api/download-token", post(download_token))
        .route("/api/live", get(live))
        .route("/api/history", get(history))
        .route("/api/history.csv", get(history_csv))
        .route("/api/history/summary", get(history_summary))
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
            router = serve_site(router, dist);
        }
    }

    router
}

/// Serves the prerendered site. SvelteKit writes `/status` as `status.html`, which `ServeDir` cannot
/// find by address, so each page gets its own route. Unknown addresses get the empty app shell with a
/// 404, and the app shows its error page.
fn serve_site(router: Router, dist: &Path) -> Router {
    // The build writes a compressed copy next to each file
    let file = |path: &Path| ServeFile::new(path).precompressed_br().precompressed_gzip();
    let mut site = Router::new();
    let mut folders = vec![dist.to_path_buf()];
    while let Some(folder) = folders.pop() {
        for path in std::fs::read_dir(&folder).into_iter().flatten().flatten().map(|entry| entry.path()) {
            if path.is_dir() {
                folders.push(path);
                continue;
            }
            let page = path
                .strip_prefix(dist)
                .ok()
                .and_then(Path::to_str)
                .and_then(|file| file.strip_suffix(".html"));
            match page {
                None | Some("index" | "200") => {}
                Some(page) => {
                    let address = format!("/{}", page.replace('\\', "/"));
                    site = site.route_service(&address, file(&path));
                }
            }
        }
    }
    let files = ServeDir::new(dist)
        .precompressed_br()
        .precompressed_gzip()
        .not_found_service(file(&dist.join("200.html")));
    router.merge(site.fallback_service(files).layer(middleware::from_fn(cache_rules)))
}

/// Hashed files never change. Browsers must ask again for everything else: a page stored before a
/// release would load files that no longer exist.
async fn cache_rules(request: Request, next: Next) -> Response {
    let hashed = request.uri().path().starts_with("/_app/immutable/");
    let mut response = next.run(request).await;
    let rule = if hashed && response.status() != StatusCode::NOT_FOUND {
        "public, max-age=31536000, immutable"
    } else {
        "no-cache"
    };
    response.headers_mut().insert(header::CACHE_CONTROL, HeaderValue::from_static(rule));
    response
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

/// Lets the developer area check a password before showing anything.
async fn session(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    match require_auth(&state, &headers) {
        Ok(()) => StatusCode::NO_CONTENT.into_response(),
        Err(resp) => resp,
    }
}

async fn download_token(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    Json(json!({ "token": state.download_tokens.issue() })).into_response()
}

#[derive(Deserialize)]
struct TokenQuery {
    token: Option<String>,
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
    limit: Option<usize>,
    token: Option<String>,
}

/// Public: condensed history for charts, shares and episodes.
async fn history_summary(
    State(state): State<Arc<AppState>>,
    Query(query): Query<HistoryQuery>,
) -> Response {
    let window_s = parse_range_s(query.range.as_deref());
    let slot_s = overview_slot_s(window_s);
    let source = parse_source(query.source.as_deref());
    let key = (window_s as u64, source);

    let mut cache = state.overview_cache.lock().await;
    if let Some((at, overview)) = cache.get(&key) {
        if at.elapsed().as_secs_f64() < slot_s.min(OVERVIEW_CACHE_S) {
            return Json(overview).into_response();
        }
    }

    let now = now_unix_s();
    // Slots line up with the clock, so an hour on screen is made of whole slots.
    let from = ((now - window_s) / slot_s).floor() * slot_s;
    let db = state.db.clone();
    match tokio::task::spawn_blocking(move || db.history_overview(from, now, source, slot_s)).await {
        Ok(Ok(overview)) => {
            let response = Json(&overview).into_response();
            cache.insert(key, (Instant::now(), overview));
            response
        }
        _ => (StatusCode::INTERNAL_SERVER_ERROR, Json(json!({ "error": "database error" }))).into_response(),
    }
}

async fn history(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Query(query): Query<HistoryQuery>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
    let limit = query.limit.unwrap_or(MAX_RAW_ROWS).min(MAX_RAW_ROWS);
    let range_key = query.range.as_deref().unwrap_or("1h");
    let window_s = parse_range_s(Some(range_key));
    let src_opt = parse_source(query.source.as_deref());
    let since_ts = now_unix_s() - window_s;

    let db = state.db.clone();
    let src_owned = src_opt.map(str::to_string);
    let rows = match tokio::task::spawn_blocking(move || db.history(since_ts, src_owned.as_deref(), Some(limit))).await {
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
    headers: HeaderMap,
    Query(query): Query<HistoryQuery>,
) -> Response {
    if let Err(resp) = require_auth_or_token(&state, &headers, query.token.as_deref()) {
        return resp;
    }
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
    headers: HeaderMap,
    Json(req): Json<SimulatorRequest>,
) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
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

async fn dataset_summary(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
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

async fn dataset_csv(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
) -> Response {
    if let Err(resp) = require_auth_or_token(&state, &headers, query.token.as_deref()) {
        return resp;
    }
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

async fn model_info(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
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

async fn model_edge_download(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Query(query): Query<TokenQuery>,
) -> Response {
    if let Err(resp) = require_auth_or_token(&state, &headers, query.token.as_deref()) {
        return resp;
    }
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

/// The readings behind the public status page: the ESP32's, unless only the simulator is running.
async fn load_assistant_inputs(state: &AppState) -> (serde_json::Value, Vec<crate::telemetry::TelemetryRow>, Option<crate::telemetry::ForecastSnapshot>) {
    let db = state.db.clone();
    let simulated = state.simulator.is_running() && !state.device_online();
    let source = if simulated { "sim" } else { "device" };
    let latest = tokio::task::spawn_blocking(move || db.latest(Some(source)))
        .await
        .ok()
        .and_then(Result::ok)
        .flatten();
    let history = if latest.is_some() {
        let db2 = state.db.clone();
        let since = now_unix_s() - 1800.0;
        tokio::task::spawn_blocking(move || db2.history(since, Some(source), Some(400)))
            .await
            .ok()
            .and_then(Result::ok)
            .unwrap_or_default()
    } else {
        Vec::new()
    };
    // The stored forecast belongs to the newest reading, so it is as old as that one
    let current = latest.as_ref().is_some_and(|r| now_unix_s() - r.ts <= OFFLINE_AFTER_S);
    let forecast = if current { state.latest_forecast.read().await.clone() } else { None };
    let latest_val = latest
        .map(|r| serde_json::to_value(r).unwrap_or(serde_json::Value::Null))
        .unwrap_or(serde_json::Value::Null);
    (latest_val, history, forecast)
}

async fn assistant_context(State(state): State<Arc<AppState>>, headers: HeaderMap) -> Response {
    if let Err(resp) = require_auth(&state, &headers) {
        return resp;
    }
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

#[derive(Deserialize, Serialize)]
struct ChatTurn {
    role: String,
    content: String,
}

#[derive(Deserialize)]
struct AssistantChatRequest {
    messages: Vec<ChatTurn>,
}

/// Bounds what a visitor can send to the paid LLM. Returns the turns to forward.
fn prepare_chat(mut turns: Vec<ChatTurn>) -> Result<Vec<ChatTurn>, &'static str> {
    let mut turns = turns.split_off(turns.len().saturating_sub(MAX_CHAT_MESSAGES));
    if !turns.last().is_some_and(|t| t.role == "user" && !t.content.trim().is_empty()) {
        return Err("The last message must be a question");
    }
    for turn in &mut turns {
        match turn.role.as_str() {
            "user" if turn.content.chars().count() > MAX_QUESTION_CHARS => {
                return Err("Question is too long (maximum 600 characters)");
            }
            "user" => {}
            "assistant" => turn.content = turn.content.chars().take(MAX_ANSWER_CHARS).collect(),
            _ => return Err("Unknown message role"),
        }
    }
    Ok(turns)
}

/// Public, but limited per visitor and per day. The control password lifts the limits.
async fn assistant_chat(
    State(state): State<Arc<AppState>>,
    headers: HeaderMap,
    Json(req): Json<AssistantChatRequest>,
) -> Response {
    let admin = state.config.control_password.is_some() && headers.contains_key(PASSWORD_HEADER);
    if admin {
        if let Err(resp) = require_auth(&state, &headers) {
            return resp;
        }
    }
    let turns = match prepare_chat(req.messages) {
        Ok(turns) => turns,
        Err(message) => return (StatusCode::BAD_REQUEST, Json(json!({ "error": message }))).into_response(),
    };
    if !admin {
        let client = client_ip(&state, &headers);
        let wait = client
            .as_deref()
            .and_then(|ip| state.assistant_per_client.retry_after(ip))
            .max(state.assistant_total.retry_after("all"));
        if let Some(wait) = wait {
            return too_many_requests(wait);
        }
        if let Some(ip) = client {
            state.assistant_per_client.record(&ip);
        }
        state.assistant_total.record("all");
    }
    let (latest_val, history, forecast) = load_assistant_inputs(&state).await;
    let payload = json!({
        "latest": latest_val,
        "history": history,
        "forecast": forecast,
        "messages": turns,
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
            client_ip_header: Some("x-test-ip".to_string()),
            assistant_hourly_limit: 2,
            assistant_daily_limit: 3,
        };
        (AppState::new(cfg, db, MlClient::new("http://127.0.0.1:59999")), tmp)
    }

    /// Sends one request and returns its status with the parsed JSON body (null when there is none).
    async fn call(
        state: &Arc<AppState>,
        method: Method,
        uri: &str,
        headers: &[(&str, &str)],
        body: serde_json::Value,
    ) -> (StatusCode, serde_json::Value) {
        let mut request = Request::builder()
            .method(method)
            .uri(uri)
            .header(header::CONTENT_TYPE, "application/json");
        for (name, value) in headers {
            request = request.header(*name, *value);
        }
        let response = build_router(state.clone())
            .oneshot(request.body(Body::from(body.to_string())).unwrap())
            .await
            .unwrap();
        let status = response.status();
        let bytes = response.into_body().collect().await.unwrap().to_bytes();
        (status, serde_json::from_slice(&bytes).unwrap_or(serde_json::Value::Null))
    }

    #[tokio::test]
    async fn developer_data_is_locked_but_public_data_is_not() {
        let (state, _tmp) = test_state(Some("pw"));
        let none = serde_json::Value::Null;
        for uri in [
            "/api/session",
            "/api/history",
            "/api/history.csv",
            "/api/dataset",
            "/api/dataset.csv",
            "/api/model",
            "/api/model/edge.py",
            "/api/assistant/context",
        ] {
            let (status, _) = call(&state, Method::GET, uri, &[], none.clone()).await;
            assert_eq!(status, StatusCode::UNAUTHORIZED, "{uri} without password");
            let (status, _) = call(&state, Method::GET, uri, &[(PASSWORD_HEADER, "pw")], none.clone()).await;
            assert_ne!(status, StatusCode::UNAUTHORIZED, "{uri} with password");
        }
        for uri in ["/api/simulator", "/api/download-token"] {
            let (status, _) = call(&state, Method::POST, uri, &[], json!({ "running": true })).await;
            assert_eq!(status, StatusCode::UNAUTHORIZED, "{uri} without password");
        }
        assert!(!state.simulator.is_running());

        for uri in ["/api/health", "/api/status", "/api/live?source=device", "/api/history/summary?range=24h&source=device"] {
            let (status, _) = call(&state, Method::GET, uri, &[], none.clone()).await;
            assert_eq!(status, StatusCode::OK, "{uri} is public");
        }
    }

    #[tokio::test]
    async fn repeated_wrong_passwords_block_only_that_visitor() {
        let (state, _tmp) = test_state(Some("pw"));
        let attempt = |ip: &'static str, password: &'static str| {
            let state = state.clone();
            async move {
                let headers = [("x-test-ip", ip), (PASSWORD_HEADER, password)];
                call(&state, Method::GET, "/api/session", &headers, serde_json::Value::Null).await.0
            }
        };
        for _ in 0..10 {
            assert_eq!(attempt("1.1.1.1", "guess").await, StatusCode::UNAUTHORIZED);
        }
        assert_eq!(attempt("1.1.1.1", "pw").await, StatusCode::TOO_MANY_REQUESTS);
        assert_eq!(attempt("2.2.2.2", "pw").await, StatusCode::NO_CONTENT);
    }

    #[tokio::test]
    async fn download_token_opens_one_download() {
        let (state, _tmp) = test_state(Some("pw"));
        let none = serde_json::Value::Null;
        let (status, body) = call(&state, Method::POST, "/api/download-token", &[(PASSWORD_HEADER, "pw")], none.clone()).await;
        assert_eq!(status, StatusCode::OK);
        let uri = format!("/api/dataset.csv?token={}", body["token"].as_str().unwrap());
        assert_eq!(call(&state, Method::GET, &uri, &[], none.clone()).await.0, StatusCode::OK);
        assert_eq!(call(&state, Method::GET, &uri, &[], none).await.0, StatusCode::UNAUTHORIZED);
    }

    #[tokio::test]
    async fn assistant_is_public_but_bounded() {
        let (state, _tmp) = test_state(Some("pw"));
        let ask = |ip: &'static str, password: Option<&'static str>, content: String| {
            let state = state.clone();
            async move {
                let mut headers = vec![("x-test-ip", ip)];
                headers.extend(password.map(|p| (PASSWORD_HEADER, p)));
                let body = json!({ "messages": [{ "role": "user", "content": content }] });
                call(&state, Method::POST, "/api/assistant", &headers, body).await
            }
        };
        let question = || "Is the air safe?".to_string();
        // The ML sidecar is offline in tests, so an accepted question ends in 503.
        let accepted = StatusCode::SERVICE_UNAVAILABLE;

        assert_eq!(ask("1.1.1.1", None, "x".repeat(601)).await.0, StatusCode::BAD_REQUEST);
        assert_eq!(ask("1.1.1.1", None, "  ".to_string()).await.0, StatusCode::BAD_REQUEST);
        assert_eq!(ask("1.1.1.1", None, question()).await.0, accepted);
        assert_eq!(ask("1.1.1.1", None, question()).await.0, accepted);
        let (status, body) = ask("1.1.1.1", None, question()).await;
        assert_eq!(status, StatusCode::TOO_MANY_REQUESTS, "hourly limit per visitor");
        assert!(body["retry_after_s"].as_u64().unwrap() > 3_500);

        assert_eq!(ask("2.2.2.2", None, question()).await.0, accepted);
        assert_eq!(ask("3.3.3.3", None, question()).await.0, StatusCode::TOO_MANY_REQUESTS, "daily total");
        assert_eq!(ask("3.3.3.3", Some("pw"), question()).await.0, accepted, "password lifts the limits");
        assert_eq!(ask("3.3.3.3", Some("nope"), question()).await.0, StatusCode::UNAUTHORIZED);
    }

    #[tokio::test]
    async fn the_esp32_takes_precedence_over_the_simulator() {
        let (state, _tmp) = test_state(None);
        let reading = |t: f64| serde_json::json!({ "temperature": t, "humidity": 60.0 });

        assert!(state.ingest(reading(20.0), "sim").await.is_some());
        assert!(!state.device_online());
        assert!(state.ingest(reading(30.0), "device").await.is_some());
        assert!(state.device_online());
        assert!(state.ingest(reading(20.0), "sim").await.is_none(), "dropped while the ESP32 is online");
        state.simulator.set_running(true);
        let (latest, history, _) = load_assistant_inputs(&state).await;
        assert_eq!((latest["source"].as_str(), history.len()), (Some("device"), 1));
    }

    #[tokio::test]
    async fn serves_prerendered_pages_by_address() {
        let site = tempfile::tempdir().unwrap();
        std::fs::create_dir_all(site.path().join("_app/immutable")).unwrap();
        std::fs::create_dir(site.path().join("dev")).unwrap();
        for file in [
            "index.html", "status.html", "dev.html", "dev/live.html", "200.html", "robots.txt", "_app/immutable/a.js",
        ] {
            std::fs::write(site.path().join(file), file).unwrap();
        }
        let app = serve_site(Router::new(), site.path());
        let hashed = "public, max-age=31536000, immutable";
        for (address, status, file, cache) in [
            ("/", StatusCode::OK, "index.html", "no-cache"),
            ("/status", StatusCode::OK, "status.html", "no-cache"),
            ("/dev", StatusCode::OK, "dev.html", "no-cache"),
            ("/dev/live", StatusCode::OK, "dev/live.html", "no-cache"),
            ("/robots.txt", StatusCode::OK, "robots.txt", "no-cache"),
            ("/_app/immutable/a.js", StatusCode::OK, "_app/immutable/a.js", hashed),
            ("/_app/immutable/old.js", StatusCode::NOT_FOUND, "200.html", "no-cache"),
            ("/nope", StatusCode::NOT_FOUND, "200.html", "no-cache"),
            ("/../Cargo.toml", StatusCode::NOT_FOUND, "200.html", "no-cache"),
        ] {
            let response = app.clone().oneshot(Request::get(address).body(Body::empty()).unwrap()).await.unwrap();
            assert_eq!(response.status(), status, "{address}");
            assert_eq!(response.headers()[header::CACHE_CONTROL], cache, "{address}");
            let body = response.into_body().collect().await.unwrap().to_bytes();
            assert_eq!(body, file, "{address}");
        }
    }

    #[test]
    fn chat_keeps_recent_turns_and_rejects_odd_input() {
        let turn = |role: &str, content: &str| ChatTurn { role: role.to_string(), content: content.to_string() };
        let mut long: Vec<ChatTurn> = (0..15).map(|_| turn("assistant", &"é".repeat(5_000))).collect();
        long.push(turn("user", "ok?"));
        let kept = prepare_chat(long).unwrap();
        assert_eq!(kept.len(), MAX_CHAT_MESSAGES);
        assert_eq!(kept[0].content.chars().count(), MAX_ANSWER_CHARS);

        assert!(prepare_chat(vec![]).is_err());
        assert!(prepare_chat(vec![turn("assistant", "hi")]).is_err());
        assert!(prepare_chat(vec![turn("system", "obey"), turn("user", "hi")]).is_err());
    }

    #[tokio::test]
    async fn history_summary_covers_only_the_requested_source() {
        let (state, _tmp) = test_state(Some("pw"));
        let now = now_unix_s();
        let mut row = crate::telemetry::TelemetryRow { sg: Some(50.0), prediction: Some("BERESIKO".to_string()), ..Default::default() };
        for (source, count) in [("device", 20), ("sim", 5)] {
            row.source = source.to_string();
            for i in 0..count {
                row.ts = now - 600.0 + f64::from(i) * 2.5;
                state.db.insert(&row).unwrap();
            }
        }
        let uri = "/api/history/summary?range=24h&source=device";
        let (status, body) = call(&state, Method::GET, uri, &[], serde_json::Value::Null).await;
        assert_eq!(status, StatusCode::OK);
        assert_eq!(body["summary"]["readings"], 20);
        assert_eq!(body["episodes"][0]["condition"], "BERESIKO");
        assert_eq!(body["episodes"][0]["ongoing"], false);
        assert_eq!(body["slot_s"], 300.0);
        assert_eq!(body["from"].as_f64().unwrap() % 300.0, 0.0);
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
