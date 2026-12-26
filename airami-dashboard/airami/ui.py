"""Streamlit glue shared by the views: process-wide singletons, the chart style, the
condition components drawn in the device's LED colours, and the control lock."""

import hmac
import html
import re

import pandas as pd
import plotly.graph_objects as go
import streamlit as st
from plotly.subplots import make_subplots

from airami.config import DB_PATH, LABELS, MODEL_DIR, Settings, parse_settings
from airami.forecast import Forecaster
from airami.link import Link
from airami.model import Predictor
from airami.store import Store
from airami.telegram_bot import TelegramBot
from airami.viewer3d import render_viewer_html
from airami.voice import VoiceService
from airami.voice_gateway import VoiceGateway

# The colours of the device's own LEDs: the only place status colour appears. Keep them in
# step with greenColor, yellowColor and redColor in .streamlit/config.toml.
STATUS_COLORS = {"AMAN": "#0aac23", "BERESIKO": "#fbb315", "BAHAYA": "#dc3c3d"}
LED_STATUS = {"GREEN": "AMAN", "YELLOW": "BERESIKO", "RED": "BAHAYA"}

ACCENT = "#2b63d9"  # primaryColor: the one series a chart is about
NEUTRAL = "#85858d"  # every other series; reads on the light and the dark theme
GRID_COLOR = "rgba(128,128,128,0.14)"
TRACK_COLOR = "rgba(128,128,128,0.2)"
SANS = "IBM Plex Sans, sans-serif"
MONO = "IBM Plex Mono, ui-monospace, monospace"
DASHES = ("solid", "dot", "dash", "dashdot")
# Text roles for HTML blocks, derived from the theme's text colour so both themes work.
SECONDARY_TEXT = "color:color-mix(in srgb, currentColor 72%, transparent)"
MUTED_TEXT = "color:color-mix(in srgb, currentColor 58%, transparent)"
TIME_TICKS = [
    {"dtickrange": [None, 86_400_000], "value": "%H:%M"},
    {"dtickrange": [86_400_000, None], "value": "%d %b"},
]


@st.cache_resource
def settings() -> Settings:
    try:
        secrets = st.secrets.to_dict()
    except Exception:
        secrets = {}
    return parse_settings(secrets)


@st.cache_resource
def link() -> Link:
    return Link(Store(DB_PATH), Predictor(MODEL_DIR), settings().mqtt)


@st.cache_resource
def forecaster() -> Forecaster:
    return Forecaster(MODEL_DIR)


@st.cache_resource
def voice_service() -> VoiceService | None:
    if settings().voice is None:
        return None
    return VoiceService(settings().voice)


@st.cache_resource
def voice_gateway() -> VoiceGateway | None:
    cfg = settings().voice
    service = voice_service()
    if cfg is None or service is None:
        return None
    gw = VoiceGateway(cfg, link(), forecaster(), service)
    gw.start()
    return gw


@st.cache_resource
def telegram_bot() -> TelegramBot | None:
    if settings().telegram is None:
        return None
    bot = TelegramBot(settings().telegram, link(), forecaster(), voice_service=voice_service())
    bot.start()
    return bot


def style_figure(figure: go.Figure, title: str, height: int, **layout) -> go.Figure:
    """The one chart style: transparent so it follows the theme, mono figures on the axes."""
    figure.update_layout(
        {
            "title": {"text": title, "font": {"size": 14, "weight": 500}, "x": 0, "xref": "container", "pad": {"l": 8}},
            "font": {"family": SANS, "size": 12},
            "height": height,
            "margin": {"l": 8, "r": 8, "t": 40 if title else 16, "b": 8},
            "paper_bgcolor": "rgba(0,0,0,0)",
            "plot_bgcolor": "rgba(0,0,0,0)",
            "legend": {"orientation": "h", "y": 1.02, "yanchor": "bottom", "x": 1, "xanchor": "right"},
            "hoverlabel": {"font": {"family": MONO, "size": 12}},
        }
        | layout
    )
    figure.update_xaxes(showgrid=False, tickfont={"family": MONO, "size": 11})
    figure.update_yaxes(gridcolor=GRID_COLOR, zeroline=False, tickfont={"family": MONO, "size": 11})
    return figure


def _time_axis(figure: go.Figure) -> None:
    figure.update_xaxes(tickformatstops=TIME_TICKS, hoverformat="%d %b %H:%M:%S")


def _add_condition_strip(figure: go.Figure, df: pd.DataFrame, row: int) -> None:
    """The model's class over time as a strip of LED colours under a chart."""
    known = df[df["prediction"].isin(LABELS)]
    step = df["ts"].diff().median()
    figure.add_bar(
        x=known["time"],
        y=[1] * len(known),
        width=(step if pd.notna(step) and step > 0 else 2.5) * 1000 * 1.25,
        marker={"color": known["prediction"].map(STATUS_COLORS).tolist(), "line": {"width": 0}},
        text=known["prediction"],
        textposition="none",
        customdata=(known["confidence"].fillna(0) * 100).round(),
        hovertemplate="%{text} %{customdata:.0f}%<extra></extra>",
        name="Condition",
        showlegend=False,
        row=row,
        col=1,
    )
    figure.update_yaxes(
        range=[0, 1], showgrid=False, fixedrange=True, tickvals=[0.5], ticktext=["Condition"], row=row, col=1
    )


def trend_chart(
    df: pd.DataFrame,
    column: str,
    title: str,
    *,
    unit: str = "",
    digits: int = 0,
    height: int = 200,
    lead: bool = False,
    forecast: tuple[pd.Timestamp, float] | None = None,
    conditions: bool = False,
) -> go.Figure:
    """One measure over time. The lead chart of a page draws in the accent and carries the
    condition strip; the others stay neutral."""
    color = ACCENT if lead else NEUTRAL
    figure = make_subplots(
        rows=2 if conditions else 1,
        cols=1,
        shared_xaxes=True,
        row_heights=[0.88, 0.12] if conditions else None,
        vertical_spacing=0.08,
    )
    hover = f"%{{y:.{digits}f}}{unit}"
    figure.add_scatter(
        x=df["time"],
        y=df[column],
        name=title,
        mode="lines",
        line={"width": 2 if lead else 1.5, "color": color},
        hovertemplate=hover,
        row=1,
        col=1,
    )
    if forecast and not df.empty:
        at, value = forecast
        figure.add_scatter(
            x=[df["time"].iloc[-1], at],
            y=[df[column].iloc[-1], value],
            name="In 5 minutes",
            mode="lines+markers",
            line={"width": 1.5, "dash": "dot", "color": color},
            marker={"size": [0, 7], "color": color},
            hovertemplate=hover,
            row=1,
            col=1,
        )
    if conditions:
        _add_condition_strip(figure, df, row=2)
    style_figure(figure, title, height, hovermode="x unified", showlegend=False)
    _time_axis(figure)
    return figure


HISTORY_PANELS = [
    # (series, title, hover unit, decimals, relative height); the gas sensor leads the page.
    ({"temperature": "Temperature"}, "Temperature (°C)", " °C", 1, 1.0),
    ({"humidity": "Humidity"}, "Humidity (%)", " %", 0, 1.0),
    ({"mq2": "MQ-2"}, "Gas sensor (MQ-2, ADC)", "", 0, 1.6),
    ({"light": "LDR"}, "Light (LDR, ADC, rises when dark)", "", 0, 1.0),
    ({"wrs": "WRS", "sg": "Gas (SG)", "sd": "Gas rise (SD)", "sv": "Darkening (SV)"}, "Relative scores (0-100)", "", 1, 1.2),
]
LEAD_COLUMN = "mq2"
SCORES_ROW = 5


def history_chart(df: pd.DataFrame) -> go.Figure:
    """Stacked panels on one time axis, so zoom and hover stay in sync across sensors."""
    has_prediction = bool(df["prediction"].isin(LABELS).any())
    heights = [panel[4] for panel in HISTORY_PANELS] + ([0.22] if has_prediction else [])
    titles = [panel[1] for panel in HISTORY_PANELS] + ([""] if has_prediction else [])
    figure = make_subplots(
        rows=len(heights), cols=1, shared_xaxes=True, vertical_spacing=0.035, row_heights=heights, subplot_titles=titles
    )
    for row, (series, _, unit, digits, _) in enumerate(HISTORY_PANELS, start=1):
        for index, (column, name) in enumerate(series.items()):
            lead = column == LEAD_COLUMN
            figure.add_scatter(
                x=df["time"],
                y=df[column],
                name=name,
                mode="lines",
                line={
                    "width": 2 if lead else (1.6 if index == 0 else 1.1),
                    "color": ACCENT if lead else NEUTRAL,
                    "dash": DASHES[index],
                },
                hovertemplate=f"%{{y:.{digits}f}}{unit}",
                showlegend=len(series) > 1,
                legend="legend2",
                row=row,
                col=1,
            )
    if has_prediction:
        _add_condition_strip(figure, df, row=len(heights))
    style_figure(figure, "", int(150 * sum(heights)) + 80, hovermode="x unified", margin={"l": 8, "r": 8, "t": 40, "b": 8})
    _time_axis(figure)
    figure.update_annotations(font={"size": 12, "weight": 500}, x=0, xanchor="left")
    # The scores legend sits on the scores panel, not above the whole stack.
    top = figure.layout[f"yaxis{SCORES_ROW}"].domain[1]
    figure.update_layout(
        legend2={"orientation": "h", "x": 1, "xanchor": "right", "y": top, "yanchor": "bottom", "font": {"size": 11}}
    )
    return figure


def led_dot(label: str) -> str:
    """The signature detail: a dot in the LED colour of a condition, as inline HTML."""
    return (
        f'<span style="display:inline-block;width:8px;height:8px;border-radius:50%;'
        f'background:{STATUS_COLORS[label]};margin-right:8px;position:relative;top:-1px"></span>'
    )


def _lamp(label: str, lit: bool) -> str:
    color = STATUS_COLORS[label]
    if lit:
        return (
            f'<span title="{label}" style="width:16px;height:16px;border-radius:50%;background:{color};'
            'box-shadow:inset 0 -2px 3px rgba(0,0,0,.18),inset 0 2px 2px rgba(255,255,255,.35)"></span>'
        )
    return (
        f'<span style="width:16px;height:16px;border-radius:50%;background:{color};opacity:.2;'
        'box-shadow:inset 0 1px 2px rgba(0,0,0,.3)"></span>'
    )


def _probability(label: str, probability: float, active: bool) -> str:
    fill = STATUS_COLORS[label] if active else NEUTRAL
    return (
        '<div style="display:flex;flex-direction:column;gap:8px">'
        f'<div style="display:flex;justify-content:space-between;font-size:13px;{"" if active else MUTED_TEXT}">'
        f'<span>{label}</span><span style="font-family:{MONO}">{probability:.0%}</span></div>'
        f'<div style="height:4px;border-radius:2px;background:{TRACK_COLOR}">'
        f'<div style="width:{probability:.1%};height:100%;border-radius:2px;background:{fill}"></div></div></div>'
    )


def led_panel(label: str, confidence: float, probabilities: dict[str, float], note: str) -> None:
    """The current class as the device shows it: three LEDs, one lit, with the class
    probabilities below. The lit LED is the only colour in the block."""
    lamps = "".join(_lamp(name, name == label) for name in LABELS)
    cells = "".join(_probability(name, probabilities.get(name, 0.0), name == label) for name in LABELS)
    st.html(
        '<div style="display:flex;flex-direction:column;gap:20px">'
        f'<div style="font-size:13px;{MUTED_TEXT}">Current condition</div>'
        '<div style="display:flex;align-items:center;gap:20px">'
        f'<div style="display:flex;gap:8px;padding:8px 12px;border:1px solid {TRACK_COLOR};border-radius:8px">{lamps}</div>'
        '<div>'
        f'<div style="font-size:36px;font-weight:500;line-height:1.05;letter-spacing:-0.01em">{html.escape(label)}</div>'
        f'<div style="font-size:13px;margin-top:8px;{SECONDARY_TEXT}">'
        f'<span style="font-family:{MONO}">{confidence:.0%}</span> confidence · {html.escape(note)}</div>'
        "</div></div>"
        f'<div style="display:grid;grid-template-columns:repeat(3,1fr);gap:16px">{cells}</div>'
        "</div>"
    )


def condition_label(label: str, confidence: float) -> None:
    st.html(
        f'<div style="font-size:22px;font-weight:500;line-height:1.2">{led_dot(label)}{html.escape(label)}</div>'
        f'<div style="font-size:13px;margin-top:4px;{SECONDARY_TEXT}">'
        f'<span style="font-family:{MONO}">{confidence:.0%}</span> confidence</div>'
    )


def condition_bar(title: str, counts: dict[str, int], scale: int, notes: dict[str, str]) -> None:
    """Shares of each condition as one bar in LED colours, with a legend of dots."""
    segments = "".join(
        f'<div style="width:{counts[label] / scale:.2%};background:{STATUS_COLORS[label]}"></div>'
        for label in LABELS
        if counts.get(label)
    )
    legend = "".join(
        f'<span>{led_dot(label)}{label} <span style="font-family:{MONO};{MUTED_TEXT}">{html.escape(notes[label])}</span></span>'
        for label in LABELS
    )
    st.html(
        '<div style="display:flex;flex-direction:column;gap:8px">'
        f'<div style="font-size:13px;{SECONDARY_TEXT}">{html.escape(title)}</div>'
        f'<div style="display:flex;gap:2px;height:8px;border-radius:4px;overflow:hidden;background:{TRACK_COLOR}">{segments}</div>'
        f'<div style="display:flex;flex-wrap:wrap;gap:8px 24px;font-size:13px">{legend}</div>'
        "</div>"
    )


MODES = {"AUTO": "Auto", "MANUAL": "Manual", "SIM": "Simulation"}
VENTS = {"OPEN_CLEAN": "Open", "PART_CLOSE": "Half closed", "CLOSED_SMOKE": "Closed"}


def _words(token: str) -> str:
    return html.escape(token.replace("_", " ").capitalize())


def _led(value: str | None) -> str:
    if value in LED_STATUS:
        return led_dot(LED_STATUS[value]) + value.capitalize()
    if value == "ON":
        return "".join(led_dot(label) for label in LABELS) + "All on"
    if value == "OFF":
        return f'<span style="{MUTED_TEXT}">Off</span>'
    return _words(value) if value else "–"


def _vent(value: str | None) -> str:
    if not value:
        return "–"
    match = re.fullmatch(r"([A-Z_]+)\((\d+)\)", value)
    if not match:
        return _words(value)
    name, angle = match.groups()
    return f'{VENTS.get(name) or _words(name)} <span style="font-family:{MONO};{MUTED_TEXT}">{angle}°</span>'


def device_state(latest: dict) -> None:
    """The actuators as a quiet two-column list; only the LED row carries colour."""
    fan = latest["fan"]
    rows = [
        ("Mode", html.escape(MODES.get(latest["mode"]) or latest["mode"] or "–")),
        ("LED", _led(latest["led"])),
        ("Vent", _vent(latest["vent"])),
        ("Fan", "–" if fan is None else ("On" if fan else "Off")),
    ]
    status = latest["device_status"]
    if status:
        rows.append(("Actuated as", led_dot(status) + status if status in STATUS_COLORS else _words(status)))
    if latest["wrs"] is not None:
        rows.append(("WRS index", f'<span style="font-family:{MONO}">{latest["wrs"]:.1f}</span>'))
    cells = "".join(f'<span style="{MUTED_TEXT}">{name}</span><span>{value}</span>' for name, value in rows)
    st.html(
        '<div style="display:grid;grid-template-columns:max-content 1fr;column-gap:24px;row-gap:8px;font-size:14px">'
        f"{cells}</div>"
    )


def controls_unlocked() -> bool:
    """Device commands need the control password when one is configured."""
    password = settings().control_password
    if password is None or st.session_state.get("controls_unlocked"):
        return True
    entered = st.text_input("Control password", type="password", key="control_password_input")
    if entered and hmac.compare_digest(entered.encode(), password.encode()):
        st.session_state["controls_unlocked"] = True
        st.rerun()
    elif entered:
        st.error("Wrong password.")
    return False


GLOBAL_CSS = f"""
<style>
  :root {{
    --airami-accent: {ACCENT};
    --airami-green: {STATUS_COLORS["AMAN"]};
    --airami-yellow: {STATUS_COLORS["BERESIKO"]};
    --airami-red: {STATUS_COLORS["BAHAYA"]};
    --airami-mono: {MONO};
    --airami-border: color-mix(in srgb, currentColor 13%, transparent);
    --airami-border-strong: color-mix(in srgb, currentColor 22%, transparent);
    --airami-surface: color-mix(in srgb, currentColor 3.5%, transparent);
    --airami-surface-elevated: color-mix(in srgb, currentColor 5.5%, transparent);
    --airami-text-2: color-mix(in srgb, currentColor 74%, transparent);
    --airami-text-3: color-mix(in srgb, currentColor 56%, transparent);
  }}

  /* Constrain content to a clean web-app measure on ultra-wide displays */
  .stMainBlockContainer {{
    max-width: 1260px;
    margin-left: auto;
    margin-right: auto;
    padding-bottom: 4rem;
  }}

  /* Live figures keep their width while they update */
  [data-testid='stMetricValue'], [data-testid='stMetricDelta'] {{
    font-variant-numeric: tabular-nums;
  }}

  /* Subtle top navbar border polish */
  header[data-testid='stHeader'] {{
    border-bottom: 1px solid var(--airami-border);
    backdrop-filter: blur(10px);
  }}

  /* Hide default Streamlit footer */
  footer {{
    visibility: hidden;
  }}

  @keyframes airami-pulse {{
    0%, 100% {{ opacity: 1; transform: scale(1); }}
    50% {{ opacity: 0.45; transform: scale(0.86); }}
  }}

  @keyframes airami-spin {{
    from {{ transform: rotate(0deg); }}
    to {{ transform: rotate(360deg); }}
  }}

  @keyframes airami-ripple {{
    0% {{ transform: scale(0.75); opacity: 0.72; }}
    100% {{ transform: scale(1.65); opacity: 0; }}
  }}

  @keyframes airami-flow {{
    0% {{ stroke-dashoffset: 24; opacity: 0.35; }}
    50% {{ opacity: 0.9; }}
    100% {{ stroke-dashoffset: 0; opacity: 0.35; }}
  }}

  @keyframes airami-led-breathe {{
    0%, 100% {{ opacity: 0.55; transform: scale(1); }}
    50% {{ opacity: 0.18; transform: scale(1.38); }}
  }}

  @keyframes airami-oled-blink {{
    0%, 49% {{ opacity: 1; }}
    50%, 100% {{ opacity: 0.25; }}
  }}

  .airami-fan-spinning {{
    transform-box: fill-box;
    transform-origin: center;
    animation: airami-spin 0.65s linear infinite;
  }}

  .airami-alarm-ring {{
    transform-box: fill-box;
    transform-origin: center;
    animation: airami-ripple 1.6s ease-out infinite;
  }}

  .airami-alarm-ring-2 {{
    transform-box: fill-box;
    transform-origin: center;
    animation: airami-ripple 1.6s ease-out 0.8s infinite;
  }}

  .airami-led-halo {{
    transform-box: fill-box;
    transform-origin: center;
    animation: airami-led-breathe 1.8s ease-in-out infinite;
  }}

  .airami-led-halo-fast {{
    transform-box: fill-box;
    transform-origin: center;
    animation: airami-led-breathe 0.75s ease-in-out infinite;
  }}

  .airami-air-stream {{
    stroke-dasharray: 5 7;
    animation: airami-flow 1.4s linear infinite;
  }}

  .airami-oled-dot {{
    animation: airami-oled-blink 1.2s step-end infinite;
  }}

  .airami-eyebrow {{
    display: inline-flex;
    align-items: center;
    gap: 8px;
    padding: 5px 12px;
    border-radius: 999px;
    border: 1px solid var(--airami-border);
    background: var(--airami-surface);
    font-family: var(--airami-mono);
    font-size: 11.5px;
    letter-spacing: 0.06em;
    text-transform: uppercase;
    color: var(--airami-text-2);
    margin-bottom: 18px;
  }}

  .airami-pulse-dot {{
    width: 8px;
    height: 8px;
    border-radius: 50%;
    display: inline-block;
    animation: airami-pulse 2.2s ease-in-out infinite;
  }}

  .airami-hero-title {{
    font-size: clamp(2.1rem, 3.8vw, 3.25rem);
    font-weight: 500;
    line-height: 1.08;
    letter-spacing: -0.025em;
    margin: 0 0 18px 0;
  }}

  .airami-hero-lead {{
    font-size: 1.06rem;
    line-height: 1.62;
    color: var(--airami-text-2);
    max-width: 56ch;
    margin: 0 0 8px 0;
  }}

  .airami-section-kicker {{
    font-family: var(--airami-mono);
    font-size: 11.5px;
    letter-spacing: 0.08em;
    text-transform: uppercase;
    color: var(--airami-accent);
    margin: 0 0 6px 0;
  }}

  .airami-section-title {{
    font-size: clamp(1.35rem, 2.2vw, 1.85rem);
    font-weight: 500;
    letter-spacing: -0.018em;
    line-height: 1.2;
    margin: 0 0 8px 0;
  }}

  .airami-section-sub {{
    font-size: 0.96rem;
    line-height: 1.58;
    color: var(--airami-text-2);
    max-width: 66ch;
    margin: 0 0 20px 0;
  }}

  .airami-page-header {{
    padding-bottom: 12px;
    margin-bottom: 4px;
    border-bottom: 1px solid var(--airami-border);
  }}

  .airami-page-header h1 {{
    font-size: 1.85rem;
    font-weight: 500;
    letter-spacing: -0.018em;
    line-height: 1.15;
    margin: 0;
  }}

  .airami-page-header p {{
    font-size: 0.94rem;
    color: var(--airami-text-2);
    margin: 6px 0 0 0;
    max-width: 72ch;
  }}

  /* Proof metrics strip */
  .airami-proof-grid {{
    display: grid;
    grid-template-columns: repeat(4, minmax(0, 1fr));
    gap: 14px;
    margin: 8px 0 8px 0;
  }}

  .airami-proof-card {{
    padding: 18px 20px;
    border-radius: 12px;
    border: 1px solid var(--airami-border);
    background: var(--airami-surface);
  }}

  .airami-proof-value {{
    font-family: var(--airami-mono);
    font-size: 1.75rem;
    font-weight: 500;
    line-height: 1.1;
    letter-spacing: -0.02em;
    margin-bottom: 6px;
  }}

  .airami-proof-label {{
    font-size: 0.88rem;
    font-weight: 500;
    margin-bottom: 4px;
  }}

  .airami-proof-detail {{
    font-size: 0.8rem;
    color: var(--airami-text-3);
    line-height: 1.45;
  }}

  /* Hardware preview card on hero */
  .airami-device-card {{
    padding: 22px 24px;
    border-radius: 14px;
    border: 1px solid var(--airami-border-strong);
    background:
      radial-gradient(circle at 100% 0%, color-mix(in srgb, var(--airami-accent) 9%, transparent), transparent 56%),
      var(--airami-surface);
    display: flex;
    flex-direction: column;
    gap: 18px;
  }}

  .airami-device-head {{
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 12px;
    padding-bottom: 12px;
    border-bottom: 1px solid var(--airami-border);
  }}

  .airami-mini-grid {{
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 10px;
  }}

  .airami-mini-stat {{
    padding: 10px 12px;
    border-radius: 9px;
    border: 1px solid var(--airami-border);
    background: color-mix(in srgb, currentColor 2.5%, transparent);
  }}

  .airami-mini-stat-label {{
    font-size: 11.5px;
    color: var(--airami-text-3);
    margin-bottom: 4px;
  }}

  .airami-mini-stat-value {{
    font-family: var(--airami-mono);
    font-size: 1.05rem;
    font-weight: 500;
    font-variant-numeric: tabular-nums;
  }}

  /* Three-state automated response cards */
  .airami-state-grid {{
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 14px;
  }}

  .airami-state-card {{
    padding: 20px;
    border-radius: 12px;
    border: 1px solid var(--airami-border);
    background: var(--airami-surface);
    display: flex;
    flex-direction: column;
    gap: 12px;
  }}

  .airami-state-head {{
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
  }}

  .airami-state-name {{
    display: inline-flex;
    align-items: center;
    gap: 10px;
    font-size: 1.05rem;
    font-weight: 500;
    letter-spacing: 0.01em;
  }}

  .airami-state-tag {{
    font-family: var(--airami-mono);
    font-size: 11.5px;
    padding: 3px 8px;
    border-radius: 999px;
    border: 1px solid var(--airami-border);
    color: var(--airami-text-2);
  }}

  .airami-spec-list {{
    display: grid;
    grid-template-columns: max-content 1fr;
    gap: 6px 16px;
    font-size: 0.85rem;
    padding-top: 8px;
    border-top: 1px solid var(--airami-border);
  }}

  .airami-spec-key {{
    color: var(--airami-text-3);
  }}

  .airami-spec-val {{
    font-family: var(--airami-mono);
    font-size: 0.82rem;
    text-align: right;
  }}

  /* Architecture 4-step pipeline */
  .airami-arch-grid {{
    display: grid;
    grid-template-columns: repeat(4, minmax(0, 1fr));
    gap: 14px;
  }}

  .airami-arch-step {{
    padding: 18px;
    border-radius: 12px;
    border: 1px solid var(--airami-border);
    background: var(--airami-surface);
    display: flex;
    flex-direction: column;
    gap: 8px;
  }}

  .airami-step-num {{
    font-family: var(--airami-mono);
    font-size: 11.5px;
    color: var(--airami-accent);
    letter-spacing: 0.06em;
  }}

  .airami-step-title {{
    font-size: 0.98rem;
    font-weight: 500;
  }}

  .airami-step-desc {{
    font-size: 0.84rem;
    line-height: 1.55;
    color: var(--airami-text-2);
  }}

  .airami-chip-row {{
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
    margin-top: auto;
    padding-top: 8px;
  }}

  .airami-chip {{
    font-family: var(--airami-mono);
    font-size: 11px;
    padding: 2px 7px;
    border-radius: 6px;
    border: 1px solid var(--airami-border);
    color: var(--airami-text-2);
  }}

  /* Trust bar under hero CTAs */
  .airami-trust-row {{
    display: flex;
    flex-wrap: wrap;
    gap: 10px 22px;
    margin-top: 16px;
    font-size: 0.83rem;
    color: var(--airami-text-3);
  }}

  .airami-trust-item {{
    display: inline-flex;
    align-items: center;
    gap: 6px;
  }}

  /* Interactive hardware demo stage */
  .airami-sim-stage {{
    display: grid;
    grid-template-columns: 1.25fr 1fr;
    gap: 16px;
    padding: 22px;
    border-radius: 14px;
    border: 1px solid var(--airami-border-strong);
    background: var(--airami-surface);
    margin-top: 10px;
  }}

  .airami-sim-visual {{
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    gap: 16px;
    padding: 18px;
    border-radius: 11px;
    border: 1px solid var(--airami-border);
    background: color-mix(in srgb, currentColor 2.5%, transparent);
  }}

  .airami-tg-bubble {{
    padding: 14px 16px;
    border-radius: 11px;
    border: 1px solid var(--airami-border);
    background: color-mix(in srgb, var(--airami-accent) 7%, transparent);
    font-size: 0.84rem;
    line-height: 1.5;
  }}

  .airami-tg-header {{
    font-family: var(--airami-mono);
    font-size: 11px;
    letter-spacing: 0.05em;
    text-transform: uppercase;
    color: var(--airami-accent);
    margin-bottom: 6px;
  }}

  /* Comparison matrix */
  .airami-compare-wrap {{
    border-radius: 14px;
    border: 1px solid var(--airami-border);
    overflow-x: auto;
    background: var(--airami-surface);
  }}

  .airami-compare {{
    width: 100%;
    border-collapse: collapse;
    font-size: 0.88rem;
  }}

  .airami-compare th,
  .airami-compare td {{
    padding: 14px 18px;
    text-align: left;
    border-bottom: 1px solid var(--airami-border);
  }}

  .airami-compare tr:last-child td {{
    border-bottom: none;
  }}

  .airami-compare th {{
    font-size: 0.78rem;
    font-family: var(--airami-mono);
    text-transform: uppercase;
    letter-spacing: 0.06em;
    color: var(--airami-text-3);
  }}

  .airami-compare th.is-airami,
  .airami-compare td.is-airami {{
    background: color-mix(in srgb, var(--airami-accent) 8%, transparent);
    font-weight: 500;
  }}

  .airami-compare th.is-airami {{
    color: var(--airami-accent);
  }}

  /* Use-case cards */
  .airami-usecase-grid {{
    display: grid;
    grid-template-columns: repeat(3, minmax(0, 1fr));
    gap: 14px;
  }}

  .airami-usecase-card {{
    padding: 22px;
    border-radius: 12px;
    border: 1px solid var(--airami-border);
    background: var(--airami-surface);
    display: flex;
    flex-direction: column;
    gap: 10px;
    transition: border-color 0.18s ease, transform 0.18s ease;
  }}

  .airami-usecase-card:hover {{
    border-color: var(--airami-border-strong);
    transform: translateY(-2px);
  }}

  .airami-usecase-tag {{
    font-family: var(--airami-mono);
    font-size: 11px;
    letter-spacing: 0.06em;
    text-transform: uppercase;
    color: var(--airami-accent);
  }}

  .airami-usecase-title {{
    font-size: 1.05rem;
    font-weight: 500;
    line-height: 1.25;
  }}

  .airami-usecase-body {{
    font-size: 0.87rem;
    line-height: 1.58;
    color: var(--airami-text-2);
  }}

  /* Closing CTA banner */
  .airami-cta-banner {{
    padding: 28px 30px;
    border-radius: 16px;
    border: 1px solid color-mix(in srgb, var(--airami-accent) 35%, var(--airami-border));
    background:
      radial-gradient(circle at 92% 15%, color-mix(in srgb, var(--airami-accent) 16%, transparent), transparent 55%),
      var(--airami-surface);
    margin-bottom: 14px;
  }}

  .airami-cta-title {{
    font-size: clamp(1.35rem, 2.3vw, 1.9rem);
    font-weight: 500;
    letter-spacing: -0.02em;
    line-height: 1.18;
    margin: 0 0 8px 0;
  }}

  .airami-cta-sub {{
    font-size: 0.96rem;
    color: var(--airami-text-2);
    max-width: 60ch;
    margin: 0;
    line-height: 1.55;
  }}

  /* Footer */
  .airami-footer {{
    margin-top: 28px;
    padding-top: 20px;
    border-top: 1px solid var(--airami-border);
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: flex-start;
    gap: 16px 32px;
    font-size: 0.82rem;
    color: var(--airami-text-3);
    line-height: 1.55;
  }}

  @media (max-width: 960px) {{
    .airami-proof-grid,
    .airami-arch-grid {{
      grid-template-columns: repeat(2, minmax(0, 1fr));
    }}
    .airami-state-grid,
    .airami-usecase-grid,
    .airami-sim-stage {{
      grid-template-columns: 1fr;
    }}
  }}

  @media (max-width: 600px) {{
    .airami-proof-grid,
    .airami-arch-grid {{
      grid-template-columns: 1fr;
    }}
  }}
</style>
"""


def inject_global_styles() -> None:
    st.html(GLOBAL_CSS)


def page_header(eyebrow: str, title: str, subtitle: str = "") -> None:
    sub_html = f"<p>{html.escape(subtitle)}</p>" if subtitle else ""
    st.html(
        '<div class="airami-page-header">'
        f"<h1>{html.escape(title)}</h1>"
        f"{sub_html}"
        "</div>"
    )


def product_viewer_3d(
    *,
    active_label: str | None = "AMAN",
    height: int = 440,
    viewer_id: str = "airami3d",
) -> None:
    """Interactive WebGL2 3D showcase of the real Airami v16 printed enclosure."""
    st.html(
        render_viewer_html(
            active_label=active_label,
            height=height,
            viewer_id=viewer_id,
        ),
        unsafe_allow_javascript=True,
    )

