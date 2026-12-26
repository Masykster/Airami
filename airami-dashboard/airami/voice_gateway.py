"""Lightweight LAN HTTP Voice Gateway for the ESP32 Push-to-Talk hardware.

Accepts streamed 16-bit mono PCM (chunked Transfer-Encoding or Content-Length) from the ESP32
over local HTTP, grounds the question in Airami's latest telemetry + 30-min history + 5-min
forecast, calls Google Gemini (native audio understanding + TTS) via VoiceService, and streams
16 kHz 16-bit mono PCM back for MAX98357A I2S playback.
"""

import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import logging
import threading
import time
from typing import Callable

from airami.assistant import build_context
from airami.config import VoiceSettings
from airami.forecast import Forecaster
from airami.link import Link
from airami.model import load_metrics
from airami.voice import VoiceError, VoiceService, pcm_to_wav, resample_pcm_16bit_mono

log = logging.getLogger(__name__)

DEFAULT_ESP32_SAMPLE_RATE = 16000
MIN_RECORDING_S = 0.4
MIN_SAMPLE_RATE = 8000
MAX_SAMPLE_RATE = 48000


class PayloadTooLargeError(Exception):
    pass


class BadChunkedBodyError(Exception):
    pass


def _read_chunked_body(rfile, max_bytes: int) -> bytes:
    """Read an HTTP/1.1 Transfer-Encoding: chunked body up to max_bytes."""
    chunks: list[bytes] = []
    total = 0
    while True:
        size_line = rfile.readline(64)
        if not size_line:
            raise BadChunkedBodyError("Unexpected EOF while reading chunk size")
        size_token = size_line.split(b";", 1)[0].strip()
        try:
            chunk_size = int(size_token, 16)
        except ValueError:
            raise BadChunkedBodyError("Invalid chunk size") from None
        if chunk_size < 0:
            raise BadChunkedBodyError("Negative chunk size")
        if chunk_size == 0:
            # Consume optional trailing headers until blank line.
            while True:
                trailer = rfile.readline(256)
                if not trailer or trailer in (b"\r\n", b"\n"):
                    break
            break
        total += chunk_size
        if total > max_bytes:
            raise PayloadTooLargeError(f"Audio exceeds limit ({max_bytes} bytes)")
        data = rfile.read(chunk_size)
        if len(data) != chunk_size:
            raise BadChunkedBodyError("Truncated chunk payload")
        chunks.append(data)
        crlf = rfile.readline(4)
        if crlf not in (b"\r\n", b"\n"):
            raise BadChunkedBodyError("Missing chunk CRLF terminator")
    return b"".join(chunks)


def _read_fixed_body(rfile, content_length: int, max_bytes: int) -> bytes:
    if content_length < 0:
        raise BadChunkedBodyError("Invalid Content-Length")
    if content_length > max_bytes:
        raise PayloadTooLargeError(f"Audio exceeds limit ({max_bytes} bytes)")
    if content_length == 0:
        return b""
    return rfile.read(content_length)


def _parse_sample_rate(raw: str | None, default: int = DEFAULT_ESP32_SAMPLE_RATE) -> int:
    if not raw:
        return default
    try:
        rate = int(raw.strip())
    except ValueError:
        return default
    return max(MIN_SAMPLE_RATE, min(MAX_SAMPLE_RATE, rate))


class _ReusableThreadingHTTPServer(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True


class VoiceGateway:
    def __init__(
        self,
        settings: VoiceSettings,
        link: Link,
        forecaster: Forecaster,
        voice: VoiceService,
        metrics_loader: Callable[[], dict | None] = load_metrics,
        clock: Callable[[], float] = time.time,
    ):
        self.settings = settings
        self.link = link
        self.forecaster = forecaster
        self.voice = voice
        self.metrics_loader = metrics_loader
        self.clock = clock
        self.running = False
        self.error: str | None = None
        self.address: tuple[str, int] | None = None
        self._server: _ReusableThreadingHTTPServer | None = None
        self._thread: threading.Thread | None = None
        self._busy = threading.Lock()

    def build_live_context(self) -> tuple[str, str]:
        """Build the latest grounded Airami context and current status label."""
        now = self.clock()
        latest = self.link.store.latest()
        source = latest["source"] if latest else None
        history = self.link.store.history(now - 1800, source=source)
        forecast = self.forecaster.predict(history)
        context = build_context(latest, history, self.metrics_loader(), forecast, now=now)
        status = (latest or {}).get("prediction") or "UNKNOWN"
        return context, status

    def start(self) -> None:
        gateway = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, format: str, *args) -> None:
                log.info("VoiceGateway %s - %s", self.client_address[0], format % args)

            def _send_json(self, status: int, body: dict) -> None:
                raw = json.dumps(body).encode("utf-8")
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(raw)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(raw)

            def _check_auth(self) -> bool:
                expected = gateway.settings.gateway_token
                if not expected:
                    return True
                provided = self.headers.get("X-Airami-Token", "")
                return hmac.compare_digest(provided.encode("utf-8"), expected.encode("utf-8"))

            def do_GET(self) -> None:
                if self.path.split("?", 1)[0] == "/health":
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "voice_ready": True,
                            "model": gateway.settings.model,
                            "tts_model": gateway.settings.tts_model,
                        },
                    )
                    return
                self._send_json(404, {"error": "not found"})

            def do_POST(self) -> None:
                if self.path.split("?", 1)[0] != "/api/voice/ask":
                    self._send_json(404, {"error": "not found"})
                    return
                if not self._check_auth():
                    self._send_json(401, {"error": "unauthorized"})
                    return

                content_type = (self.headers.get("Content-Type") or "audio/pcm").split(";", 1)[0].strip().lower()
                in_rate = _parse_sample_rate(self.headers.get("X-Sample-Rate"), DEFAULT_ESP32_SAMPLE_RATE)
                out_rate = _parse_sample_rate(self.headers.get("X-Output-Rate"), DEFAULT_ESP32_SAMPLE_RATE)
                max_bytes = gateway.settings.max_audio_seconds * in_rate * 2 + 4096

                if not gateway._busy.acquire(blocking=False):
                    self._send_json(429, {"error": "voice assistant busy"})
                    return
                t0 = time.monotonic()
                try:
                    te = (self.headers.get("Transfer-Encoding") or "").lower()
                    if "chunked" in te:
                        raw_audio = _read_chunked_body(self.rfile, max_bytes)
                    else:
                        length = int(self.headers.get("Content-Length") or "0")
                        raw_audio = _read_fixed_body(self.rfile, length, max_bytes)
                except PayloadTooLargeError as err:
                    gateway._busy.release()
                    self._send_json(413, {"error": str(err)})
                    return
                except (BadChunkedBodyError, ValueError) as err:
                    gateway._busy.release()
                    self._send_json(400, {"error": str(err)})
                    return

                try:
                    if content_type in ("audio/pcm", "application/octet-stream"):
                        min_bytes = int(in_rate * 2 * MIN_RECORDING_S)
                        if len(raw_audio) < min_bytes:
                            self._send_json(400, {"error": "audio too short"})
                            return
                        audio_for_gemini = pcm_to_wav(raw_audio, sample_rate=in_rate)
                        gemini_mime = "audio/wav"
                    elif content_type in ("audio/wav", "audio/x-wav", "audio/ogg"):
                        if len(raw_audio) < 64:
                            self._send_json(400, {"error": "audio too short"})
                            return
                        audio_for_gemini = raw_audio
                        gemini_mime = "audio/wav" if "wav" in content_type else "audio/ogg"
                    else:
                        self._send_json(415, {"error": f"unsupported content type: {content_type}"})
                        return

                    context, status = gateway.build_live_context()
                    result = gateway.voice.answer_audio(audio_for_gemini, gemini_mime, context)
                    if not result.pcm:
                        self._send_json(
                            502,
                            {"error": result.tts_error or "TTS unavailable", "answer": result.answer_text},
                        )
                        return

                    out_pcm = resample_pcm_16bit_mono(result.pcm, result.sample_rate, out_rate)
                    elapsed_ms = int((time.monotonic() - t0) * 1000)
                    log.info(
                        "VoiceGateway answered ESP32 in %d ms (in=%d B, out=%d B @ %d Hz, status=%s)",
                        elapsed_ms,
                        len(raw_audio),
                        len(out_pcm),
                        out_rate,
                        status,
                    )
                    self.send_response(200)
                    self.send_header("Content-Type", "audio/pcm")
                    self.send_header("Content-Length", str(len(out_pcm)))
                    self.send_header("X-Sample-Rate", str(out_rate))
                    self.send_header("X-Airami-Status", status)
                    self.send_header("Connection", "close")
                    self.end_headers()
                    # Stream out in 2 KB slices so ESP32 can play smoothly while receiving.
                    mv = memoryview(out_pcm)
                    for offset in range(0, len(out_pcm), 2048):
                        self.wfile.write(mv[offset : offset + 2048])
                    self.wfile.flush()
                except VoiceError as err:
                    log.warning("VoiceGateway Gemini error: %s", err)
                    self._send_json(502, {"error": str(err)})
                except BrokenPipeError:
                    log.info("VoiceGateway client disconnected during playback")
                except Exception:
                    log.exception("VoiceGateway unexpected failure")
                    self._send_json(500, {"error": "internal voice gateway error"})
                finally:
                    gateway._busy.release()

        try:
            self._server = _ReusableThreadingHTTPServer(
                (self.settings.gateway_host, self.settings.gateway_port), Handler
            )
            self.address = self._server.server_address[:2]
            self.running = True
            self.error = None
        except OSError as err:
            self.running = False
            self.error = f"bind failed on {self.settings.gateway_host}:{self.settings.gateway_port} ({err})"
            log.warning("VoiceGateway could not start: %s", self.error)
            return

        self._thread = threading.Thread(target=self._serve_forever, name="voice-gateway", daemon=True)
        self._thread.start()
        log.info("VoiceGateway listening on http://%s:%d", self.address[0], self.address[1])

    def _serve_forever(self) -> None:
        assert self._server is not None
        try:
            self._server.serve_forever(poll_interval=0.5)
        finally:
            self.running = False

    def stop(self) -> None:
        if self._server is not None:
            self._server.shutdown()
            self._server.server_close()
            self._server = None
        self.running = False


def main() -> None:
    """Run the LAN Voice Gateway standalone (reading .streamlit/secrets.toml)."""
    import tomllib

    from airami.config import DB_PATH, MODEL_DIR, ROOT, parse_settings
    from airami.model import Predictor
    from airami.store import Store

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")
    secrets_path = ROOT / ".streamlit" / "secrets.toml"
    if not secrets_path.exists():
        raise SystemExit(f"Missing {secrets_path}. Configure [voice] first.")
    with secrets_path.open("rb") as fh:
        cfg = parse_settings(tomllib.load(fh))
    if cfg.voice is None:
        raise SystemExit("Voice is not enabled in .streamlit/secrets.toml (add a [voice] section).")

    runtime = Link(Store(DB_PATH), Predictor(MODEL_DIR), cfg.mqtt)
    fc = Forecaster(MODEL_DIR)
    gw = VoiceGateway(cfg.voice, runtime, fc, VoiceService(cfg.voice))
    gw.start()
    if not gw.running:
        raise SystemExit(gw.error or "VoiceGateway failed to start")
    try:
        while gw.running:
            time.sleep(1)
    except KeyboardInterrupt:
        gw.stop()


if __name__ == "__main__":
    main()
