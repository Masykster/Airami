use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};

use serde_json::Value;
use tokio::sync::{broadcast, mpsc, Mutex, RwLock};
use tracing::warn;

use crate::access::{DownloadTokens, RateLimiter};
use crate::config::{AppConfig, OFFLINE_AFTER_S};
use crate::db::Db;
use crate::ml_client::MlClient;
use crate::overview::HistoryOverview;
use crate::simulator::{SimulatorHandle, SCENARIO_NAMES, SIM_INTERVAL_S};
use crate::telemetry::{
    actuation_for, now_unix_s, parse_telemetry, ForecastSnapshot, RuntimeStatus, TelemetryRow,
    WsMessage, COMMANDS,
};

pub struct AppState {
    pub config: AppConfig,
    pub db: Db,
    pub ml: MlClient,
    pub simulator: SimulatorHandle,
    pub mqtt_cmd_tx: RwLock<Option<mpsc::Sender<String>>>,
    pub ws_tx: broadcast::Sender<String>,
    pub ws_clients: AtomicUsize,
    pub ml_online: AtomicBool,
    pub llm_configured: AtomicBool,
    pub recording_label: RwLock<Option<String>>,
    pub mqtt_connected: AtomicBool,
    /// Time of the ESP32's newest reading, as `f64` bits
    last_device_ts: AtomicU64,
    pub mqtt_error: RwLock<Option<String>>,
    pub latest_forecast: RwLock<Option<ForecastSnapshot>>,
    pub cached_metrics: RwLock<Option<Value>>,
    pub auth_failures: RateLimiter,
    pub assistant_per_client: RateLimiter,
    pub assistant_total: RateLimiter,
    pub download_tokens: DownloadTokens,
    /// Keyed by range and source. Held while computing, so a burst of visitors costs one query.
    pub overview_cache: Mutex<HashMap<(u64, Option<&'static str>), (Instant, HistoryOverview)>>,
}

impl AppState {
    pub fn new(config: AppConfig, db: Db, ml: MlClient) -> Arc<Self> {
        let (ws_tx, _) = broadcast::channel(256);
        let simulator = SimulatorHandle::new(SIM_INTERVAL_S);
        if config.sim_autostart {
            simulator.set_running(true);
        }
        Arc::new(Self {
            auth_failures: RateLimiter::new(10, Duration::from_secs(15 * 60)),
            assistant_per_client: RateLimiter::new(config.assistant_hourly_limit, Duration::from_secs(3600)),
            assistant_total: RateLimiter::new(config.assistant_daily_limit, Duration::from_secs(24 * 3600)),
            download_tokens: DownloadTokens::new(Duration::from_secs(60)),
            overview_cache: Mutex::new(HashMap::new()),
            config,
            db,
            ml,
            simulator,
            mqtt_cmd_tx: RwLock::new(None),
            ws_tx,
            ws_clients: AtomicUsize::new(0),
            ml_online: AtomicBool::new(false),
            llm_configured: AtomicBool::new(false),
            recording_label: RwLock::new(None),
            mqtt_connected: AtomicBool::new(false),
            last_device_ts: AtomicU64::new(0),
            mqtt_error: RwLock::new(None),
            latest_forecast: RwLock::new(None),
            cached_metrics: RwLock::new(None),
        })
    }

    pub async fn status(&self) -> RuntimeStatus {
        let mqtt_topic = self.config.mqtt.as_ref().map(|m| m.telemetry_topic());
        RuntimeStatus {
            mqtt_configured: self.config.mqtt.is_some(),
            mqtt_connected: self.mqtt_connected.load(Ordering::Relaxed),
            mqtt_error: self.mqtt_error.read().await.clone(),
            mqtt_topic,
            ml_online: self.ml_online.load(Ordering::Relaxed),
            llm_configured: self.llm_configured.load(Ordering::Relaxed),
            recording_label: self.recording_label.read().await.clone(),
            simulator_running: self.simulator.is_running(),
            scenario: self.simulator.scenario(),
            scenarios: SCENARIO_NAMES.iter().map(|s| (*s).to_string()).collect(),
            control_locked: self.config.control_password.is_some(),
            ws_clients: self.ws_clients.load(Ordering::Relaxed),
            offline_after_s: OFFLINE_AFTER_S,
        }
    }

    pub fn broadcast_json(&self, msg: &WsMessage) {
        if let Ok(json) = serde_json::to_string(msg) {
            let _ = self.ws_tx.send(json);
        }
    }

    pub async fn broadcast_status(&self) {
        let status = self.status().await;
        self.broadcast_json(&WsMessage::Status {
            server_ts: now_unix_s(),
            status,
        });
    }

    pub async fn set_mqtt_state(&self, connected: bool, error: Option<String>) {
        self.mqtt_connected.store(connected, Ordering::Relaxed);
        *self.mqtt_error.write().await = error;
        self.broadcast_status().await;
    }

    pub async fn refresh_ml_metadata(&self) {
        let info = self.ml.health_info().await;
        let ok = info.as_ref().map(|i| i.ok).unwrap_or(false);
        let llm = info.as_ref().map(|i| i.llm_configured).unwrap_or(false);
        let prev_ok = self.ml_online.swap(ok, Ordering::Relaxed);
        let prev_llm = self.llm_configured.swap(llm, Ordering::Relaxed);
        if ok {
            if let Some(m) = self.ml.metrics().await {
                *self.cached_metrics.write().await = Some(m);
            }
        }
        if prev_ok != ok || prev_llm != llm {
            self.broadcast_status().await;
        }
    }

    pub fn device_online(&self) -> bool {
        now_unix_s() - f64::from_bits(self.last_device_ts.load(Ordering::Relaxed)) <= OFFLINE_AFTER_S
    }

    /// Stores and broadcasts one reading. Simulated ones are dropped while the ESP32 is online, so that
    /// nobody sees them mixed with the real status.
    pub async fn ingest(&self, payload: Value, source: &str) -> Option<TelemetryRow> {
        if source == "sim" && self.device_online() {
            return None;
        }
        let parsed = parse_telemetry(&payload)?;
        let mut row = parsed.row;
        row.ts = now_unix_s();
        row.source = source.to_string();
        if source == "device" {
            self.last_device_ts.store(row.ts.to_bits(), Ordering::Relaxed);
        }
        // Invariant: only real device rows may ever carry a dataset label.
        if source == "device" {
            row.label = self.recording_label.read().await.clone();
        } else {
            row.label = None;
        }

        let edge = if source == "device" {
            parsed.edge_prediction
        } else {
            None
        };

        let prediction = match edge {
            Some(p) => Some((p, "edge")),
            None if self.ml_online.load(Ordering::Relaxed) => {
                self.ml.predict(&row).await.map(|p| (p, "dashboard"))
            }
            None => None,
        };

        if let Some((pred, inference)) = prediction {
            if source == "sim" {
                if let Some((led, vent, angle, fan)) = actuation_for(&pred.label) {
                    row.led = Some(led.to_string());
                    row.vent = Some(vent.to_string());
                    row.servo_angle = Some(angle);
                    row.fan = Some(fan);
                    row.mode = Some("SIM".to_string());
                }
            }
            row.prediction = Some(pred.label);
            row.confidence = Some(pred.confidence);
            row.probabilities = Some(pred.probabilities);
            row.inference = Some(inference.to_string());
        } else if source == "sim" {
            row.mode = Some("SIM".to_string());
        }

        let db_clone = self.db.clone();
        let row_to_insert = row.clone();
        match tokio::task::spawn_blocking(move || db_clone.insert(&row_to_insert)).await {
            Ok(Ok(id)) => row.id = Some(id),
            Ok(Err(err)) => warn!("SQLite insert failed: {err}"),
            Err(err) => warn!("SQLite task join failed: {err}"),
        }

        // Compute 5-minute forecast over the last ~3 minutes of the same source (non-blocking fallback).
        let forecast = if self.ml_online.load(Ordering::Relaxed) {
            let db_hist = self.db.clone();
            let src = row.source.clone();
            let since = row.ts - 180.0;
            if let Ok(Ok(recent)) =
                tokio::task::spawn_blocking(move || db_hist.history(since, Some(&src), Some(120))).await
            {
                let fc = self.ml.forecast(&recent).await;
                *self.latest_forecast.write().await = fc.clone();
                fc
            } else {
                self.latest_forecast.read().await.clone()
            }
        } else {
            None
        };

        self.broadcast_json(&WsMessage::Telemetry {
            server_ts: now_unix_s(),
            row: row.clone(),
            forecast,
        });

        Some(row)
    }

    pub async fn send_command(&self, command: &str) -> Result<(), (axum::http::StatusCode, String)> {
        if !COMMANDS.contains(&command) {
            return Err((
                axum::http::StatusCode::BAD_REQUEST,
                format!("Unknown command '{command}'"),
            ));
        }
        if !self.mqtt_connected.load(Ordering::Relaxed) {
            return Err((
                axum::http::StatusCode::SERVICE_UNAVAILABLE,
                "MQTT is not connected".to_string(),
            ));
        }
        let sender = self.mqtt_cmd_tx.read().await.clone();
        match sender {
            Some(tx) => tx
                .send(command.to_string())
                .await
                .map_err(|_| {
                    (
                        axum::http::StatusCode::SERVICE_UNAVAILABLE,
                        "MQTT bridge channel closed".to_string(),
                    )
                }),
            None => Err((
                axum::http::StatusCode::SERVICE_UNAVAILABLE,
                "MQTT is not configured".to_string(),
            )),
        }
    }
}

pub fn spawn_background_tasks(state: Arc<AppState>) {
    // Periodic ML sidecar health & metrics refresh
    let ml_state = state.clone();
    tokio::spawn(async move {
        ml_state.refresh_ml_metadata().await;
        let mut ticker = tokio::time::interval(Duration::from_secs(10));
        ticker.tick().await;
        loop {
            ticker.tick().await;
            ml_state.refresh_ml_metadata().await;
        }
    });

    // Simulator loop
    let sim_state = state;
    tokio::spawn(async move {
        let mut ticker = tokio::time::interval(Duration::from_secs_f64(SIM_INTERVAL_S));
        ticker.tick().await;
        loop {
            ticker.tick().await;
            if sim_state.simulator.is_running() {
                let payload = sim_state.simulator.step();
                sim_state.ingest(payload, "sim").await;
            }
        }
    });
}
