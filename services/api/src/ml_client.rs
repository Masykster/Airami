use std::time::Duration;

use reqwest::StatusCode;
use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::telemetry::{ForecastSnapshot, Prediction, TelemetryRow};

#[derive(Clone)]
pub struct MlClient {
    base_url: String,
    http: reqwest::Client,
    long_http: reqwest::Client,
}

#[derive(Debug, Deserialize)]
pub struct HealthInfo {
    pub ok: bool,
    #[serde(default)]
    pub llm_configured: bool,
}

#[derive(Serialize)]
struct PredictReq {
    temperature: Option<f64>,
    humidity: Option<f64>,
    sg: Option<f64>,
    sd: Option<f64>,
    sv: Option<f64>,
}

#[derive(Deserialize)]
struct PredictResp {
    prediction: Option<Prediction>,
}

#[derive(Serialize)]
struct HistoryPoint {
    ts: f64,
    temperature: Option<f64>,
    humidity: Option<f64>,
    sg: Option<f64>,
    sd: Option<f64>,
    sv: Option<f64>,
}

#[derive(Serialize)]
struct ForecastReq {
    rows: Vec<HistoryPoint>,
}

#[derive(Deserialize)]
struct ForecastResp {
    forecast: Option<ForecastSnapshot>,
}

impl MlClient {
    pub fn new(base_url: &str) -> Self {
        let http = reqwest::Client::builder()
            .timeout(Duration::from_millis(1200))
            .build()
            .expect("reqwest client");
        let long_http = reqwest::Client::builder()
            .timeout(Duration::from_secs(90))
            .build()
            .expect("reqwest long client");
        Self {
            base_url: base_url.trim_end_matches('/').to_string(),
            http,
            long_http,
        }
    }

    pub async fn health_info(&self) -> Option<HealthInfo> {
        let resp = self
            .http
            .get(format!("{}/health", self.base_url))
            .send()
            .await
            .ok()?;
        if !resp.status().is_success() {
            return None;
        }
        resp.json::<HealthInfo>().await.ok()
    }

    pub async fn metrics(&self) -> Option<Value> {
        let resp = self
            .http
            .get(format!("{}/metrics", self.base_url))
            .send()
            .await
            .ok()?;
        if !resp.status().is_success() {
            return None;
        }
        resp.json::<Value>().await.ok()
    }

    pub async fn datasets(&self) -> Option<Value> {
        let resp = self
            .http
            .get(format!("{}/datasets", self.base_url))
            .send()
            .await
            .ok()?;
        if !resp.status().is_success() {
            return None;
        }
        resp.json::<Value>().await.ok()
    }

    pub async fn predict(&self, row: &TelemetryRow) -> Option<Prediction> {
        let req = PredictReq {
            temperature: row.temperature,
            humidity: row.humidity,
            sg: row.sg,
            sd: row.sd,
            sv: row.sv,
        };
        if req.temperature.is_none()
            || req.humidity.is_none()
            || req.sg.is_none()
            || req.sd.is_none()
            || req.sv.is_none()
        {
            return None;
        }
        let resp = self
            .http
            .post(format!("{}/predict", self.base_url))
            .json(&req)
            .send()
            .await
            .ok()?;
        if !resp.status().is_success() {
            return None;
        }
        resp.json::<PredictResp>().await.ok()?.prediction
    }

    pub async fn forecast(&self, recent: &[TelemetryRow]) -> Option<ForecastSnapshot> {
        if recent.is_empty() {
            return None;
        }
        let rows = recent
            .iter()
            .map(|r| HistoryPoint {
                ts: r.ts,
                temperature: r.temperature,
                humidity: r.humidity,
                sg: r.sg,
                sd: r.sd,
                sv: r.sv,
            })
            .collect();
        let resp = self
            .http
            .post(format!("{}/forecast", self.base_url))
            .json(&ForecastReq { rows })
            .send()
            .await
            .ok()?;
        if !resp.status().is_success() {
            return None;
        }
        resp.json::<ForecastResp>().await.ok()?.forecast
    }

    pub async fn proxy_post(&self, path: &str, body: Value) -> (StatusCode, Value) {
        let url = format!("{}{}", self.base_url, path);
        match self.long_http.post(url).json(&body).send().await {
            Ok(resp) => {
                let status = resp.status();
                let json = resp
                    .json::<Value>()
                    .await
                    .unwrap_or_else(|_| serde_json::json!({ "error": "Invalid JSON from ML sidecar" }));
                (status, json)
            }
            Err(err) => (
                StatusCode::SERVICE_UNAVAILABLE,
                serde_json::json!({ "error": format!("ML sidecar unavailable: {err}") }),
            ),
        }
    }

    pub async fn proxy_get(&self, path: &str) -> (StatusCode, Value) {
        let url = format!("{}{}", self.base_url, path);
        match self.http.get(url).send().await {
            Ok(resp) => {
                let status = resp.status();
                let json = resp
                    .json::<Value>()
                    .await
                    .unwrap_or_else(|_| serde_json::json!({ "error": "Invalid JSON from ML sidecar" }));
                (status, json)
            }
            Err(err) => (
                StatusCode::SERVICE_UNAVAILABLE,
                serde_json::json!({ "error": format!("ML sidecar unavailable: {err}") }),
            ),
        }
    }
}
