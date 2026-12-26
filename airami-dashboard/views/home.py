import html
import time

import streamlit as st

from airami.config import LABELS, OFFLINE_AFTER_S, ROOT
from airami.forecast import load_forecast_metrics
from airami.model import load_metrics
from airami.ui import (
    MONO,
    SECONDARY_TEXT,
    STATUS_COLORS,
    TRACK_COLOR,
    inject_global_styles,
    link,
    product_viewer_3d,
)

inject_global_styles()
runtime = link()


def _lamp_html(label: str, lit: bool, size: int = 13) -> str:
    color = STATUS_COLORS[label]
    if lit:
        return (
            f'<span title="{label}" style="width:{size}px;height:{size}px;border-radius:50%;background:{color};'
            f'display:inline-block;box-shadow:0 0 10px color-mix(in srgb,{color} 58%,transparent),'
            'inset 0 -2px 2px rgba(0,0,0,.18),inset 0 1.5px 1.5px rgba(255,255,255,.38)"></span>'
        )
    return (
        f'<span title="{label}" style="width:{size}px;height:{size}px;border-radius:50%;background:{color};'
        'display:inline-block;opacity:.2;box-shadow:inset 0 1px 2px rgba(0,0,0,.28)"></span>'
    )


def _hardware_response_img(label: str) -> str:
    """Animated top-down Airami v16 SVG served as static <img> so DOMPurify never strips SVG tags."""
    slug = label.lower()
    return (
        f'<img src="app/static/model/response_{slug}.svg?v=2" '
        f'alt="Airami v16 {html.escape(label)} hardware response" '
        'style="width:100%;max-height:280px;object-fit:contain;display:block;margin:2px auto"/>'
    )


# ============================================================================
# 1. HERO: OUTCOME + INTERACTIVE 3D AIRAMI V16 HARDWARE
# ============================================================================
latest_once = runtime.store.latest()
esp_online = (
    latest_once is not None
    and latest_once["source"] == "device"
    and (time.time() - latest_once["ts"]) <= OFFLINE_AFTER_S
)
viewer_label = (latest_once or {}).get("prediction") or "AMAN"

hero_left, hero_right = st.columns([1.08, 1.15], gap="large", vertical_alignment="center")

with hero_left:
    st.html(
        '<h1 class="airami-hero-title">Don\'t just measure smoke. Stop it 5 minutes before it fills the room.</h1>'
        '<p class="airami-hero-lead">'
        "Ordinary air monitors only warn you after hazardous haze is already indoors. "
        "Airami predicts dangerous smoke 5 minutes ahead, automatically seals your intake vent "
        "and starts the mitigation fan right on the device, even when Wi-Fi goes down."
        "</p>"
    )
    cta1, cta2 = st.columns([1.15, 1.0])
    if not esp_online and not runtime.simulator.running:
        if cta1.button("Try Live Interactive Demo", type="primary", icon=":material/play_arrow:", width="stretch"):
            runtime.simulator.start()
            st.switch_page("views/live.py")
    else:
        if cta1.button("Open Live Monitor", type="primary", icon=":material/monitoring:", width="stretch"):
            st.switch_page("views/live.py")

    if cta2.button("Ask AI Air Advisor", icon=":material/smart_toy:", width="stretch"):
        st.switch_page("views/assistant.py")

    st.html(
        '<div class="airami-trust-row">'
        '<span class="airami-trust-item">✓ Works 100% offline on ESP32</span>'
        '<span class="airami-trust-item">✓ Auto vent + fan actuation</span>'
        '<span class="airami-trust-item">✓ Zero monthly subscription</span>'
        "</div>"
    )

with hero_right:
    product_viewer_3d(
        active_label=viewer_label,
        height=430,
        viewer_id="hero3d",
    )


st.space("medium")

# ============================================================================
# 2. PROOF STRIP: REAL METRICS FRAMED AS BUYER BENEFITS
# ============================================================================
clf_metrics = load_metrics()
fc_metrics = load_forecast_metrics()

if clf_metrics:
    clf_acc = f"{clf_metrics['accuracy']:.1%}"
    bahaya_recall = clf_metrics.get("per_class", {}).get("BAHAYA", {}).get("recall")
    if clf_metrics["synthetic"]:
        clf_detail = f"Synthetic (dev only) · {clf_metrics['cv_folds']}-fold CV {clf_metrics['cv_accuracy_mean']:.1%}"
    elif bahaya_recall is not None:
        clf_detail = f"{bahaya_recall:.0%} recall on BAHAYA emergencies · {clf_metrics['rows']} real ESP32 readings"
    else:
        clf_detail = f"{clf_metrics['cv_folds']}-fold CV {clf_metrics['cv_accuracy_mean']:.1%} · {clf_metrics['rows']} real ESP32 rows"
else:
    clf_acc = "–"
    clf_detail = "Train on the ML Models page"

if fc_metrics:
    fc_acc = f"{fc_metrics['model']['accuracy']:.1%}"
    fc_delta = fc_metrics["model"]["accuracy"] - fc_metrics["baseline"]["accuracy"]
    fc_tag = "Synthetic (dev only)" if fc_metrics["synthetic"] else f"{fc_metrics['sessions']} real continuous sessions"
    fc_detail = f"{fc_delta:+.1%} ahead of reactive alerts · {fc_tag}"

    sg_mae = fc_metrics["mae"]["sg"]["model"]
    sg_base = fc_metrics["mae"]["sg"]["persistence"]
    sg_gain = (1.0 - sg_mae / sg_base) * 100 if sg_base else 0.0
    temp_mae = fc_metrics["mae"]["temperature"]["model"]
    gain_val = f"{sg_gain:.0f}% sharper"
    gain_detail = f"Gas surge MAE {sg_mae:.1f} vs {sg_base:.1f} persistence · Temp MAE {temp_mae:.2f} °C"
else:
    fc_acc = "–"
    fc_detail = "Needs ≥3 continuous 7-min sessions"
    gain_val = "–"
    gain_detail = "5-minute gas & temperature forecast accuracy"

st.html(
    '<div class="airami-proof-grid">'
    '<div class="airami-proof-card">'
    f'<div class="airami-proof-value">{clf_acc}</div>'
    '<div class="airami-proof-label">Real-hardware detection</div>'
    f'<div class="airami-proof-detail">{html.escape(clf_detail)}</div>'
    "</div>"
    '<div class="airami-proof-card">'
    f'<div class="airami-proof-value">{fc_acc}</div>'
    '<div class="airami-proof-label">5-minute early warning</div>'
    f'<div class="airami-proof-detail">{html.escape(fc_detail)}</div>'
    "</div>"
    '<div class="airami-proof-card">'
    f'<div class="airami-proof-value">{gain_val}</div>'
    '<div class="airami-proof-label">Smoke surge forecasting</div>'
    f'<div class="airami-proof-detail">{html.escape(gain_detail)}</div>'
    "</div>"
    '<div class="airami-proof-card">'
    '<div class="airami-proof-value">Rp 0/mo</div>'
    '<div class="airami-proof-label">No cloud subscription</div>'
    '<div class="airami-proof-detail">Runs natively on ESP32 hardware with free Telegram alerts & open dashboard</div>'
    "</div>"
    "</div>"
)

st.space("medium")

# ============================================================================
# 3. INTERACTIVE PRODUCT DEMO
# ============================================================================
st.html('<h2 class="airami-section-title" style="margin-bottom:14px">See how Airami responds</h2>')

DEMO_SCENARIOS = {
    "Clean Room · AMAN": {
        "label": "AMAN",
        "angle": 180,
        "fan": False,
        "buzzer": "Silent",
        "temp": "27.4 °C",
        "sg": "6 / 100",
        "headline": "Fresh air confirmed. Natural airflow stays wide open.",
        "copy": (
            "Room gas and light levels match the clean-air baseline. Airami keeps the servo vent open at 180° "
            "and idles the mitigation fan to save energy while continuously watching for upward smoke trends."
        ),
        "telegram": (
            "ALL CLEAR · AMAN<br>"
            "Indoor air has returned to clean baseline (Temp 27.4 °C · SG 6). Vent reopened to 180° and fan turned off."
        ),
    },
    "Early Haze · BERESIKO": {
        "label": "BERESIKO",
        "angle": 90,
        "fan": False,
        "buzzer": "Standby",
        "temp": "30.8 °C",
        "sg": "42 / 100",
        "headline": "Smoke rising. Intake throttled before haze builds up.",
        "copy": (
            "Rising MQ-2 gas score and haze darkening trigger BERESIKO immediately. Airami narrows the vent "
            "to 90° and lights the amber indicator while the 5-minute forecaster checks whether danger is approaching."
        ),
        "telegram": (
            "EARLY WARNING · 5-MIN FORECAST<br>"
            "Current state: BERESIKO (SG 42, rising). Forecast predicts BAHAYA within 5 minutes; vent narrowed to 90°. "
            "Reply <code>/vent_close</code> to seal early."
        ),
    },
    "Wildfire Smoke · BAHAYA": {
        "label": "BAHAYA",
        "angle": 0,
        "fan": True,
        "buzzer": "1500 Hz Alarm",
        "temp": "34.2 °C",
        "sg": "88 / 100",
        "headline": "Hazard blocked. Intake sealed, fan engaged, family alerted.",
        "copy": (
            "Dense smoke triggers full autonomous defense directly on the ESP32: the vent seals shut to 0°, "
            "the GPIO27 MOSFET mitigation fan kicks in, the 1500 Hz alarm sounds, and authorized Telegram chats get an instant alert."
        ),
        "telegram": (
            "ALERT · BAHAYA DETECTED<br>"
            "Heavy smoke indoors (Temp 34.2 °C · SG 88). Vent sealed to 0° and mitigation fan is ON. "
            "Use <code>/status</code> or <code>/auto</code> for remote control."
        ),
    },
}

picked = st.segmented_control(
    "Choose a room condition",
    list(DEMO_SCENARIOS),
    default="Wildfire Smoke · BAHAYA",
    label_visibility="collapsed",
)
scenario = DEMO_SCENARIOS[picked or "Wildfire Smoke · BAHAYA"]
demo_lamps = "".join(_lamp_html(name, name == scenario["label"], size=14) for name in LABELS)

st.html(
    '<div class="airami-sim-stage">'
    '<div class="airami-sim-visual">'
    '<div style="display:flex;justify-content:space-between;align-items:center;gap:10px">'
    f'<span style="font-family:{MONO};font-size:12px;{SECONDARY_TEXT}">HARDWARE RESPONSE · {scenario["label"]}</span>'
    f'<div style="display:flex;gap:8px;padding:5px 10px;border:1px solid {TRACK_COLOR};border-radius:999px">{demo_lamps}</div>'
    "</div>"
    f'{_hardware_response_img(scenario["label"])}'
    '<div class="airami-mini-grid">'
    f'<div class="airami-mini-stat"><div class="airami-mini-stat-label">Simulated reading</div>'
    f'<div class="airami-mini-stat-value">{scenario["temp"]} · SG {scenario["sg"]}</div></div>'
    f'<div class="airami-mini-stat"><div class="airami-mini-stat-label">Alarm & override</div>'
    f'<div class="airami-mini-stat-value">{scenario["buzzer"]}</div></div>'
    "</div></div>"
    '<div style="display:flex;flex-direction:column;justify-content:space-between;gap:14px">'
    "<div>"
    f'<div style="font-size:1.12rem;font-weight:500;line-height:1.25;margin-bottom:8px">{html.escape(scenario["headline"])}</div>'
    f'<div style="font-size:0.89rem;line-height:1.6;{SECONDARY_TEXT}">{html.escape(scenario["copy"])}</div>'
    "</div>"
    '<div class="airami-tg-bubble">'
    '<div class="airami-tg-header">Telegram Bot Notification Preview</div>'
    f'<div>{scenario["telegram"]}</div>'
    "</div></div>"
    "</div>"
)

st.space("medium")

# ============================================================================
# 4. COMPARISON TABLE
# ============================================================================
st.html(
    '<h2 class="airami-section-title" style="margin-bottom:16px">Airami vs. ordinary air monitors</h2>'
    '<div class="airami-compare-wrap">'
    '<table class="airami-compare">'
    "<thead><tr>"
    "<th>Capability</th>"
    "<th>Basic Air Monitor</th>"
    "<th>Cloud Smart Home</th>"
    '<th class="is-airami">Airami v3 Edge AIoT</th>'
    "</tr></thead>"
    "<tbody>"
    "<tr><td>Predicts danger 5 minutes ahead</td><td>No (reactive only)</td><td>Rare / paid tier</td>"
    '<td class="is-airami">✓ Yes, trend-aware Random Forest</td></tr>'
    "<tr><td>Seals ventilation &amp; runs mitigation fan automatically</td><td>No, display only</td><td>Requires separate hub</td>"
    '<td class="is-airami">✓ Built-in servo vent (180°→0°) + MOSFET fan</td></tr>'
    "<tr><td>Keeps protecting if Wi-Fi drops</td><td>Display only</td><td>Stops automating</td>"
    '<td class="is-airami">✓ 100% offline edge inference (.mpy)</td></tr>'
    "<tr><td>Auto-calibrates on boot (no manual drift tuning)</td><td>Drifts over time</td><td>Manual reset</td>"
    '<td class="is-airami">✓ 120 s warm-up + baseline-relative scoring</td></tr>'
    "<tr><td>Instant family alerts, remote control &amp; AI advice</td><td>None</td><td>Proprietary app</td>"
    '<td class="is-airami">✓ Telegram bot + Grounded AI + MCP v2</td></tr>'
    "<tr><td>Monthly subscription fee</td><td>Rp 0</td><td>Paid cloud plans</td>"
    '<td class="is-airami">✓ Rp 0, self-hosted &amp; open</td></tr>'
    "</tbody></table></div>"
)

st.space("medium")

# ============================================================================
# 5. USE CASES
# ============================================================================
st.html(
    '<h2 class="airami-section-title" style="margin-bottom:16px">Built for the rooms that matter most</h2>'
    '<div class="airami-usecase-grid">'
    '<div class="airami-usecase-card">'
    '<div class="airami-usecase-tag">Homes &amp; Bedrooms</div>'
    '<div class="airami-usecase-title">Sleep through haze season without waking up to smoke</div>'
    '<div class="airami-usecase-body">'
    "Outdoor Karhutla smoke often spikes after midnight. Airami seals the vent automatically before smoke fills "
    "the bedroom and wakes you on Telegram only on genuine state transitions, never noisy spam."
    "</div></div>"
    '<div class="airami-usecase-card">'
    '<div class="airami-usecase-tag">Classrooms &amp; Campus Labs</div>'
    '<div class="airami-usecase-title">Audit-ready history with plain-language AI explanations</div>'
    '<div class="airami-usecase-body">'
    "Review synchronized sensor timelines up to 7 days, export clean CSV logs in one click, and let staff ask "
    "the grounded AI assistant why air quality changed and what to do next."
    "</div></div>"
    '<div class="airami-usecase-card">'
    '<div class="airami-usecase-tag">Clinics &amp; Smart Facilities</div>'
    '<div class="airami-usecase-title">Five extra minutes for vulnerable occupants &amp; ops teams</div>'
    '<div class="airami-usecase-body">'
    "Early-warning forecasts give nurses and facility operators a 5-minute head start, plus a read-only MCP v2 "
    "server lets modern AI agents query live telemetry safely without touching physical actuators."
    "</div></div>"
    "</div>"
)

st.space("medium")

# ============================================================================
# 6. HOW IT WORKS
# ============================================================================
st.html(
    '<h2 class="airami-section-title" style="margin-bottom:16px">How it works</h2>'
    '<div class="airami-arch-grid">'
    '<div class="airami-arch-step">'
    '<div class="airami-step-num">01 · SENSE</div>'
    '<div class="airami-step-title">Baseline-relative sensing</div>'
    '<div class="airami-step-desc">DHT11, MQ-2, and LDR pass through a 5-sample filter and compute relative SG, SD, and SV scores that stay valid across reboots.</div>'
    '<div class="airami-chip-row"><span class="airami-chip">DHT11</span><span class="airami-chip">MQ-2</span><span class="airami-chip">LDR</span></div>'
    "</div>"
    '<div class="airami-arch-step">'
    '<div class="airami-step-num">02 · ACTUATE</div>'
    '<div class="airami-step-title">Offline edge Random Forest</div>'
    '<div class="airami-step-desc">Exported directly to a Flash-resident C++ header (edge_model.h, 0 B heap) so LEDs, 180°→0° servo vent, fan, and buzzer react with zero Wi-Fi lag.</div>'
    '<div class="airami-chip-row"><span class="airami-chip">edge_model.h</span><span class="airami-chip">WRS fallback</span></div>'
    "</div>"
    '<div class="airami-arch-step">'
    '<div class="airami-step-num">03 · FORECAST</div>'
    '<div class="airami-step-title">5-minute early warning</div>'
    '<div class="airami-step-desc">Encrypted EMQX MQTT TLS streams into SQLite where trend-aware Random Forests forecast class, temperature, and gas 5 minutes ahead.</div>'
    '<div class="airami-chip-row"><span class="airami-chip">MQTT TLS 8883</span><span class="airami-chip">SQLite WAL</span></div>'
    "</div>"
    '<div class="airami-arch-step">'
    '<div class="airami-step-num">04 · CONTROL</div>'
    '<div class="airami-step-title">Human &amp; AI ready</div>'
    '<div class="airami-step-desc">Password-locked remote overrides (auto-returning to AUTO after 5 min), role-gated Telegram control, LLM chat, and read-only MCP.</div>'
    '<div class="airami-chip-row"><span class="airami-chip">Telegram</span><span class="airami-chip">LLM</span><span class="airami-chip">MCP v2</span></div>'
    "</div>"
    "</div>"
)

ref_img = ROOT / "static" / "model" / "v16_print_reference.png"
if ref_img.exists():
    with st.expander("Inspect Airami v16 industrial enclosure blueprint & dimensions (130 × 90 × 47 mm)", icon=":material/view_in_ar:"):
        st.image(
            str(ref_img),
            caption="Airami v16 3-colour PETG enclosure: dark graphite body (130×90×44 mm) with front servo vent door, white top lid with perforated exhaust grille, OLED viewport, 3-LED array, 6 tactile buttons, and cobalt accent strip.",
            width="stretch",
        )

st.space("medium")

# ============================================================================
# 7. HIGH-IMPACT CLOSING CTA + WORKSPACE JUMP BAR
# ============================================================================
st.html(
    '<div class="airami-cta-banner">'
    '<h2 class="airami-cta-title">Watch Airami detect, forecast, and protect a room in real time.</h2>'
    '<p class="airami-cta-sub">'
    "Start the built-in virtual ESP32 in one click, no hardware required."
    "</p>"
    "</div>"
)

b1, b2, b3, b4 = st.columns([1.3, 1.0, 1.0, 1.0])
if b1.button("Launch Live Demo Now", type="primary", icon=":material/rocket_launch:", width="stretch"):
    if not esp_online and not runtime.simulator.running:
        runtime.simulator.start()
    st.switch_page("views/live.py")
if b2.button("Inspect ML Models", icon=":material/model_training:", width="stretch"):
    st.switch_page("views/model.py")
if b3.button("Browse History", icon=":material/timeline:", width="stretch"):
    st.switch_page("views/history.py")
if b4.button("Record Dataset", icon=":material/dataset:", width="stretch"):
    st.switch_page("views/dataset.py")

# --- FOOTER ---
st.html(
    '<div class="airami-footer">'
    "<div>"
    "Airami v3 · Active Indoor Smoke-Exposure Defense &amp; 5-Minute Forecaster<br>"
    "Samsung Innovation Campus Batch 8 (Stage 3) · ESP32 DevKit C V4 · C++ / PlatformIO · scikit-learn · EMQX TLS · Streamlit"
    "</div>"
    '<div style="max-width:48ch">'
    "Scientific note: SG, SD, and SV are baseline-relative MQ-2/LDR indices rather than calibrated ppm or PM2.5 readings. "
    "Prototype thresholds require experimental validation before use as a certified life-safety instrument."
    "</div>"
    "</div>"
)
