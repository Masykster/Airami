import logging

import streamlit as st

from airami.config import ROOT
from airami.simulator import SCENARIOS
from airami.ui import inject_global_styles, link, settings, telegram_bot, voice_gateway

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")

LOGO_PATH = str(ROOT / "static" / "logo.svg")
LOGO_ICON_PATH = str(ROOT / "static" / "logo-icon.svg")

st.set_page_config(
    page_title="Airami · Indoor Smoke-Exposure Monitor",
    page_icon=LOGO_ICON_PATH,
    layout="wide",
    initial_sidebar_state="collapsed",
)
st.logo(LOGO_PATH, size="large", icon_image=LOGO_ICON_PATH)
inject_global_styles()

home_page = st.Page("views/home.py", title="Home", icon=":material/home:", url_path="", default=True)
live_page = st.Page("views/live.py", title="Live Monitor", icon=":material/monitoring:", url_path="live")
history_page = st.Page("views/history.py", title="History", icon=":material/timeline:", url_path="history")
dataset_page = st.Page("views/dataset.py", title="Dataset", icon=":material/dataset:", url_path="dataset")
model_page = st.Page("views/model.py", title="ML Models", icon=":material/model_training:", url_path="model")
assistant_page = st.Page("views/assistant.py", title="AI Assistant", icon=":material/smart_toy:", url_path="assistant")

navigation = st.navigation(
    [home_page, live_page, history_page, dataset_page, model_page, assistant_page],
    position="top",
)

runtime = link()
bot = telegram_bot()
gateway = voice_gateway()


def connection_lines() -> tuple[str, str]:
    """One quiet line per link; colour only when something is wrong."""
    if settings().mqtt is None:
        mqtt = ":gray[:material/cloud_off: MQTT · not configured]", "MQTT: add an [mqtt] section to secrets.toml (see README)"
    elif runtime.mqtt_connected:
        mqtt = ":material/cloud_done: MQTT · connected", f"MQTT: subscribed to `{settings().mqtt.telemetry_topic}`"
    else:
        mqtt = ":red[:material/cloud_off: MQTT · disconnected]", f"MQTT: {runtime.mqtt_error or 'reconnecting'}"

    if bot is None:
        telegram = ":gray[:material/send: Telegram · not configured]", "Telegram: no bot token in secrets.toml"
    elif bot.error:
        telegram = ":red[:material/error: Telegram · error]", f"Telegram: {bot.error}"
    elif bot.polling:
        telegram = ":material/send: Telegram · online", f"Telegram: {len(bot.settings.control_chat_ids)} control chat(s)"
    else:
        telegram = ":gray[:material/send: Telegram · starting]", "Telegram: starting"

    if gateway is None:
        voice = ":gray[:material/mic_off: Voice · not configured]", "Voice: add a [voice] section to secrets.toml (see README)"
    elif gateway.error:
        voice = ":red[:material/error: Voice · error]", f"Voice gateway: {gateway.error}"
    elif gateway.running and gateway.address:
        voice = ":material/mic: Voice · online", f"Voice gateway: http://{gateway.address[0]}:{gateway.address[1]}/api/voice/ask"
    else:
        voice = ":gray[:material/mic_off: Voice · stopped]", "Voice gateway: stopped"

    return f"{mqtt[0]}  \n{telegram[0]}  \n{voice[0]}", f"{mqtt[1]}  \n{telegram[1]}  \n{voice[1]}"


if navigation == home_page:
    if runtime.recording_label:
        st.error(f"Recording ESP32 readings as **{runtime.recording_label}**", icon=":material/fiber_manual_record:")
else:
    with st.sidebar:
        st.caption("Airami v3 · indoor smoke-exposure monitor")

        if runtime.recording_label:
            st.error(f"Recording ESP32 readings as **{runtime.recording_label}**", icon=":material/fiber_manual_record:")

        st.caption("Connections")
        lines, details = connection_lines()
        st.markdown(lines, help=details)

        st.caption("Simulation")
        simulate = st.toggle(
            "Virtual device", value=runtime.simulator.running, help="Feeds the dashboard from a virtual device"
        )
        if simulate and not runtime.simulator.running:
            runtime.simulator.start()
        elif not simulate and runtime.simulator.running:
            runtime.simulator.stop()
        if simulate:
            runtime.simulator.scenario = st.selectbox(
                "Scenario", list(SCENARIOS), index=list(SCENARIOS).index(runtime.simulator.scenario)
            )

navigation.run()
