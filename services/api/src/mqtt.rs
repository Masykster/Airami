use std::sync::Arc;
use std::time::Duration;

use rumqttc::{AsyncClient, Event, Incoming, MqttOptions, QoS, TlsConfiguration, Transport};
use serde_json::Value;
use tokio::sync::mpsc;
use tracing::{info, warn};

use crate::config::MqttConfig;
use crate::state::AppState;
use crate::telemetry::now_unix_s;

pub fn spawn_mqtt_bridge(cfg: MqttConfig, state: Arc<AppState>) -> mpsc::Sender<String> {
    let (cmd_tx, mut cmd_rx) = mpsc::channel::<String>(32);
    let client_id = format!("airami-api-{}", now_unix_s() as u64);
    let telemetry_topic = cfg.telemetry_topic();
    let command_topic = cfg.command_topic();

    let mut options = MqttOptions::new(client_id, &cfg.host, cfg.port);
    options.set_keep_alive(Duration::from_secs(30));
    if !cfg.username.is_empty() {
        options.set_credentials(&cfg.username, &cfg.password);
    }
    if cfg.tls {
        let transport = match cfg.ca_file.as_ref().and_then(|p| std::fs::read(p).ok()) {
            Some(ca) => Transport::tls_with_config(TlsConfiguration::Simple {
                ca,
                alpn: None,
                client_auth: None,
            }),
            None => Transport::tls_with_default_config(),
        };
        options.set_transport(transport);
    }

    let (client, mut eventloop) = AsyncClient::new(options, 32);

    let pub_client = client.clone();
    tokio::spawn(async move {
        while let Some(command) = cmd_rx.recv().await {
            if let Err(err) = pub_client
                .publish(&command_topic, QoS::AtLeastOnce, false, command.as_bytes())
                .await
            {
                warn!("MQTT publish failed for command {command}: {err}");
            }
        }
    });

    tokio::spawn(async move {
        loop {
            match eventloop.poll().await {
                Ok(Event::Incoming(Incoming::ConnAck(_))) => {
                    info!("MQTT connected to {}:{}", cfg.host, cfg.port);
                    state.set_mqtt_state(true, None).await;
                    if let Err(err) = client.subscribe(&telemetry_topic, QoS::AtMostOnce).await {
                        warn!("MQTT subscribe failed: {err}");
                    }
                }
                Ok(Event::Incoming(Incoming::Publish(publish))) => {
                    match serde_json::from_slice::<Value>(&publish.payload) {
                        Ok(payload) => {
                            state.ingest(payload, "device").await;
                        }
                        Err(_) => {
                            warn!("Ignoring non-JSON MQTT payload");
                        }
                    }
                }
                Ok(Event::Incoming(Incoming::Disconnect)) => {
                    state.set_mqtt_state(false, Some("Disconnected".to_string())).await;
                }
                Ok(_) => {}
                Err(err) => {
                    state.set_mqtt_state(false, Some(err.to_string())).await;
                    tokio::time::sleep(Duration::from_secs(3)).await;
                }
            }
        }
    });

    cmd_tx
}
