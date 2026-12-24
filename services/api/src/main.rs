mod access;
mod config;
mod db;
mod ml_client;
mod mqtt;
mod overview;
mod routes;
mod simulator;
mod state;
mod telemetry;

use std::net::SocketAddr;

use tracing::info;
use tracing_subscriber::EnvFilter;

use crate::config::AppConfig;
use crate::db::Db;
use crate::ml_client::MlClient;
use crate::mqtt::spawn_mqtt_bridge;
use crate::routes::build_router;
use crate::state::{spawn_background_tasks, AppState};

#[tokio::main]
async fn main() {
    tracing_subscriber::fmt()
        .with_env_filter(
            EnvFilter::try_from_default_env().unwrap_or_else(|_| EnvFilter::new("info,airami_api=debug")),
        )
        .init();

    let cfg = AppConfig::from_env();
    let db = Db::open(&cfg.db_path).expect("failed to open SQLite database");
    info!("SQLite WAL ready at {:?}", cfg.db_path);

    let ml = MlClient::new(&cfg.ml_url);
    let state = AppState::new(cfg.clone(), db, ml);

    if let Some(mqtt_cfg) = cfg.mqtt.clone() {
        info!("Starting MQTT bridge for {}:{}", mqtt_cfg.host, mqtt_cfg.port);
        let tx = spawn_mqtt_bridge(mqtt_cfg, state.clone());
        *state.mqtt_cmd_tx.write().await = Some(tx);
    } else {
        info!("MQTT not configured (AIRAMI_MQTT_HOST unset); simulator mode available");
    }

    spawn_background_tasks(state.clone());

    let app = build_router(state);
    let addr: SocketAddr = cfg.bind.parse().expect("invalid AIRAMI_BIND address");
    info!("Airami API listening on http://{addr} (WS at ws://{addr}/ws)");

    let listener = tokio::net::TcpListener::bind(addr)
        .await
        .expect("failed to bind TCP listener");
    axum::serve(listener, app)
        .with_graceful_shutdown(shutdown_signal())
        .await
        .expect("server error");
}

async fn shutdown_signal() {
    let _ = tokio::signal::ctrl_c().await;
    info!("Shutting down Airami API");
}
