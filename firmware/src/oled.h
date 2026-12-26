#pragma once

#include <cstddef>
#include <cstdint>

namespace airami {

// Lightweight SSD1306 128x64 I2C driver (0x3C) with built-in 5x7 Flash font.
// Designed so a missing or glitching OLED never blocks boot or triggers fail-safe.
class OledDisplay {
 public:
  bool begin(uint8_t sda_pin, uint8_t scl_pin, uint8_t i2c_addr = 0x3C,
             uint8_t contrast = 0xFF);
  bool reinit(uint8_t contrast = 0xFF);
  bool probe();
  bool send_cmd(uint8_t cmd);

  void clear();
  // Draw ASCII string at pixel row y (0, 8, 16, ..., 56). 21 chars fit at 6px pitch.
  void draw_text(uint8_t x, uint8_t y, const char* text);
  bool flush();

  bool is_ready() const { return ready_; }
  uint32_t failed_frames() const { return failed_frames_; }

 private:
  static constexpr uint8_t kWidth = 128;
  static constexpr uint8_t kHeight = 64;
  static constexpr size_t kBufferSize = (kWidth * kHeight) / 8;  // 1024 bytes

  uint8_t addr_ = 0x3C;
  bool ready_ = false;
  uint32_t failed_frames_ = 0;
  uint8_t buffer_[kBufferSize]{};
};

}  // namespace airami
