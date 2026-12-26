#include "voice_ptt.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <driver/i2s.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "load_config.h"
#include "pins.h"

#if VOICE_ENABLED && ((PIN_FAN == PIN_I2S_SPK_BCLK) || (PIN_FAN == PIN_I2S_MIC_SCK))
#error "PIN_FAN collides with shared I2S BCLK/SCK (GPIO27). Move fan to GPIO23 or override I2S clock pins."
#endif

namespace airami {

namespace {

constexpr uint32_t kMicSampleRate = 16000;
constexpr uint32_t kOutSampleRate = 16000;
constexpr size_t kFrameSamples = 256;  // 16 ms @ 16 kHz -> 512 bytes PCM16
constexpr uint32_t kConnectTimeoutMs = 3000;
constexpr uint32_t kResponseTimeoutMs = 25000;
constexpr uint32_t kMinRecordMs = 450;
constexpr uint32_t kVoiceUiIntervalMs = 130;

// Software gain shift for INMP441 24-bit left-justified in 32-bit I2S frame.
// Right-shifting by 14 gives ~+12 dB over nominal 16-bit full scale for comfortable room speech.
inline int16_t convert_inmp441_sample(int32_t raw) {
  int32_t scaled = raw >> 14;
  if (scaled > 32767) scaled = 32767;
  if (scaled < -32768) scaled = -32768;
  return static_cast<int16_t>(scaled);
}

// Compute fast normalized 0..100 loudness envelope from PCM16 samples for OLED animation.
uint8_t compute_audio_level(const int16_t* samples, size_t count, int32_t full_scale = 8000) {
  if (!samples || count == 0 || full_scale <= 0) {
    return 0;
  }
  uint32_t sum_abs = 0;
  for (size_t i = 0; i < count; ++i) {
    const int32_t s = samples[i];
    sum_abs += static_cast<uint32_t>(s < 0 ? -s : s);
  }
  const uint32_t avg = sum_abs / static_cast<uint32_t>(count);
  const uint32_t pct = (avg * 100U) / static_cast<uint32_t>(full_scale);
  return static_cast<uint8_t>(pct > 100U ? 100U : pct);
}

bool send_chunk(WiFiClient& client, const uint8_t* data, size_t len) {
  char hdr[16];
  const int hdr_len = std::snprintf(hdr, sizeof(hdr), "%x\r\n", static_cast<unsigned int>(len));
  if (client.write(reinterpret_cast<const uint8_t*>(hdr), static_cast<size_t>(hdr_len)) !=
      static_cast<size_t>(hdr_len)) {
    return false;
  }
  if (len > 0 && client.write(data, len) != len) {
    return false;
  }
  return client.write(reinterpret_cast<const uint8_t*>("\r\n"), 2) == 2;
}

template <typename TickFn>
bool read_line_with_tick(WiFiClient& client, char* buf, size_t buf_size, uint32_t timeout_ms,
                         TickFn&& on_wait_tick) {
  size_t pos = 0;
  const uint32_t deadline = millis() + timeout_ms;
  uint32_t last_tick = millis();
  while (static_cast<int32_t>(deadline - millis()) > 0) {
    while (client.available() > 0) {
      const int ch = client.read();
      if (ch < 0) break;
      if (ch == '\n') {
        if (pos > 0 && buf[pos - 1] == '\r') {
          --pos;
        }
        buf[pos] = '\0';
        return true;
      }
      if (pos + 1 < buf_size) {
        buf[pos++] = static_cast<char>(ch);
      }
    }
    if (!client.connected() && !client.available()) {
      break;
    }
    const uint32_t now = millis();
    if ((now - last_tick) >= 160U) {
      last_tick = now;
      on_wait_tick();
    }
    delay(5);
  }
  buf[pos] = '\0';
  return false;
}

bool read_line(WiFiClient& client, char* buf, size_t buf_size, uint32_t timeout_ms) {
  return read_line_with_tick(client, buf, buf_size, timeout_ms, []() {});
}

bool starts_with_icase(const char* s, const char* prefix) {
  while (*prefix != '\0') {
    char a = *s++;
    char b = *prefix++;
    if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + ('a' - 'A'));
    if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + ('a' - 'A'));
    if (a != b) return false;
  }
  return true;
}

}  // namespace

void VoicePtt::begin(PttHeldCallback is_ptt_held, VoiceVisualCallback on_visual) {
  is_ptt_held_ = is_ptt_held;
  on_visual_ = on_visual;
  pinMode(PIN_I2S_SPK_DIN, OUTPUT);
  digitalWrite(PIN_I2S_SPK_DIN, LOW);
  configured_ = VOICE_ENABLED && (std::strlen(VOICE_HOST) > 0) && (is_ptt_held_ != nullptr);
  if (configured_) {
    Serial.printf("[VOICE] PTT siap (B1 -> http://%s:%d/api/voice/ask)\n",
                  VOICE_HOST, VOICE_PORT);
  } else {
    Serial.println("[VOICE] nonaktif (set VOICE_ENABLED true & VOICE_HOST di airami_config.h)");
  }
}

void VoicePtt::emit_visual(VoiceVisualState state, uint8_t audio_level, const char* title,
                           const char* subtitle, bool partial_face_only) {
  if (on_visual_ != nullptr) {
    on_visual_(state, audio_level, title, subtitle, partial_face_only);
  }
}

bool VoicePtt::start_mic_i2s() {
  // Keep MAX98357A data input silent while sharing BCLK/WS clocks with INMP441.
  pinMode(PIN_I2S_SPK_DIN, OUTPUT);
  digitalWrite(PIN_I2S_SPK_DIN, LOW);

  i2s_config_t cfg{};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = kMicSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = kFrameSamples;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = false;
  cfg.fixed_mclk = 0;

  i2s_pin_config_t pins{};
  pins.bck_io_num = PIN_I2S_MIC_SCK;
  pins.ws_io_num = PIN_I2S_MIC_WS;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_I2S_MIC_SD;

  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) {
    Serial.println("[VOICE] gagal install I2S mic");
    return false;
  }
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
    Serial.println("[VOICE] gagal set pin I2S mic");
    i2s_driver_uninstall(I2S_NUM_0);
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_0);
  return true;
}

void VoicePtt::stop_mic_i2s() {
  i2s_driver_uninstall(I2S_NUM_0);
}

bool VoicePtt::start_spk_i2s(uint32_t sample_rate) {
  i2s_config_t cfg{};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = sample_rate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = kFrameSamples;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;
  cfg.fixed_mclk = 0;

  i2s_pin_config_t pins{};
  pins.bck_io_num = PIN_I2S_SPK_BCLK;
  pins.ws_io_num = PIN_I2S_SPK_LRC;
  pins.data_out_num = PIN_I2S_SPK_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  if (i2s_driver_install(I2S_NUM_1, &cfg, 0, nullptr) != ESP_OK) {
    Serial.println("[VOICE] gagal install I2S speaker");
    return false;
  }
  if (i2s_set_pin(I2S_NUM_1, &pins) != ESP_OK) {
    Serial.println("[VOICE] gagal set pin I2S speaker");
    i2s_driver_uninstall(I2S_NUM_1);
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_1);
  return true;
}

void VoicePtt::stop_spk_i2s() {
  i2s_zero_dma_buffer(I2S_NUM_1);
  delay(40);
  i2s_driver_uninstall(I2S_NUM_1);
  pinMode(PIN_I2S_SPK_DIN, OUTPUT);
  digitalWrite(PIN_I2S_SPK_DIN, LOW);
}

bool VoicePtt::run_session() {
  if (!configured_) {
    return false;
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[VOICE] WiFi belum terhubung");
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice offline", "WiFi terputus");
    delay(1200);
    return false;
  }

  Serial.printf("[VOICE] Mulai sesi PTT (free heap %u B)\n", ESP.getFreeHeap());
  emit_visual(VoiceVisualState::CONNECTING, 0, "Menghubungkan...", "Voice Gateway");

  WiFiClient client;
  client.setTimeout(kConnectTimeoutMs);
  if (!client.connect(VOICE_HOST, VOICE_PORT)) {
    Serial.printf("[VOICE] gagal konek ke %s:%d\n", VOICE_HOST, VOICE_PORT);
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", "Gateway offline");
    delay(1200);
    return false;
  }

  // Send HTTP/1.1 chunked upload headers before streaming audio frames.
  client.printf("POST /api/voice/ask HTTP/1.1\r\n"
                "Host: %s:%d\r\n"
                "Content-Type: audio/pcm\r\n"
                "X-Sample-Rate: %lu\r\n"
                "X-Output-Rate: %lu\r\n"
                "Transfer-Encoding: chunked\r\n"
                "Connection: close\r\n",
                VOICE_HOST, VOICE_PORT,
                static_cast<unsigned long>(kMicSampleRate),
                static_cast<unsigned long>(kOutSampleRate));
  if (std::strlen(VOICE_TOKEN) > 0) {
    client.printf("X-Airami-Token: %s\r\n", VOICE_TOKEN);
  }
  client.print("\r\n");

  if (!start_mic_i2s()) {
    client.stop();
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", "Mic I2S error");
    delay(1200);
    return false;
  }

  int32_t raw_buf[kFrameSamples];
  int16_t pcm_buf[kFrameSamples];
  size_t bytes_read = 0;

  // Discard initial 2 frames to skip INMP441 startup DC transient.
  for (int i = 0; i < 2; ++i) {
    i2s_read(I2S_NUM_0, raw_buf, sizeof(raw_buf), &bytes_read, pdMS_TO_TICKS(100));
  }

  const uint32_t rec_start_ms = millis();
  uint32_t last_ui_s = 999;
  uint32_t last_anim_ms = 0;
  size_t total_sent = 0;
  bool upload_ok = true;
  char time_line[24] = "";

  while (is_ptt_held_ != nullptr && is_ptt_held_()) {
    const uint32_t now = millis();
    const uint32_t elapsed_ms = now - rec_start_ms;
    if (elapsed_ms >= VOICE_MAX_RECORD_MS) {
      break;
    }
    if (i2s_read(I2S_NUM_0, raw_buf, sizeof(raw_buf), &bytes_read, pdMS_TO_TICKS(100)) != ESP_OK) {
      continue;
    }
    const size_t n_samples = bytes_read / sizeof(int32_t);
    if (n_samples == 0) {
      continue;
    }
    for (size_t i = 0; i < n_samples; ++i) {
      pcm_buf[i] = convert_inmp441_sample(raw_buf[i]);
    }
    const size_t pcm_bytes = n_samples * sizeof(int16_t);
    if (!send_chunk(client, reinterpret_cast<const uint8_t*>(pcm_buf), pcm_bytes)) {
      upload_ok = false;
      break;
    }
    total_sent += pcm_bytes;

    // Live audio-reactive soundwaves on OLED (partial-page flush keeps I2S glitch-free).
    const uint32_t sec = elapsed_ms / 1000U;
    const bool sec_changed = (sec != last_ui_s);
    if (sec_changed || (now - last_anim_ms) >= kVoiceUiIntervalMs) {
      last_anim_ms = now;
      if (sec_changed) {
        last_ui_s = sec;
        std::snprintf(time_line, sizeof(time_line), "Rekam %lus/%lus",
                      static_cast<unsigned long>(sec + 1),
                      static_cast<unsigned long>(VOICE_MAX_RECORD_MS / 1000U));
      }
      const uint8_t level = compute_audio_level(pcm_buf, n_samples, 5500);
      emit_visual(VoiceVisualState::LISTENING, level, "Mendengarkan...", time_line, !sec_changed);
    }
  }

  stop_mic_i2s();
  const uint32_t rec_ms = millis() - rec_start_ms;

  if (!upload_ok || rec_ms < kMinRecordMs) {
    client.stop();
    if (rec_ms < kMinRecordMs) {
      Serial.println("[VOICE] rekaman terlalu singkat (<0.45 s)");
      emit_visual(VoiceVisualState::NOTICE, 0, "Tahan tombol", "lebih lama");
    } else {
      Serial.println("[VOICE] kirim audio terputus");
      emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", "Upload putus");
    }
    delay(900);
    return false;
  }

  // Finalize chunked request body.
  if (client.write(reinterpret_cast<const uint8_t*>("0\r\n\r\n"), 5) != 5) {
    client.stop();
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", "Koneksi putus");
    delay(900);
    return false;
  }
  client.flush();
  Serial.printf("[VOICE] Kirim %u B (%lu ms), tunggu Gemini...\n",
                static_cast<unsigned int>(total_sent), static_cast<unsigned long>(rec_ms));
  emit_visual(VoiceVisualState::THINKING, 0, "Memproses AI...", "Tunggu sebentar");

  char line[128];
  const bool got_status = read_line_with_tick(client, line, sizeof(line), kResponseTimeoutMs, [&]() {
    emit_visual(VoiceVisualState::THINKING, 0, "Memproses AI...", "Tunggu sebentar", true);
  });
  if (!got_status) {
    client.stop();
    Serial.println("[VOICE] timeout tunggu respon gateway");
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice timeout", "Coba lagi");
    delay(1200);
    return false;
  }

  int http_status = 0;
  std::sscanf(line, "HTTP/%*s %d", &http_status);

  int32_t content_length = -1;
  uint32_t reply_rate = kOutSampleRate;
  char ai_status[24] = "Airami AI";

  while (read_line(client, line, sizeof(line), 5000)) {
    if (line[0] == '\0') {
      break;
    }
    if (starts_with_icase(line, "content-length:")) {
      content_length = std::atoi(line + 15);
    } else if (starts_with_icase(line, "x-sample-rate:")) {
      const int parsed = std::atoi(line + 14);
      if (parsed >= 8000 && parsed <= 48000) {
        reply_rate = static_cast<uint32_t>(parsed);
      }
    } else if (starts_with_icase(line, "x-airami-status:")) {
      const char* val = line + 16;
      while (*val == ' ') ++val;
      if (*val != '\0') {
        std::snprintf(ai_status, sizeof(ai_status), "Status: %.12s", val);
      }
    }
  }

  if (http_status != 200) {
    client.stop();
    Serial.printf("[VOICE] HTTP error %d\n", http_status);
    std::snprintf(time_line, sizeof(time_line), "HTTP %d", http_status);
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", time_line);
    delay(1200);
    return false;
  }

  if (!start_spk_i2s(reply_rate)) {
    client.stop();
    emit_visual(VoiceVisualState::NOTICE, 0, "Voice gagal", "Speaker error");
    delay(1200);
    return false;
  }

  emit_visual(VoiceVisualState::SPEAKING, 35, "Menjawab...", ai_status, false);
  Serial.printf("[VOICE] Putar audio %ld B @ %lu Hz (free heap %u B)\n",
                static_cast<long>(content_length),
                static_cast<unsigned long>(reply_rate),
                ESP.getFreeHeap());

  uint8_t rx_buf[512];
  size_t total_played = 0;
  uint32_t last_rx_ms = millis();
  uint32_t last_talk_anim_ms = millis();
  uint8_t carry_byte = 0;
  bool has_carry = false;

  while (true) {
    if (content_length >= 0 && static_cast<int32_t>(total_played) >= content_length) {
      break;
    }
    const int avail = client.available();
    if (avail > 0) {
      size_t offset = 0;
      if (has_carry) {
        rx_buf[0] = carry_byte;
        offset = 1;
        has_carry = false;
      }
      size_t to_read = sizeof(rx_buf) - offset;
      if (content_length >= 0) {
        const size_t remaining = static_cast<size_t>(content_length) - total_played;
        if (to_read > remaining) to_read = remaining;
      }
      const int n = client.read(rx_buf + offset, to_read);
      if (n > 0) {
        last_rx_ms = millis();
        total_played += static_cast<size_t>(n);
        size_t total_chunk = offset + static_cast<size_t>(n);
        if ((total_chunk & 1U) != 0U) {
          carry_byte = rx_buf[total_chunk - 1];
          has_carry = true;
          --total_chunk;
        }
        if (total_chunk >= 2) {
          // Gentle 80% volume scaling to prevent 3W speaker clipping on MAX98357A.
          int16_t* samples = reinterpret_cast<int16_t*>(rx_buf);
          const size_t count = total_chunk / 2;
          for (size_t i = 0; i < count; ++i) {
            samples[i] = static_cast<int16_t>((static_cast<int32_t>(samples[i]) * 4) / 5);
          }
          size_t written = 0;
          i2s_write(I2S_NUM_1, rx_buf, total_chunk, &written, pdMS_TO_TICKS(500));

          const uint32_t now = millis();
          if ((now - last_talk_anim_ms) >= kVoiceUiIntervalMs) {
            last_talk_anim_ms = now;
            const uint8_t level = compute_audio_level(samples, count, 6500);
            emit_visual(VoiceVisualState::SPEAKING, level, "Menjawab...", ai_status, true);
          }
        }
      }
    } else {
      if (!client.connected()) {
        break;
      }
      if ((millis() - last_rx_ms) > 5000) {
        Serial.println("[VOICE] stream audio timeout");
        break;
      }
      delay(5);
    }
  }

  stop_spk_i2s();
  client.stop();
  Serial.printf("[VOICE] Selesai (%u B diputar, min heap %u B)\n",
                static_cast<unsigned int>(total_played), ESP.getMinFreeHeap());
  return total_played > 0;
}

}  // namespace airami
