use std::f64::consts::TAU;
use std::sync::{Arc, Mutex};

use rand::Rng;
use serde_json::{json, Value};

const TEMP_MIN_C: f64 = 28.0;
const TEMP_MAX_C: f64 = 45.0;
const RH_WET: f64 = 60.0;
const RH_DRY: f64 = 20.0;
const MQ2_BASELINE: f64 = 900.0;
const MQ2_SPAN: f64 = 1800.0;
const LDR_BASELINE: f64 = 1800.0;
const LDR_DROP_RATIO: f64 = 0.60;
const MQ2_RATE_REFERENCE: f64 = 120.0;

const W_SG: f64 = 0.55;
const W_SD: f64 = 0.20;
const W_ST: f64 = 0.10;
const W_SH: f64 = 0.05;
const W_SV: f64 = 0.10;

pub const SIM_INTERVAL_S: f64 = 2.5;

#[derive(Debug, Clone, Copy)]
pub struct Targets {
    pub temperature: f64,
    pub humidity: f64,
    pub mq2: f64,
    pub light: f64,
}

pub const SCENARIO_NAMES: [&str; 6] = [
    "Clean air",
    "Incense",
    "Mosquito coil (far)",
    "Hair dryer",
    "Mosquito coil (close)",
    "Smoke box",
];

pub fn scenario_targets(name: &str) -> Option<Targets> {
    match name {
        "Clean air" => Some(Targets { temperature: 29.0, humidity: 65.0, mq2: 950.0, light: 1800.0 }),
        "Incense" => Some(Targets { temperature: 29.5, humidity: 63.0, mq2: 1600.0, light: 1950.0 }),
        "Mosquito coil (far)" => Some(Targets { temperature: 29.5, humidity: 62.0, mq2: 1450.0, light: 1900.0 }),
        "Hair dryer" => Some(Targets { temperature: 40.0, humidity: 35.0, mq2: 1000.0, light: 1800.0 }),
        "Mosquito coil (close)" => Some(Targets { temperature: 30.5, humidity: 60.0, mq2: 2300.0, light: 2300.0 }),
        "Smoke box" => Some(Targets { temperature: 33.0, humidity: 50.0, mq2: 2900.0, light: 2700.0 }),
        _ => None,
    }
}

fn clamp100(value: f64) -> f64 {
    value.clamp(0.0, 100.0)
}

fn round1(value: f64) -> f64 {
    (value * 10.0).round() / 10.0
}

fn gauss(rng: &mut impl Rng, std_dev: f64) -> f64 {
    let u1 = rng.gen::<f64>().max(1e-12);
    let u2 = rng.gen::<f64>();
    (-2.0 * u1.ln()).sqrt() * (TAU * u2).cos() * std_dev
}

pub fn device_scores(
    temperature: f64,
    humidity: f64,
    light: f64,
    mq2: f64,
    previous_mq2: Option<f64>,
    dt: f64,
) -> (f64, f64, f64, f64, f64, f64) {
    let st = clamp100((temperature - TEMP_MIN_C) * 100.0 / (TEMP_MAX_C - TEMP_MIN_C));
    let sh = clamp100((RH_WET - humidity) * 100.0 / (RH_WET - RH_DRY));
    let sv = clamp100((light - LDR_BASELINE).max(0.0) * 100.0 / (LDR_BASELINE * LDR_DROP_RATIO));
    let sg = clamp100((mq2 - MQ2_BASELINE) * 100.0 / MQ2_SPAN);
    let sd = match previous_mq2 {
        Some(prev) if dt > 0.0 => clamp100((mq2 - prev).max(0.0) * 100.0 / (MQ2_RATE_REFERENCE * dt)),
        _ => 0.0,
    };
    let wrs = W_SG * sg + W_SD * sd + W_ST * st + W_SH * sh + W_SV * sv;
    (sg, sd, st, sh, sv, wrs)
}

#[derive(Debug)]
struct SimInner {
    running: bool,
    scenario: String,
    readings: Targets,
    previous_mq2: Option<f64>,
    interval: f64,
}

#[derive(Clone)]
pub struct SimulatorHandle {
    inner: Arc<Mutex<SimInner>>,
}

impl Default for SimulatorHandle {
    fn default() -> Self {
        Self::new(SIM_INTERVAL_S)
    }
}

impl SimulatorHandle {
    pub fn new(interval: f64) -> Self {
        let initial = scenario_targets("Clean air").expect("valid default scenario");
        Self {
            inner: Arc::new(Mutex::new(SimInner {
                running: false,
                scenario: "Clean air".to_string(),
                readings: initial,
                previous_mq2: None,
                interval,
            })),
        }
    }

    pub fn is_running(&self) -> bool {
        self.inner.lock().map(|g| g.running).unwrap_or(false)
    }

    pub fn scenario(&self) -> String {
        self.inner
            .lock()
            .map(|g| g.scenario.clone())
            .unwrap_or_else(|_| "Clean air".to_string())
    }

    pub fn set_running(&self, running: bool) {
        if let Ok(mut g) = self.inner.lock() {
            g.running = running;
        }
    }

    pub fn set_scenario(&self, scenario: &str) -> bool {
        if scenario_targets(scenario).is_none() {
            return false;
        }
        if let Ok(mut g) = self.inner.lock() {
            g.scenario = scenario.to_string();
        }
        true
    }

    pub fn step(&self) -> Value {
        let mut rng = rand::thread_rng();
        let mut g = self.inner.lock().expect("simulator mutex poisoned");
        let targets = scenario_targets(&g.scenario)
            .unwrap_or_else(|| scenario_targets("Clean air").unwrap());
        let dt = g.interval;

        let alpha_t = 1.0 - (-dt / 90.0).exp();
        let alpha_h = 1.0 - (-dt / 60.0).exp();
        let alpha_l = 1.0 - (-dt / 15.0).exp();
        let mq2_tau = if targets.mq2 > g.readings.mq2 { 25.0 } else { 80.0 };
        let alpha_m = 1.0 - (-dt / mq2_tau).exp();

        g.readings.temperature += alpha_t * (targets.temperature - g.readings.temperature) + gauss(&mut rng, 0.2);
        g.readings.humidity += alpha_h * (targets.humidity - g.readings.humidity) + gauss(&mut rng, 0.8);
        g.readings.light += alpha_l * (targets.light - g.readings.light) + gauss(&mut rng, 15.0);
        g.readings.mq2 += alpha_m * (targets.mq2 - g.readings.mq2) + gauss(&mut rng, 20.0);

        let r = g.readings;
        let (sg, sd, st, sh, sv, wrs) = device_scores(r.temperature, r.humidity, r.light, r.mq2, g.previous_mq2, dt);
        g.previous_mq2 = Some(r.mq2);

        json!({
            "temperature": round1(r.temperature),
            "humidity": r.humidity.round(),
            "light": r.light.round(),
            "mq2": r.mq2.round(),
            "sg": round1(sg),
            "sd": round1(sd),
            "st": round1(st),
            "sh": round1(sh),
            "sv": round1(sv),
            "wrs": round1(wrs),
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn scores_match_firmware_bounds() {
        let (sg, sd, st, sh, sv, wrs) = device_scores(29.0, 65.0, 1800.0, 900.0, None, 2.5);
        assert_eq!(sg, 0.0);
        assert_eq!(sd, 0.0);
        assert!(st > 0.0 && st < 10.0);
        assert_eq!(sh, 0.0);
        assert_eq!(sv, 0.0);
        assert!(wrs >= 0.0 && wrs <= 100.0);

        let (sg2, sd2, _, _, sv2, _) = device_scores(45.0, 20.0, 4000.0, 3500.0, Some(900.0), 2.5);
        assert_eq!(sg2, 100.0);
        assert_eq!(sd2, 100.0);
        assert_eq!(sv2, 100.0);
    }
}
