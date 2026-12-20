use std::collections::BTreeMap;
use std::time::{SystemTime, UNIX_EPOCH};

use serde::{Deserialize, Serialize};
use serde_json::Value;

pub const LABELS: [&str; 3] = ["AMAN", "BERESIKO", "BAHAYA"];
pub const COMMANDS: [&str; 6] = [
    "MODE_AUTO",
    "MODE_MANUAL",
    "ON",
    "OFF",
    "VENT_OPEN",
    "VENT_CLOSE",
];
pub const SUMMARY_FIELDS: [&str; 7] = [
    "temperature",
    "humidity",
    "mq2",
    "light",
    "sg",
    "sd",
    "sv",
];

pub fn now_unix_s() -> f64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs_f64())
        .unwrap_or(0.0)
}

pub fn actuation_for(label: &str) -> Option<(&'static str, &'static str, i64, i64)> {
    match label {
        "AMAN" => Some(("GREEN", "OPEN_CLEAN(180)", 180, 0)),
        "BERESIKO" => Some(("YELLOW", "PART_CLOSE(90)", 90, 0)),
        "BAHAYA" => Some(("RED", "CLOSED_SMOKE(0)", 0, 1)),
        _ => None,
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq)]
pub struct Prediction {
    pub label: String,
    pub confidence: f64,
    pub probabilities: BTreeMap<String, f64>,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct TelemetryRow {
    #[serde(skip_serializing_if = "Option::is_none")]
    pub id: Option<i64>,
    pub ts: f64,
    pub source: String,
    pub temperature: Option<f64>,
    pub humidity: Option<f64>,
    pub light: Option<f64>,
    pub mq2: Option<f64>,
    pub sg: Option<f64>,
    pub sd: Option<f64>,
    pub st: Option<f64>,
    pub sh: Option<f64>,
    pub sv: Option<f64>,
    pub wrs: Option<f64>,
    pub device_status: Option<String>,
    pub led: Option<String>,
    pub vent: Option<String>,
    pub servo_angle: Option<i64>,
    pub fan: Option<i64>,
    pub mode: Option<String>,
    pub prediction: Option<String>,
    pub confidence: Option<f64>,
    pub probabilities: Option<BTreeMap<String, f64>>,
    pub label: Option<String>,
    pub inference: Option<String>,
    pub engine: Option<String>,
    pub device_model: Option<String>,
}

#[derive(Debug, Clone, Default)]
pub struct ParsedTelemetry {
    pub row: TelemetryRow,
    pub edge_prediction: Option<Prediction>,
}

impl ParsedTelemetry {
    pub fn has_any_field(&self) -> bool {
        let r = &self.row;
        r.temperature.is_some()
            || r.humidity.is_some()
            || r.light.is_some()
            || r.mq2.is_some()
            || r.sg.is_some()
            || r.sd.is_some()
            || r.st.is_some()
            || r.sh.is_some()
            || r.sv.is_some()
            || r.wrs.is_some()
            || r.servo_angle.is_some()
            || r.device_status.is_some()
            || r.led.is_some()
            || r.vent.is_some()
            || r.mode.is_some()
            || r.engine.is_some()
            || r.device_model.is_some()
            || r.fan.is_some()
            || self.edge_prediction.is_some()
    }
}

fn finite_num(map: &serde_json::Map<String, Value>, key: &str) -> Option<f64> {
    let val = map.get(key)?;
    if val.is_boolean() {
        return None;
    }
    let f = val.as_f64()?;
    f.is_finite().then_some(f)
}

fn bounded_str(map: &serde_json::Map<String, Value>, key: &str) -> Option<String> {
    let s = map.get(key)?.as_str()?;
    (s.chars().count() <= 40).then(|| s.to_string())
}

fn parse_edge_prediction(map: &serde_json::Map<String, Value>) -> Option<Prediction> {
    let label = map.get("prediction")?.as_str()?;
    if !LABELS.contains(&label) {
        return None;
    }
    let confidence = finite_num(map, "confidence")?;
    if !(0.0..=1.0).contains(&confidence) {
        return None;
    }
    let probs_obj = map.get("probabilities")?.as_object()?;
    if probs_obj.len() != LABELS.len() {
        return None;
    }
    let mut probabilities = BTreeMap::new();
    for &name in &LABELS {
        let p = probs_obj.get(name).and_then(|v| {
            if v.is_boolean() {
                None
            } else {
                v.as_f64()
            }
        })?;
        if !p.is_finite() || !(0.0..=1.0).contains(&p) {
            return None;
        }
        probabilities.insert(name.to_string(), p);
    }
    Some(Prediction {
        label: label.to_string(),
        confidence,
        probabilities,
    })
}

/// Validates untrusted telemetry JSON strictly matching `airami/link.py::parse_telemetry`.
pub fn parse_telemetry(payload: &Value) -> Option<ParsedTelemetry> {
    let map = payload.as_object()?;
    let mut row = TelemetryRow::default();
    row.temperature = finite_num(map, "temperature");
    row.humidity = finite_num(map, "humidity");
    row.light = finite_num(map, "light");
    row.mq2 = finite_num(map, "mq2");
    row.sg = finite_num(map, "sg");
    row.sd = finite_num(map, "sd");
    row.st = finite_num(map, "st");
    row.sh = finite_num(map, "sh");
    row.sv = finite_num(map, "sv");
    row.wrs = finite_num(map, "wrs");
    row.servo_angle = finite_num(map, "servo_angle").map(|v| v.round() as i64);

    row.device_status = bounded_str(map, "status");
    row.led = bounded_str(map, "led");
    row.vent = bounded_str(map, "vent");
    row.mode = bounded_str(map, "mode");
    row.engine = bounded_str(map, "engine");
    row.device_model = bounded_str(map, "model");

    if let Some(fan) = map.get("fan").and_then(|v| v.as_bool()) {
        row.fan = Some(if fan { 1 } else { 0 });
    }

    let edge_prediction = parse_edge_prediction(map);
    let parsed = ParsedTelemetry {
        row,
        edge_prediction,
    };
    parsed.has_any_field().then_some(parsed)
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ForecastSnapshot {
    pub at_ts: f64,
    pub label: String,
    pub confidence: f64,
    pub probabilities: BTreeMap<String, f64>,
    pub values: BTreeMap<String, f64>,
}

#[derive(Debug, Clone, Serialize)]
pub struct RuntimeStatus {
    pub mqtt_configured: bool,
    pub mqtt_connected: bool,
    pub mqtt_error: Option<String>,
    pub mqtt_topic: Option<String>,
    pub ml_online: bool,
    pub llm_configured: bool,
    pub recording_label: Option<String>,
    pub simulator_running: bool,
    pub scenario: String,
    pub scenarios: Vec<String>,
    pub control_locked: bool,
    pub ws_clients: usize,
    pub offline_after_s: f64,
}

#[derive(Debug, Clone, Serialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub enum WsMessage {
    Snapshot {
        server_ts: f64,
        status: RuntimeStatus,
        latest: Option<TelemetryRow>,
        forecast: Option<ForecastSnapshot>,
        recent: Vec<TelemetryRow>,
        metrics: Option<Value>,
    },
    Telemetry {
        server_ts: f64,
        row: TelemetryRow,
        forecast: Option<ForecastSnapshot>,
    },
    Status {
        server_ts: f64,
        status: RuntimeStatus,
    },
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn rejects_invalid_payloads_and_booleans() {
        assert!(parse_telemetry(&json!("hello")).is_none());
        assert!(parse_telemetry(&json!({})).is_none());
        assert!(parse_telemetry(&json!({"temperature": true, "humidity": "hot"})).is_none());
        assert!(parse_telemetry(&json!({"unknown": 123})).is_none());
    }

    #[test]
    fn parses_valid_edge_prediction_and_drops_bad_ones() {
        let valid = json!({
            "temperature": 29.5,
            "humidity": 62.0,
            "fan": true,
            "status": "AMAN",
            "prediction": "AMAN",
            "confidence": 0.91,
            "probabilities": {"AMAN": 0.91, "BERESIKO": 0.07, "BAHAYA": 0.02},
            "engine": "edge-ml",
            "model": "2026-12-07T14:19:45+00:00",
            "extra_ignored": 999
        });
        let parsed = parse_telemetry(&valid).expect("should parse");
        assert_eq!(parsed.row.temperature, Some(29.5));
        assert_eq!(parsed.row.fan, Some(1));
        assert_eq!(parsed.row.device_status.as_deref(), Some("AMAN"));
        let edge = parsed.edge_prediction.expect("edge prediction expected");
        assert_eq!(edge.label, "AMAN");
        assert!((edge.confidence - 0.91).abs() < 1e-9);

        let bad_prob = json!({
            "temperature": 30.0,
            "prediction": "AMAN",
            "confidence": 1.2,
            "probabilities": {"AMAN": 0.5, "BERESIKO": 0.5, "BAHAYA": 0.0}
        });
        let parsed2 = parse_telemetry(&bad_prob).expect("numeric field still valid");
        assert!(parsed2.edge_prediction.is_none());
    }
}
