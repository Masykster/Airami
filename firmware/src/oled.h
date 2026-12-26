#pragma once

#include <cstddef>
#include <cstdint>

#include "oled_canvas.h"

namespace airami {

// Lightweight SH1106 (1.3") / SSD1306 (0.96") 128x64 I2C driver (0x3C) using
// universal Page Addressing Mode, backed by pure C++ OledCanvas.
// Designed so a missing or glitching OLED never blocks boot or triggers fail-safe.
class OledDisplay {
 public:
  bool begin(uint8_t sda_pin, uint8_t scl_pin, uint8_t i2c_addr = 0x3C,
             uint8_t contrast = 0xFF);
  bool reinit(uint8_t contrast = 0xFF);
  bool probe();
  bool send_cmd(uint8_t cmd);

  OledCanvas& canvas() { return canvas_; }
  const OledCanvas& canvas() const { return canvas_; }

  void clear() { canvas_.clear(); }
  // Convenience wrapper kept for hwtest_main.cpp compatibility.
  void draw_text(uint8_t x, uint8_t y, const char* text) { canvas_.draw_text(x, y, text); }

  bool flush();
  // Partial-page flush (pages 0..7) for low-latency updates during I2S voice audio.
  bool flush_pages(uint8_t first_page, uint8_t last_page);

  bool is_ready() const { return ready_; }
  uint32_t failed_frames() const { return failed_frames_; }

 private:
  static constexpr uint8_t kWidth = static_cast<uint8_t>(OledCanvas::kWidth);
  static constexpr uint8_t kHeight = static_cast<uint8_t>(OledCanvas::kHeight);

  uint8_t addr_ = 0x3C;
  bool ready_ = false;
  uint32_t failed_frames_ = 0;
  OledCanvas canvas_{};
};

}  // namespace airami
