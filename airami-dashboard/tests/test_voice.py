from array import array
import base64
import http.client
import io
import json
import math
import time
import wave

import pytest
import requests

from airami.config import VoiceSettings, parse_settings
from airami.forecast import Forecaster
from airami.link import Link
from airami.model import Predictor
from airami.store import Store
from airami.voice import (
    VoiceError,
    VoiceResult,
    VoiceService,
    pcm_to_ogg_opus,
    pcm_to_wav,
    resample_pcm_16bit_mono,
    strip_markdown_for_speech,
)
from airami.voice_gateway import VoiceGateway


def _sine_pcm(sample_rate: int, duration_s: float, freq: float = 440.0) -> bytes:
    n = int(sample_rate * duration_s)
    samples = array("h", (int(12000 * math.sin(2.0 * math.pi * freq * i / sample_rate)) for i in range(n)))
    return samples.tobytes()


class FakeResponse:
    def __init__(self, status: int = 200, body: dict | None = None):
        self.status_code = status
        self._body = body if body is not None else {}

    def json(self):
        return self._body


class ScriptedGeminiSession:
    def __init__(self, responses: list[FakeResponse]):
        self.responses = list(responses)
        self.calls: list[tuple[str, dict, dict]] = []

    def post(self, url, json, headers, timeout):
        self.calls.append((url, json, headers))
        item = self.responses.pop(0)
        if isinstance(item, Exception):
            raise item
        return item


def test_parse_settings_voice_falls_back_to_llm_key():
    cfg = parse_settings(
        {
            "llm": {"base_url": "https://example.com/v1", "api_key": "llm-secret", "model": "gemini-2.5-flash"},
            "voice": {"gateway_port": 8888, "voice_name": "Zephyr"},
        }
    )
    assert cfg.voice is not None
    assert cfg.voice.api_key == "llm-secret"
    assert cfg.voice.model == "gemini-2.5-flash-lite"
    assert cfg.voice.tts_model == "gemini-3.8-flash-lite-tts"
    assert cfg.voice.gateway_port == 8888
    assert cfg.voice.voice_name == "Zephyr"

    disabled = parse_settings(
        {
            "llm": {"base_url": "https://example.com/v1", "api_key": "llm-secret", "model": "gemini-2.5-flash"},
            "voice": {"enabled": False},
        }
    )
    assert disabled.voice is None


def test_audio_helpers_wav_resample_and_ogg(monkeypatch):
    pcm_24k = _sine_pcm(24000, 0.5)
    wav_bytes = pcm_to_wav(pcm_24k, sample_rate=24000)
    with wave.open(io.BytesIO(wav_bytes), "rb") as wf:
        assert wf.getnchannels() == 1
        assert wf.getsampwidth() == 2
        assert wf.getframerate() == 24000
        assert wf.getnframes() == 12000

    pcm_16k = resample_pcm_16bit_mono(pcm_24k, 24000, 16000)
    assert len(pcm_16k) == 16000  # 0.5 s * 16000 samples * 2 bytes

    ogg_bytes, mime = pcm_to_ogg_opus(pcm_24k, sample_rate=24000)
    assert mime == "audio/ogg"
    assert ogg_bytes.startswith(b"OggS")

    # Fallback to WAV when ffmpeg is not installed.
    monkeypatch.setattr("airami.voice.shutil.which", lambda _: None)
    fallback_bytes, fallback_mime = pcm_to_ogg_opus(pcm_24k, sample_rate=24000)
    assert fallback_mime == "audio/wav"
    assert fallback_bytes.startswith(b"RIFF")


def test_strip_markdown_for_speech():
    raw = "**BERESIKO**\n- Tutup jendela\n- Pakai `masker` *sekarang*"
    assert strip_markdown_for_speech(raw) == "BERESIKO Tutup jendela Pakai masker sekarang"


def test_voice_service_end_to_end_and_tts_fallback():
    tts_pcm = _sine_pcm(24000, 0.2)
    session = ScriptedGeminiSession(
        [
            FakeResponse(200, {"candidates": [{"content": {"parts": [{"text": "**AMAN**, suhu 30.1 °C."}]}}]}),
            FakeResponse(
                200,
                {
                    "candidates": [
                        {
                            "content": {
                                "parts": [
                                    {
                                        "inlineData": {
                                            "mimeType": "audio/L16;codec=pcm;rate=24000",
                                            "data": base64.b64encode(tts_pcm).decode("ascii"),
                                        }
                                    }
                                ]
                            }
                        }
                    ]
                },
            ),
        ]
    )
    settings = VoiceSettings(
        api_key="super-secret-gemini-key",
        model="gemini-2.5-flash-lite",
        tts_model="gemini-3.8-flash-lite-tts",
    )
    svc = VoiceService(settings, session=session)

    result = svc.answer_audio(b"fake-ogg-bytes", "audio/ogg", "Latest reading: AMAN")
    assert result.answer_text == "AMAN, suhu 30.1 °C."
    assert result.pcm == tts_pcm
    assert result.sample_rate == 24000
    assert result.tts_error is None
    # Key must be sent in header, never in URL query string.
    assert "super-secret-gemini-key" not in session.calls[0][0]
    assert session.calls[0][2]["x-goog-api-key"] == "super-secret-gemini-key"

    # TTS failure degrades cleanly to text-only fallback.
    fallback_session = ScriptedGeminiSession(
        [
            FakeResponse(200, {"candidates": [{"content": {"parts": [{"text": "Kondisi AMAN."}]}}]}),
            FakeResponse(429, {"error": {"message": "quota exceeded"}}),
        ]
    )
    svc_fb = VoiceService(settings, session=fallback_session)
    fb = svc_fb.answer_audio(b"fake-ogg", "audio/ogg", "Latest reading: AMAN")
    assert fb.answer_text == "Kondisi AMAN."
    assert fb.pcm == b""
    assert fb.tts_error is not None and "429" in fb.tts_error


def test_voice_service_never_leaks_api_key_in_errors():
    secret = "gemini-key-should-never-appear"
    session = ScriptedGeminiSession([requests.ConnectionError(f"failed talking with {secret}")])
    svc = VoiceService(VoiceSettings(api_key=secret), session=session)
    with pytest.raises(VoiceError) as exc:
        svc.ask_from_audio(b"abc", "audio/wav", "ctx")
    assert secret not in str(exc.value)


class StubVoiceService:
    def __init__(self, reply_pcm: bytes, sample_rate: int = 24000):
        self.reply_pcm = reply_pcm
        self.sample_rate = sample_rate
        self.seen: list[tuple[bytes, str, str]] = []

    def answer_audio(self, audio_bytes: bytes, mime_type: str, context: str) -> VoiceResult:
        self.seen.append((audio_bytes, mime_type, context))
        return VoiceResult(answer_text="Kondisi beresiko, tutup jendela.", pcm=self.reply_pcm, sample_rate=self.sample_rate)


def test_voice_gateway_chunked_streaming_and_guards(tmp_path):
    store = Store(tmp_path / "db.sqlite")
    store.insert(
        {
            "ts": time.time(),
            "source": "device",
            "temperature": 33.4,
            "humidity": 48.0,
            "light": 1400.0,
            "mq2": 1500.0,
            "sg": 42.0,
            "sd": 5.0,
            "sv": 12.0,
            "wrs": 35.0,
            "prediction": "BERESIKO",
            "confidence": 0.87,
            "probabilities": json.dumps({"AMAN": 0.1, "BERESIKO": 0.87, "BAHAYA": 0.03}),
            "inference": "edge",
            "mode": "AUTO",
            "led": "YELLOW",
            "vent": "PART_CLOSE(90)",
            "fan": 0,
        }
    )
    link = Link(store, Predictor(tmp_path), None)
    stub = StubVoiceService(_sine_pcm(24000, 0.25), sample_rate=24000)
    cfg = VoiceSettings(
        api_key="test-key",
        gateway_host="127.0.0.1",
        gateway_port=0,
        gateway_token="lan-token-123",
        max_audio_seconds=2,
    )
    gw = VoiceGateway(cfg, link, Forecaster(tmp_path), stub, metrics_loader=lambda: None)
    gw.start()
    try:
        assert gw.running and gw.address is not None
        host, port = gw.address

        # 1. Health check
        conn = http.client.HTTPConnection(host, port, timeout=5)
        conn.request("GET", "/health")
        resp = conn.getresponse()
        assert resp.status == 200
        assert json.loads(resp.read())["ok"] is True
        conn.close()

        # 2. Missing token -> 401
        conn = http.client.HTTPConnection(host, port, timeout=5)
        conn.request("POST", "/api/voice/ask", body=b"\x00" * 16000, headers={"Content-Type": "audio/pcm"})
        resp = conn.getresponse()
        resp.read()
        assert resp.status == 401
        conn.close()

        # 3. Too short (<0.4 s) -> 400
        conn = http.client.HTTPConnection(host, port, timeout=5)
        conn.request(
            "POST",
            "/api/voice/ask",
            body=b"\x00" * 1000,
            headers={"Content-Type": "audio/pcm", "X-Airami-Token": "lan-token-123"},
        )
        resp = conn.getresponse()
        resp.read()
        assert resp.status == 400
        conn.close()

        # 4. Chunked ESP32 PCM upload -> 200 resampled 16 kHz PCM stream
        in_pcm = _sine_pcm(16000, 0.6)
        conn = http.client.HTTPConnection(host, port, timeout=5)
        conn.putrequest("POST", "/api/voice/ask")
        conn.putheader("Content-Type", "audio/pcm")
        conn.putheader("X-Sample-Rate", "16000")
        conn.putheader("X-Output-Rate", "16000")
        conn.putheader("X-Airami-Token", "lan-token-123")
        conn.putheader("Transfer-Encoding", "chunked")
        conn.endheaders()
        for off in range(0, len(in_pcm), 512):
            chunk = in_pcm[off : off + 512]
            conn.send(f"{len(chunk):x}\r\n".encode("ascii") + chunk + b"\r\n")
        conn.send(b"0\r\n\r\n")
        resp = conn.getresponse()
        out_pcm = resp.read()
        assert resp.status == 200
        assert resp.getheader("Content-Type") == "audio/pcm"
        assert resp.getheader("X-Sample-Rate") == "16000"
        assert resp.getheader("X-Airami-Status") == "BERESIKO"
        # 0.25 s resampled to 16 kHz 16-bit mono = 8000 bytes
        assert len(out_pcm) == 8000
        assert len(stub.seen) == 1
        assert stub.seen[0][1] == "audio/wav"
        assert "BERESIKO" in stub.seen[0][2]
        conn.close()

        # 5. Oversized payload -> 413
        conn = http.client.HTTPConnection(host, port, timeout=5)
        conn.request(
            "POST",
            "/api/voice/ask",
            body=b"\x00" * (16000 * 2 * 3),
            headers={"Content-Type": "audio/pcm", "X-Airami-Token": "lan-token-123"},
        )
        resp = conn.getresponse()
        resp.read()
        assert resp.status == 413
        conn.close()
    finally:
        gw.stop()
