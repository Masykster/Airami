"""Shared voice Q&A core using Google Gemini native audio understanding + Gemini TTS.

Read-only by design: answers questions about Airami's current condition, sensor readings,
5-minute forecast, history, and safety recommendations using grounded telemetry context.
Serves both the LAN Voice Gateway (ESP32 PTT) and the Telegram Bot.
"""

from array import array
import base64
from dataclasses import dataclass
import io
import logging
import re
import shutil
import subprocess
import wave

import requests

from airami.assistant import SYSTEM_PROMPT
from airami.config import VoiceSettings

log = logging.getLogger(__name__)

VOICE_STYLE_ADDENDUM = """

Voice output rules:
- The user spoke their question and your answer will be read aloud on a small speaker or voice note.
- Reply in natural, clear spoken prose (2 to 4 short sentences). Do not use markdown, bullet points,
  asterisks, emojis, headings, or code blocks.
- Speak numbers and units clearly (for example, "31.2 degrees Celsius" or "31,2 derajat Celcius").
- If the audio is silent, unintelligible, or cut off, say briefly in Indonesian or English that you
  could not hear the question clearly and ask them to try again.
- You are read-only: if the user asks you to open/close the vent, toggle LEDs, or change mode,
  state briefly that voice commands are read-only and they can use the dashboard or Telegram commands."""

VOICE_SYSTEM_PROMPT = f"{SYSTEM_PROMPT}{VOICE_STYLE_ADDENDUM}"

_RATE_RE = re.compile(r"rate=(\d+)")


class VoiceError(Exception):
    """Error raised during Gemini voice understanding or speech synthesis (never contains secrets)."""


@dataclass(frozen=True)
class VoiceResult:
    answer_text: str
    pcm: bytes
    sample_rate: int = 24000
    tts_error: str | None = None


def strip_markdown_for_speech(text: str) -> str:
    """Remove accidental markdown symbols so TTS reads clean natural prose."""
    cleaned = re.sub(r"```.*?```", " ", text, flags=re.DOTALL)
    cleaned = re.sub(r"`([^`]+)`", r"\1", cleaned)
    cleaned = re.sub(r"\*\*([^*]+)\*\*", r"\1", cleaned)
    cleaned = re.sub(r"\*([^*]+)\*", r"\1", cleaned)
    cleaned = re.sub(r"^\s*[-*#•]+\s*", "", cleaned, flags=re.MULTILINE)
    cleaned = re.sub(r"\s+", " ", cleaned).strip()
    return cleaned


def pcm_to_wav(pcm: bytes, sample_rate: int = 16000, channels: int = 1, sample_width: int = 2) -> bytes:
    """Wrap raw signed little-endian PCM bytes in a standard RIFF WAV container."""
    even_len = len(pcm) - (len(pcm) % (channels * sample_width))
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wf:
        wf.setnchannels(channels)
        wf.setsampwidth(sample_width)
        wf.setframerate(sample_rate)
        wf.writeframes(pcm[:even_len])
    return buf.getvalue()


def resample_pcm_16bit_mono(pcm: bytes, src_rate: int, dst_rate: int) -> bytes:
    """Resample 16-bit signed little-endian mono PCM using linear interpolation."""
    if not pcm or src_rate <= 0 or dst_rate <= 0:
        return b""
    even_len = len(pcm) - (len(pcm) % 2)
    if even_len == 0:
        return b""
    if src_rate == dst_rate:
        return pcm[:even_len]

    src = array("h")
    src.frombytes(pcm[:even_len])
    n_src = len(src)
    if n_src == 1:
        return src.tobytes()

    n_dst = max(1, int(round(n_src * dst_rate / src_rate)))
    ratio = src_rate / dst_rate
    dst = array("h", [0] * n_dst)
    last_idx = n_src - 1
    for i in range(n_dst):
        pos = i * ratio
        idx = int(pos)
        if idx >= last_idx:
            val = src[last_idx]
        else:
            frac = pos - idx
            val = int(round(src[idx] * (1.0 - frac) + src[idx + 1] * frac))
        if val > 32767:
            val = 32767
        elif val < -32768:
            val = -32768
        dst[i] = val
    return dst.tobytes()


def pcm_to_ogg_opus(pcm: bytes, sample_rate: int = 24000) -> tuple[bytes, str]:
    """Encode 16-bit mono PCM into OGG/Opus for Telegram sendVoice via ffmpeg.

    Falls back to WAV (audio/wav) if ffmpeg is unavailable or fails.
    """
    if not pcm:
        return b"", "audio/ogg"
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        try:
            proc = subprocess.run(
                [
                    ffmpeg,
                    "-hide_banner",
                    "-loglevel",
                    "error",
                    "-f",
                    "s16le",
                    "-ar",
                    str(sample_rate),
                    "-ac",
                    "1",
                    "-i",
                    "pipe:0",
                    "-c:a",
                    "libopus",
                    "-b:a",
                    "32k",
                    "-application",
                    "voip",
                    "-f",
                    "ogg",
                    "pipe:1",
                ],
                input=pcm,
                capture_output=True,
                timeout=15,
                check=True,
            )
            if proc.stdout:
                return proc.stdout, "audio/ogg"
        except (OSError, subprocess.SubprocessError) as err:
            log.warning("ffmpeg OGG/Opus encode failed (%s); falling back to WAV", err.__class__.__name__)
    return pcm_to_wav(pcm, sample_rate=sample_rate), "audio/wav"


def _extract_pcm_and_rate(raw_bytes: bytes, mime_type: str) -> tuple[bytes, int]:
    """Extract raw 16-bit PCM bytes and sample rate from Gemini TTS inlineData."""
    if raw_bytes.startswith(b"RIFF") and b"WAVE" in raw_bytes[:16]:
        with wave.open(io.BytesIO(raw_bytes), "rb") as wf:
            return wf.readframes(wf.getnframes()), wf.getframerate()
    match = _RATE_RE.search(mime_type or "")
    rate = int(match.group(1)) if match else 24000
    return raw_bytes, rate


class VoiceService:
    def __init__(self, settings: VoiceSettings, session: requests.Session | None = None):
        self.settings = settings
        self.session = session or requests.Session()

    def _post_gemini(self, model: str, payload: dict, timeout: float = 45) -> dict:
        url = f"{self.settings.api_base}/models/{model}:generateContent"
        headers = {
            "Content-Type": "application/json",
            "x-goog-api-key": self.settings.api_key,
        }
        try:
            response = self.session.post(url, json=payload, headers=headers, timeout=timeout)
        except requests.RequestException as err:
            raise VoiceError(f"Gemini request failed ({err.__class__.__name__})") from None
        if response.status_code == 401 or response.status_code == 403:
            raise VoiceError(f"Gemini authentication failed (HTTP {response.status_code})")
        if response.status_code == 429:
            raise VoiceError("Gemini quota or rate limit reached (HTTP 429)")
        if response.status_code >= 400:
            detail = ""
            try:
                err_obj = response.json().get("error") or {}
                detail = err_obj.get("message", "")
            except ValueError:
                pass
            suffix = f": {detail[:160]}" if detail else ""
            raise VoiceError(f"Gemini API error (HTTP {response.status_code}){suffix}")
        try:
            return response.json()
        except ValueError:
            raise VoiceError("Gemini returned invalid JSON") from None

    def ask_from_audio(self, audio_bytes: bytes, mime_type: str, context: str) -> str:
        """Send user audio + grounded Airami context to Gemini and return plain spoken answer text."""
        if not audio_bytes:
            raise VoiceError("Audio payload is empty")
        encoded = base64.b64encode(audio_bytes).decode("ascii")
        payload = {
            "systemInstruction": {
                "parts": [{"text": f"{VOICE_SYSTEM_PROMPT}\n\nCONTEXT\n{context}"}],
            },
            "contents": [
                {
                    "role": "user",
                    "parts": [
                        {"inlineData": {"mimeType": mime_type, "data": encoded}},
                        {
                            "text": (
                                "Listen to the user's voice question and answer concisely from CONTEXT "
                                "in the user's spoken language. Plain spoken sentences only."
                            )
                        },
                    ],
                }
            ],
            "generationConfig": {"temperature": 0.2, "maxOutputTokens": 180},
        }
        body = self._post_gemini(self.settings.model, payload, timeout=45)
        try:
            parts = body["candidates"][0]["content"]["parts"]
            text = " ".join(part.get("text", "") for part in parts if isinstance(part, dict)).strip()
        except (KeyError, IndexError, TypeError):
            raise VoiceError("Gemini returned no answer text") from None
        cleaned = strip_markdown_for_speech(text)
        if not cleaned:
            raise VoiceError("Gemini returned an empty answer")
        return cleaned

    def synthesize_speech(self, text: str) -> tuple[bytes, int]:
        """Synthesize spoken audio using Gemini TTS and return (raw_16bit_mono_pcm, sample_rate)."""
        if not text.strip():
            raise VoiceError("Nothing to synthesize")
        payload = {
            "contents": [
                {
                    "role": "user",
                    "parts": [{"text": text}],
                }
            ],
            "generationConfig": {
                "responseModalities": ["AUDIO"],
                "speechConfig": {
                    "voiceConfig": {
                        "prebuiltVoiceConfig": {"voiceName": self.settings.voice_name},
                    }
                },
            },
        }
        body = self._post_gemini(self.settings.tts_model, payload, timeout=45)
        try:
            parts = body["candidates"][0]["content"]["parts"]
            inline = next(
                part["inlineData"]
                for part in parts
                if isinstance(part, dict) and isinstance(part.get("inlineData"), dict) and part["inlineData"].get("data")
            )
            raw_audio = base64.b64decode(inline["data"])
            mime = inline.get("mimeType", "audio/L16;rate=24000")
        except (KeyError, IndexError, TypeError, StopIteration, ValueError):
            raise VoiceError("Gemini TTS returned no audio data") from None
        return _extract_pcm_and_rate(raw_audio, mime)

    def answer_audio(self, audio_bytes: bytes, mime_type: str, context: str) -> VoiceResult:
        """Full voice-to-voice pipeline: audio understanding -> grounded answer -> TTS PCM."""
        answer_text = self.ask_from_audio(audio_bytes, mime_type, context)
        try:
            pcm, sample_rate = self.synthesize_speech(answer_text)
            return VoiceResult(answer_text=answer_text, pcm=pcm, sample_rate=sample_rate)
        except VoiceError as err:
            log.warning("Gemini TTS failed (%s); returning text-only fallback", err)
            return VoiceResult(answer_text=answer_text, pcm=b"", sample_rate=24000, tts_error=str(err))
