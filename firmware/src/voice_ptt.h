#pragma once

#include <cstdint>

#include "oled_cute.h"

namespace airami {

using VoiceVisualCallback = void (*)(VoiceVisualState state, uint8_t audio_level,
                                     const char* title, const char* subtitle,
                                     bool partial_face_only);
using PttHeldCallback = bool (*)();

// Half-duplex Push-to-Talk voice client for ESP32 DevKit C V4 (no PSRAM):
// shares BCLK/WS between INMP441 (I2S_NUM_0 RX) and MAX98357A (I2S_NUM_1 TX),
// streams 16 kHz 16-bit mono PCM over LAN HTTP chunked POST to the Airami Dashboard
// Voice Gateway, and streams the returned PCM reply directly into the speaker.
class VoicePtt {
 public:
  void begin(PttHeldCallback is_ptt_held, VoiceVisualCallback on_visual = nullptr);

  bool is_configured() const { return configured_; }

  // Runs one blocking Push-to-Talk session (record while B1 held -> wait -> play reply).
  // Safe to call when WiFi is connected; returns true on successful playback.
  bool run_session();

 private:
  bool start_mic_i2s();
  void stop_mic_i2s();
  bool start_spk_i2s(uint32_t sample_rate);
  void stop_spk_i2s();
  void emit_visual(VoiceVisualState state, uint8_t audio_level, const char* title,
                   const char* subtitle = nullptr, bool partial_face_only = false);

  PttHeldCallback is_ptt_held_ = nullptr;
  VoiceVisualCallback on_visual_ = nullptr;
  bool configured_ = false;
};

}  // namespace airami
