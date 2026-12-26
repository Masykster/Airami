"""Two-way Telegram bot: alerts, status for anyone, device control for allowlisted chats.

Runs inside the dashboard process (long polling, no public URL needed), so it works only
while the dashboard is running. Talks to the Telegram Bot HTTP API directly with `requests`.
"""

import html
import logging
import queue
import threading
import time
from collections.abc import Callable

import requests

from airami.assistant import build_context
from airami.config import LABELS, OFFLINE_AFTER_S, TelegramSettings
from airami.forecast import Forecaster
from airami.link import Link
from airami.model import load_metrics
from airami.voice import VoiceError, VoiceService, pcm_to_ogg_opus

log = logging.getLogger(__name__)

API_URL = "https://api.telegram.org/bot{token}/{method}"
FILE_URL = "https://api.telegram.org/file/bot{token}/{file_path}"
POLL_TIMEOUT_S = 25
# Messages older than this when they arrive are ignored, so a backlog queued while the dashboard
# was stopped can never move the vent later.
STALE_MESSAGE_S = 60
ALERT_COOLDOWN_S = 300
EARLY_WARNING_REPEAT_S = 600
MAX_TELEGRAM_VOICE_S = 30
MAX_TELEGRAM_VOICE_BYTES = 1_000_000

CONTROL_COMMANDS = {
    "/auto": ("MODE_AUTO", "Switched to AUTO: the model drives the actuators."),
    "/manual": ("MODE_MANUAL", "Switched to MANUAL."),
    "/vent_open": ("VENT_OPEN", "Vent opening."),
    "/vent_close": ("VENT_CLOSE", "Vent closing."),
    "/led_on": ("ON", "All LEDs on."),
    "/led_off": ("OFF", "All LEDs off."),
}
MENU = [
    ("status", "Current readings, prediction and 5-minute forecast"),
    ("auto", "Let the model drive the actuators (authorized chats)"),
    ("manual", "Manual mode (authorized chats)"),
    ("vent_open", "Open the vent (authorized chats)"),
    ("vent_close", "Close the vent (authorized chats)"),
    ("led_on", "All LEDs on (authorized chats)"),
    ("led_off", "All LEDs off (authorized chats)"),
    ("help", "List commands and show your chat ID"),
]
MANUAL_NOTE = "The device stays in MANUAL for up to 5 minutes, then returns to AUTO."
DISCLAIMER = "Automated advice, not a substitute for emergency services."


class TelegramBot:
    def __init__(
        self,
        settings: TelegramSettings,
        link: Link,
        forecaster: Forecaster,
        session: requests.Session | None = None,
        clock: Callable[[], float] = time.time,
        voice_service: VoiceService | None = None,
        metrics_loader: Callable[[], dict | None] = load_metrics,
    ):
        self.settings = settings
        self.link = link
        self.forecaster = forecaster
        self.session = session or requests.Session()
        self.clock = clock
        self.voice = voice_service
        self.metrics_loader = metrics_loader
        self.error: str | None = None
        self.polling = False
        self._offset = 0
        self._readings: queue.Queue[dict] = queue.Queue(maxsize=100)
        self._last_label: dict[str, str] = {}
        self._last_sent: dict[tuple[str, str], float] = {}
        self._stop = threading.Event()

    # Telegram API

    def _call(self, method: str, http_timeout: float = 10, **params) -> dict:
        try:
            response = self.session.post(
                API_URL.format(token=self.settings.token, method=method), json=params, timeout=http_timeout
            )
        except requests.RequestException as err:
            # Never log the exception text: it contains the URL, and the URL contains the token.
            raise TelegramError(f"network error ({err.__class__.__name__})") from None
        if response.status_code == 401:
            raise TelegramError("the bot token was rejected (401)", fatal=True)
        if response.status_code == 409:
            raise TelegramError("another program is polling this bot (409); stop the old Colab notebook")
        try:
            body = response.json()
        except ValueError:
            raise TelegramError(f"{method} failed: HTTP {response.status_code}") from None
        if not body.get("ok"):
            raise TelegramError(f"{method} failed: {body.get('description', response.status_code)}")
        return body

    def _call_multipart(self, method: str, data: dict, files: dict, http_timeout: float = 30) -> dict:
        try:
            response = self.session.post(
                API_URL.format(token=self.settings.token, method=method),
                data=data,
                files=files,
                timeout=http_timeout,
            )
        except requests.RequestException as err:
            raise TelegramError(f"network error ({err.__class__.__name__})") from None
        if response.status_code == 401:
            raise TelegramError("the bot token was rejected (401)", fatal=True)
        try:
            body = response.json()
        except ValueError:
            raise TelegramError(f"{method} failed: HTTP {response.status_code}") from None
        if not body.get("ok"):
            raise TelegramError(f"{method} failed: {body.get('description', response.status_code)}")
        return body

    def _download_file(self, file_id: str) -> bytes:
        meta = self._call("getFile", file_id=file_id)
        file_path = (meta.get("result") or {}).get("file_path")
        if not file_path:
            raise TelegramError("getFile returned no file_path")
        try:
            response = self.session.get(
                FILE_URL.format(token=self.settings.token, file_path=file_path), timeout=20
            )
        except requests.RequestException as err:
            raise TelegramError(f"file download error ({err.__class__.__name__})") from None
        if response.status_code == 401:
            raise TelegramError("the bot token was rejected (401)", fatal=True)
        if response.status_code >= 400:
            raise TelegramError(f"file download failed: HTTP {response.status_code}")
        return response.content

    def send(self, chat_id: int, text: str) -> None:
        self._call("sendMessage", chat_id=chat_id, text=text, parse_mode="HTML", disable_web_page_preview=True)

    def send_voice(self, chat_id: int, audio_bytes: bytes, mime_type: str) -> None:
        if mime_type == "audio/ogg":
            self._call_multipart(
                "sendVoice",
                data={"chat_id": str(chat_id)},
                files={"voice": ("airami-reply.ogg", audio_bytes, "audio/ogg")},
            )
        else:
            self._call_multipart(
                "sendAudio",
                data={"chat_id": str(chat_id), "title": "Airami Assistant"},
                files={"audio": ("airami-reply.wav", audio_bytes, "audio/wav")},
            )

    def broadcast(self, text: str) -> None:
        for chat_id in self.settings.control_chat_ids:
            try:
                self.send(chat_id, text)
            except TelegramError as err:
                self.error = str(err)

    # Lifecycle

    def start(self) -> None:
        self.link.listeners.append(self.notify)
        threading.Thread(target=self._poll_loop, name="telegram-poll", daemon=True).start()
        threading.Thread(target=self._alert_loop, name="telegram-alerts", daemon=True).start()

    def stop(self) -> None:
        self._stop.set()

    def notify(self, row: dict) -> None:
        """Telemetry listener: queues the reading, never blocks the MQTT thread."""
        try:
            self._readings.put_nowait(row)
        except queue.Full:
            pass

    def _poll_loop(self) -> None:
        try:
            self._call("setMyCommands", commands=[{"command": c, "description": d} for c, d in MENU])
            backlog = self._call("getUpdates", offset=-1, timeout=0)["result"]
            if backlog:
                self._offset = backlog[-1]["update_id"] + 1
        except TelegramError as err:
            self.error = str(err)
            if err.fatal:
                return
        while not self._stop.is_set():
            try:
                updates = self._call(
                    "getUpdates", http_timeout=POLL_TIMEOUT_S + 10, offset=self._offset, timeout=POLL_TIMEOUT_S
                )["result"]
                self.polling, self.error = True, None
            except TelegramError as err:
                self.polling, self.error = False, str(err)
                if err.fatal:
                    return
                self._stop.wait(5)
                continue
            for update in updates:
                self._offset = update["update_id"] + 1
                self._handle_update(update)

    def _handle_update(self, update: dict) -> None:
        message = update.get("message") or {}
        chat_id = message.get("chat", {}).get("id")
        if chat_id is None:
            return
        sent_at = message.get("date", 0)
        voice = message.get("voice")
        if voice:
            self.handle_voice(chat_id, voice, sent_at)
            return
        text = message.get("text")
        if not text:
            return
        reply = self.handle_message(chat_id, text, sent_at)
        if reply:
            try:
                self.send(chat_id, reply)
            except TelegramError as err:
                self.error = str(err)

    def _alert_loop(self) -> None:
        while not self._stop.is_set():
            try:
                row = self._readings.get(timeout=1)
            except queue.Empty:
                continue
            for text in self.alerts_for(row):
                self.broadcast(text)

    # Behaviour

    def handle_message(self, chat_id: int, text: str, sent_at: float) -> str | None:
        if self.clock() - sent_at > STALE_MESSAGE_S:
            return None
        command = text.split()[0].split("@")[0].lower()
        if command in ("/start", "/help"):
            return self.help_text(chat_id)
        if command == "/status":
            return self.status_text()
        if command in CONTROL_COMMANDS:
            if chat_id not in self.settings.control_chat_ids:
                log.warning("Refused Telegram command %s from chat %s", command, chat_id)
                return (
                    "🔒 Device control is limited to authorized chats.\n"
                    f"Your chat ID is <code>{chat_id}</code>; an admin can add it to <code>control_chat_ids</code>."
                )
            device_command, done = CONTROL_COMMANDS[command]
            log.info("Telegram command %s from chat %s", device_command, chat_id)
            if not self.link.send_command(device_command):
                return "❌ Not sent: the dashboard is not connected to the MQTT broker."
            note = "" if device_command == "MODE_AUTO" else f"\n{MANUAL_NOTE}"
            return f"✅ {done}{note}"
        return "Unknown command. Send /help for the list."

    def handle_voice(self, chat_id: int, voice: dict, sent_at: float) -> None:
        """Answer an incoming Telegram voice note with grounded text + spoken voice reply."""
        if self.clock() - sent_at > STALE_MESSAGE_S:
            return
        if chat_id not in self.settings.control_chat_ids:
            log.warning("Refused Telegram voice note from unauthorized chat %s", chat_id)
            try:
                self.send(
                    chat_id,
                    "🔒 Voice AI is limited to authorized chats.\n"
                    f"Your chat ID is <code>{chat_id}</code>. You can still use /status.",
                )
            except TelegramError as err:
                self.error = str(err)
            return
        if self.voice is None:
            try:
                self.send(chat_id, "Voice AI is off. Add a <code>[voice]</code> section to secrets.toml.")
            except TelegramError as err:
                self.error = str(err)
            return

        duration = int(voice.get("duration") or 0)
        file_size = int(voice.get("file_size") or 0)
        file_id = voice.get("file_id")
        if not file_id:
            return
        if duration > MAX_TELEGRAM_VOICE_S or file_size > MAX_TELEGRAM_VOICE_BYTES:
            try:
                self.send(chat_id, f"⚠️ Voice note is too long (max {MAX_TELEGRAM_VOICE_S} seconds).")
            except TelegramError as err:
                self.error = str(err)
            return

        try:
            self._call("sendChatAction", chat_id=chat_id, action="record_voice")
        except TelegramError:
            pass

        try:
            ogg_bytes = self._download_file(file_id)
            now = self.clock()
            latest = self.link.store.latest()
            source = latest["source"] if latest else None
            history = self.link.store.history(now - 1800, source=source)
            forecast = self.forecaster.predict(history)
            context = build_context(latest, history, self.metrics_loader(), forecast, now=now)
            mime_type = voice.get("mime_type") or "audio/ogg"
            result = self.voice.answer_audio(ogg_bytes, mime_type, context)
        except VoiceError as err:
            log.warning("Telegram voice AI failed for chat %s: %s", chat_id, err)
            try:
                self.send(chat_id, f"⚠️ Voice AI is unavailable right now ({html.escape(str(err))}).")
            except TelegramError as send_err:
                self.error = str(send_err)
            return
        except TelegramError as err:
            self.error = str(err)
            return

        text_reply = html.escape(result.answer_text)
        if result.tts_error:
            text_reply += "\n\n<i>(Voice playback unavailable right now; text reply shown.)</i>"
        try:
            self.send(chat_id, text_reply)
            if result.pcm:
                audio_out, out_mime = pcm_to_ogg_opus(result.pcm, result.sample_rate)
                if audio_out:
                    self.send_voice(chat_id, audio_out, out_mime)
        except TelegramError as err:
            self.error = str(err)

    def help_text(self, chat_id: int) -> str:
        allowed = chat_id in self.settings.control_chat_ids
        lines = ["<b>Airami bot</b>", *(f"/{command}: {description}" for command, description in MENU)]
        if self.voice is not None:
            lines.append("🎙 Voice note: ask about air quality, forecast, or recommendations (authorized chats, read-only)")
        lines += [
            "",
            f"Your chat ID: <code>{chat_id}</code>",
            "✅ This chat can control the device, use voice Q&amp;A, and receives alerts."
            if allowed
            else "🔒 This chat can read status only.",
        ]
        return "\n".join(lines)

    def status_text(self) -> str:
        row = self.link.store.latest()
        if row is None:
            return "No telemetry has been received yet."
        now = self.clock()
        age = now - row["ts"]
        source = "🧪 Simulation" if row["source"] == "sim" else "ESP32"
        lines = [f"<b>Airami status</b> · {source} · {age:.0f} s ago"]
        if age > OFFLINE_AFTER_S:
            lines.append(f"⚠️ Offline: no reading for {age:.0f} s. Values below are the last known.")
        lines.append(f"🌡 {_fmt(row['temperature'], '.1f', ' °C')} · 💧 {_fmt(row['humidity'], '.0f', ' %')}")
        lines.append(f"🏭 Gas MQ-2 {_fmt(row['mq2'], '.0f')} (SG {_fmt(row['sg'], '.0f')}) · 💡 Light {_fmt(row['light'], '.0f')}")
        if row["prediction"]:
            where = "on the ESP32" if row["inference"] == "edge" else "by the dashboard"
            lines.append(f"🤖 <b>{row['prediction']}</b> ({row['confidence']:.0%}, {where})")
        else:
            lines.append("🤖 No prediction (no trained model).")
        forecast = self.forecaster.predict(self.link.store.history(now - 600, source=row["source"]))
        if forecast:
            lines.append(
                f"🔮 In 5 min: <b>{forecast.label}</b> ({forecast.confidence:.0%}), "
                f"{forecast.values['temperature']:.1f} °C, SG {forecast.values['sg']:.0f}"
            )
        fan = "?" if row["fan"] is None else ("on" if row["fan"] else "off")
        lines.append(
            f"⚙️ Mode {html.escape(row['mode'] or '?')} · LED {html.escape(row['led'] or '?')} · "
            f"vent {html.escape(row['vent'] or '?')} · fan {fan}"
        )
        return "\n".join(lines)

    def alerts_for(self, row: dict) -> list[str]:
        """Alerts on transitions only: entering BAHAYA, leaving it for AMAN, and a forecast of BAHAYA."""
        label = row.get("prediction")
        if label not in LABELS:
            return []
        source = row["source"]
        previous = self._last_label.get(source)
        self._last_label[source] = label
        prefix = "🧪 <b>SIMULATION</b>\n" if source == "sim" else ""
        alerts = []
        if label == "BAHAYA" and previous != "BAHAYA" and self._due(source, "danger", ALERT_COOLDOWN_S):
            alerts.append(
                f"{prefix}🚨 <b>BAHAYA: smoke danger detected</b> ({row['confidence']:.0%})\n"
                f"Gas SG {_fmt(row.get('sg'), '.0f')}, {_fmt(row.get('temperature'), '.1f', ' °C')}.\n"
                f"Device: vent {html.escape(row.get('vent') or '?')}, fan "
                f"{'on' if row.get('fan') else 'off'}.\n"
                f"Leave the room if smoke is visible or breathing is difficult. {DISCLAIMER}"
            )
        elif label == "AMAN" and previous == "BAHAYA" and self._due(source, "clear", ALERT_COOLDOWN_S):
            alerts.append(f"{prefix}✅ <b>All clear</b>: air is back to AMAN ({row['confidence']:.0%}).")
        if label != "BAHAYA":
            forecast = self.forecaster.predict(self.link.store.history(row["ts"] - 600, source=source))
            if forecast and forecast.label == "BAHAYA" and self._due(source, "early", EARLY_WARNING_REPEAT_S):
                alerts.append(
                    f"{prefix}⚠️ <b>Early warning</b>: BAHAYA forecast within 5 minutes "
                    f"({forecast.confidence:.0%}). Now {label}, gas SG {_fmt(row.get('sg'), '.0f')}.\n{DISCLAIMER}"
                )
        return alerts

    def _due(self, source: str, kind: str, cooldown: float) -> bool:
        now = self.clock()
        if now - self._last_sent.get((source, kind), float("-inf")) < cooldown:
            return False
        self._last_sent[(source, kind)] = now
        return True


class TelegramError(Exception):
    def __init__(self, message: str, fatal: bool = False):
        super().__init__(message)
        self.fatal = fatal


def _fmt(value, spec: str, unit: str = "") -> str:
    return "?" if value is None else f"{value:{spec}}{unit}"
