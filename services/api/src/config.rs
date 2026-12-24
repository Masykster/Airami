use std::env;
use std::path::PathBuf;

pub const OFFLINE_AFTER_S: f64 = 15.0;
pub const MIN_DATASET_ROWS: usize = 150;
pub const SESSION_GAP_S: f64 = 30.0;

#[derive(Debug, Clone)]
pub struct MqttConfig {
    pub host: String,
    pub port: u16,
    pub username: String,
    pub password: String,
    pub device: String,
    pub tls: bool,
    pub ca_file: Option<PathBuf>,
}

impl MqttConfig {
    pub fn telemetry_topic(&self) -> String {
        format!("iot/{}/telemetry", self.device)
    }

    pub fn command_topic(&self) -> String {
        format!("iot/{}/cmd/led", self.device)
    }
}

#[derive(Debug, Clone)]
pub struct AppConfig {
    pub bind: String,
    pub db_path: PathBuf,
    pub dataset_path: PathBuf,
    pub ml_url: String,
    pub control_password: Option<String>,
    pub web_dist: Option<PathBuf>,
    pub cors_origins: Vec<String>,
    pub mqtt: Option<MqttConfig>,
    pub sim_autostart: bool,
    /// Header in which the reverse proxy passes the visitor's address. Unset means unknown.
    pub client_ip_header: Option<String>,
    pub assistant_hourly_limit: usize,
    pub assistant_daily_limit: usize,
}

impl AppConfig {
    pub fn from_env() -> Self {
        let _ = dotenvy::dotenv();

        let bind = env::var("AIRAMI_BIND").unwrap_or_else(|_| "127.0.0.1:8080".to_string());
        let db_path = env::var("AIRAMI_DB_PATH")
            .map(PathBuf::from)
            .unwrap_or_else(|_| PathBuf::from("../../airami-dashboard/data/airami.db"));
        let dataset_path = env::var("AIRAMI_DATASET_PATH")
            .map(PathBuf::from)
            .unwrap_or_else(|_| PathBuf::from("../../airami-dashboard/data/dataset.csv"));
        let ml_url = env::var("AIRAMI_ML_URL")
            .unwrap_or_else(|_| "http://127.0.0.1:8001".to_string())
            .trim_end_matches('/')
            .to_string();
        let control_password = env::var("AIRAMI_CONTROL_PASSWORD")
            .ok()
            .filter(|v| !v.is_empty());
        let web_dist = env::var("AIRAMI_WEB_DIST")
            .ok()
            .filter(|v| !v.is_empty())
            .map(PathBuf::from);
        let cors_origins = env::var("AIRAMI_CORS_ORIGINS")
            .map(|raw| {
                raw.split(',')
                    .map(|s| s.trim().to_string())
                    .filter(|s| !s.is_empty())
                    .collect()
            })
            .unwrap_or_else(|_| {
                vec![
                    "http://localhost:5173".to_string(),
                    "http://127.0.0.1:5173".to_string(),
                    "http://localhost:4173".to_string(),
                    "http://127.0.0.1:4173".to_string(),
                ]
            });

        let mqtt = env::var("AIRAMI_MQTT_HOST")
            .ok()
            .filter(|v| !v.trim().is_empty())
            .map(|host| MqttConfig {
                host: host.trim().to_string(),
                port: env::var("AIRAMI_MQTT_PORT")
                    .ok()
                    .and_then(|v| v.parse().ok())
                    .unwrap_or(8883),
                username: env::var("AIRAMI_MQTT_USERNAME").unwrap_or_default(),
                password: env::var("AIRAMI_MQTT_PASSWORD").unwrap_or_default(),
                device: env::var("AIRAMI_MQTT_DEVICE")
                    .ok()
                    .filter(|v| !v.trim().is_empty())
                    .unwrap_or_else(|| "esp32-lab-01".to_string()),
                tls: env::var("AIRAMI_MQTT_TLS")
                    .map(|v| !matches!(v.to_ascii_lowercase().as_str(), "0" | "false" | "no"))
                    .unwrap_or(true),
                ca_file: env::var("AIRAMI_MQTT_CA_FILE")
                    .ok()
                    .filter(|v| !v.trim().is_empty())
                    .map(PathBuf::from),
            });

        let sim_autostart = env::var("AIRAMI_SIM_AUTOSTART")
            .map(|v| matches!(v.to_ascii_lowercase().as_str(), "1" | "true" | "yes"))
            .unwrap_or(false);

        let client_ip_header = env::var("AIRAMI_CLIENT_IP_HEADER")
            .ok()
            .filter(|v| !v.trim().is_empty())
            .map(|v| v.trim().to_ascii_lowercase());
        let limit = |name: &str, default: usize| {
            env::var(name).ok().and_then(|v| v.trim().parse().ok()).unwrap_or(default)
        };

        Self {
            bind,
            db_path,
            dataset_path,
            ml_url,
            control_password,
            web_dist,
            cors_origins,
            mqtt,
            sim_autostart,
            client_ip_header,
            assistant_hourly_limit: limit("AIRAMI_ASSISTANT_HOURLY_LIMIT", 10),
            assistant_daily_limit: limit("AIRAMI_ASSISTANT_DAILY_LIMIT", 200),
        }
    }
}

/// Constant-time comparison to avoid timing side-channels on the control password.
pub fn constant_time_eq(a: &str, b: &str) -> bool {
    let ab = a.as_bytes();
    let bb = b.as_bytes();
    let mut diff = ab.len() ^ bb.len();
    let max_len = ab.len().max(bb.len());
    for i in 0..max_len {
        let x = ab.get(i).copied().unwrap_or(0);
        let y = bb.get(i).copied().unwrap_or(0);
        diff |= usize::from(x ^ y);
    }
    diff == 0
}
