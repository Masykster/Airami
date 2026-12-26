import pytest
import requests

from airami.config import TelegramSettings
from airami.forecast import Forecaster
from airami.link import Link
from airami.model import Predictor
from airami.store import Store
from airami.telegram_bot import CONTROL_COMMANDS, STALE_MESSAGE_S, TelegramBot, TelegramError

TOKEN = "123:secret-token"
ADMIN, STRANGER = 111, 222


class FakeResponse:
    def __init__(self, status=200, body=None):
        self.status_code = status
        self.body = body if body is not None else {"ok": True, "result": []}

    def json(self):
        return self.body


class FakeSession:
    def __init__(self, response=None, error=None):
        self.calls, self.response, self.error = [], response or FakeResponse(), error

    def post(self, url, json, timeout):
        if self.error:
            raise self.error
        self.calls.append((url, json))
        return self.response


class Clock:
    now = 1_000_000.0

    def __call__(self):
        return self.now


@pytest.fixture
def bot(tmp_path):
    link = Link(Store(tmp_path / "db.sqlite"), Predictor(tmp_path), None)
    sent = []
    link.send_command = lambda command: sent.append(command) or True
    bot = TelegramBot(
        TelegramSettings(TOKEN, frozenset({ADMIN})), link, Forecaster(tmp_path), session=FakeSession(), clock=Clock()
    )
    bot.sent_commands = sent
    return bot


def reading(prediction, ts=1_000_000.0, source="device", **extra):
    return {"ts": ts, "source": source, "prediction": prediction, "confidence": 0.9, "sg": 70.0, "temperature": 33.0, **extra}


def test_authorized_chats_control_the_device(bot):
    reply = bot.handle_message(ADMIN, "/vent_close@AiramiBot", Clock.now)
    assert bot.sent_commands == ["VENT_CLOSE"]
    assert reply.startswith("✅") and "MANUAL" in reply


def test_other_chats_are_read_only(bot):
    for command in CONTROL_COMMANDS:
        reply = bot.handle_message(STRANGER, command, Clock.now)
        assert reply.startswith("🔒") and str(STRANGER) in reply
    assert bot.sent_commands == []
    assert bot.handle_message(STRANGER, "/status", Clock.now) == "No telemetry has been received yet."


def test_commands_fail_clearly_without_mqtt(bot):
    bot.link.send_command = lambda command: False
    assert bot.handle_message(ADMIN, "/auto", Clock.now).startswith("❌")


def test_stale_messages_are_ignored(bot):
    assert bot.handle_message(ADMIN, "/vent_open", Clock.now - STALE_MESSAGE_S - 1) is None
    assert bot.sent_commands == []


def test_status_reports_stored_readings(bot):
    bot.link.store.insert(
        {**reading("AMAN", ts=Clock.now - 5), "humidity": 60.0, "mq2": 950.0, "light": 1800.0, "inference": "edge",
         "mode": "AUTO", "led": "GREEN", "vent": "OPEN_CLEAN(180)", "fan": 0}
    )
    status = bot.status_text()
    assert "AMAN" in status and "on the ESP32" in status and "33.0 °C" in status and "Offline" not in status
    Clock.now += 120
    assert "Offline" in bot.status_text()
    Clock.now -= 120


def test_alerts_fire_on_transitions_only(bot):
    assert bot.alerts_for(reading("AMAN")) == []
    danger = bot.alerts_for(reading("BAHAYA", vent="CLOSED_SMOKE(0)", fan=1))
    assert len(danger) == 1 and "BAHAYA" in danger[0] and "CLOSED_SMOKE(0)" in danger[0]
    assert bot.alerts_for(reading("BAHAYA")) == []
    clear = bot.alerts_for(reading("AMAN"))
    assert len(clear) == 1 and "All clear" in clear[0]
    # Flapping straight back is held by the cooldown.
    assert bot.alerts_for(reading("BAHAYA")) == []


def test_simulated_alerts_are_labelled(bot):
    alert = bot.alerts_for(reading("BAHAYA", source="sim"))[0]
    assert alert.startswith("🧪 <b>SIMULATION</b>")


def test_api_errors_never_expose_the_token(bot):
    bot.session = FakeSession(error=requests.ConnectionError(f"https://api.telegram.org/bot{TOKEN}/sendMessage"))
    with pytest.raises(TelegramError) as raised:
        bot.send(ADMIN, "hi")
    assert TOKEN not in str(raised.value)
    bot.session = FakeSession(FakeResponse(401, {"ok": False}))
    with pytest.raises(TelegramError) as raised:
        bot.send(ADMIN, "hi")
    assert raised.value.fatal


def test_alerts_go_to_control_chats_as_html(bot):
    bot.broadcast("<b>test</b>")
    url, body = bot.session.calls[0]
    assert url.endswith("/sendMessage") and body["chat_id"] == ADMIN and body["parse_mode"] == "HTML"


def test_polling_skips_the_backlog_and_answers_new_messages(bot):
    class ScriptedSession:
        def __init__(self, bot):
            self.bot, self.calls = bot, []

        def post(self, url, json, timeout):
            method = url.rsplit("/", 1)[1]
            self.calls.append((method, json))
            if method == "getUpdates" and json["offset"] == -1:
                return FakeResponse(body={"ok": True, "result": [{"update_id": 41}]})
            if method == "getUpdates":
                self.bot.stop()
                message = {"chat": {"id": ADMIN}, "text": "/led_on", "date": Clock.now}
                return FakeResponse(body={"ok": True, "result": [{"update_id": 42, "message": message}]})
            return FakeResponse()

    bot.session = ScriptedSession(bot)
    bot._poll_loop()
    methods = [method for method, _ in bot.session.calls]
    assert methods == ["setMyCommands", "getUpdates", "getUpdates", "sendMessage"]
    assert bot.session.calls[2][1]["offset"] == 42
    assert bot.sent_commands == ["ON"] and bot._offset == 43


def test_authorized_chat_voice_note_replies_with_text_and_voice(tmp_path):
    from array import array
    import math

    from airami.voice import VoiceResult

    class VoiceSession:
        def __init__(self):
            self.posts = []
            self.gets = []

        def post(self, url, json=None, data=None, files=None, timeout=10):
            method = url.rsplit("/", 1)[1]
            self.posts.append((method, json, data, files))
            if method == "getFile":
                return FakeResponse(body={"ok": True, "result": {"file_path": "voice/file_1.oga"}})
            return FakeResponse()

        def get(self, url, timeout=20):
            self.gets.append(url)
            resp = FakeResponse(status=200)
            resp.content = b"OggS-fake-voice-input"
            return resp

    class StubVoice:
        def __init__(self, result):
            self.result = result
            self.calls = []

        def answer_audio(self, audio_bytes, mime_type, context):
            self.calls.append((audio_bytes, mime_type, context))
            return self.result

    pcm = array("h", (int(8000 * math.sin(2 * math.pi * 440 * i / 24000)) for i in range(4800))).tobytes()
    link = Link(Store(tmp_path / "db.sqlite"), Predictor(tmp_path), None)
    session = VoiceSession()
    stub = StubVoice(VoiceResult(answer_text="Kondisi AMAN, suhu 30 derajat.", pcm=pcm, sample_rate=24000))
    bot = TelegramBot(
        TelegramSettings(TOKEN, frozenset({ADMIN})),
        link,
        Forecaster(tmp_path),
        session=session,
        clock=Clock(),
        voice_service=stub,
        metrics_loader=lambda: None,
    )

    bot.handle_voice(ADMIN, {"file_id": "abc", "duration": 3, "file_size": 4096, "mime_type": "audio/ogg"}, Clock.now)
    methods = [m for m, *_ in session.posts]
    assert methods == ["sendChatAction", "getFile", "sendMessage", "sendVoice"]
    assert session.posts[2][1]["text"] == "Kondisi AMAN, suhu 30 derajat."
    assert "voice" in session.posts[3][3]
    assert len(stub.calls) == 1 and stub.calls[0][0] == b"OggS-fake-voice-input"


def test_unauthorized_chat_voice_note_is_refused(tmp_path):
    called = []

    class StubVoice:
        def answer_audio(self, *args):
            called.append(args)

    link = Link(Store(tmp_path / "db.sqlite"), Predictor(tmp_path), None)
    session = FakeSession()
    bot = TelegramBot(
        TelegramSettings(TOKEN, frozenset({ADMIN})),
        link,
        Forecaster(tmp_path),
        session=session,
        clock=Clock(),
        voice_service=StubVoice(),
    )
    bot.handle_voice(STRANGER, {"file_id": "abc", "duration": 2}, Clock.now)
    assert called == []
    assert len(session.calls) == 1
    assert "🔒" in session.calls[0][1]["text"] and str(STRANGER) in session.calls[0][1]["text"]


def test_voice_note_tts_failure_still_delivers_text_reply(tmp_path):
    from airami.voice import VoiceResult

    class VoiceSession:
        def __init__(self):
            self.posts = []

        def post(self, url, json=None, data=None, files=None, timeout=10):
            method = url.rsplit("/", 1)[1]
            self.posts.append((method, json, data, files))
            if method == "getFile":
                return FakeResponse(body={"ok": True, "result": {"file_path": "voice/file_2.oga"}})
            return FakeResponse()

        def get(self, url, timeout=20):
            resp = FakeResponse(status=200)
            resp.content = b"OggS-fake"
            return resp

    class StubVoice:
        def answer_audio(self, *_):
            return VoiceResult(answer_text="Udara aman.", pcm=b"", tts_error="HTTP 429")

    link = Link(Store(tmp_path / "db.sqlite"), Predictor(tmp_path), None)
    session = VoiceSession()
    bot = TelegramBot(
        TelegramSettings(TOKEN, frozenset({ADMIN})),
        link,
        Forecaster(tmp_path),
        session=session,
        clock=Clock(),
        voice_service=StubVoice(),
        metrics_loader=lambda: None,
    )
    bot.handle_voice(ADMIN, {"file_id": "abc", "duration": 2}, Clock.now)
    methods = [m for m, *_ in session.posts]
    assert methods == ["sendChatAction", "getFile", "sendMessage"]
    assert "Udara aman." in session.posts[2][1]["text"]
    assert "Voice playback unavailable" in session.posts[2][1]["text"]


def test_file_download_error_never_leaks_token(tmp_path):
    class FailingGetSession(FakeSession):
        def post(self, url, json, timeout):
            return FakeResponse(body={"ok": True, "result": {"file_path": "voice/x.oga"}})

        def get(self, url, timeout=20):
            raise requests.ConnectionError(f"GET {url} failed")

    link = Link(Store(tmp_path / "db.sqlite"), Predictor(tmp_path), None)
    bot = TelegramBot(TelegramSettings(TOKEN, frozenset({ADMIN})), link, Forecaster(tmp_path), session=FailingGetSession())
    with pytest.raises(TelegramError) as exc:
        bot._download_file("file-id")
    assert TOKEN not in str(exc.value)
