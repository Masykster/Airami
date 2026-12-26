#include "oled.h"

#include <Arduino.h>
#include <Wire.h>

#include "load_config.h"
#include "pins.h"

namespace airami {

bool OledDisplay::send_cmd(uint8_t cmd) {
  Wire.beginTransmission(addr_);
  Wire.write(0x80);
  Wire.write(cmd);
  return Wire.endTransmission() == 0;
}

bool OledDisplay::probe() {
  Wire.beginTransmission(addr_);
  return Wire.endTransmission() == 0;
}

bool OledDisplay::begin(uint8_t sda_pin, uint8_t scl_pin, uint8_t i2c_addr, uint8_t contrast) {
  addr_ = i2c_addr;
  Wire.begin(sda_pin, scl_pin);
  Wire.setClock(400000);
  Wire.setTimeOut(20);  // Short timeout so a stuck bus never stalls boot.
  return reinit(contrast);
}

bool OledDisplay::reinit(uint8_t contrast) {
#if OLED_SH1106
  // SH1106 1.3" 128x64 init (internal DC-DC on, 132-col RAM, page addressing only).
  const uint8_t init_seq[] = {
      0xAE,                                 // Display OFF
      0xD5, 0x80,                           // Clock divide / oscillator
      0xA8, static_cast<uint8_t>(kHeight - 1),  // Multiplex ratio (64)
      0xD3, 0x00,                           // Display offset = 0
      0x40,                                 // Start line = 0
      0xAD, 0x8B,                           // Built-in DC-DC ON
      0x32,                                 // Charge pump voltage 8.0V
      0xA1,                                 // Segment remap (left-to-right)
      0xC8,                                 // COM scan direction (top-to-bottom)
      0xDA, 0x12,                           // COM pins hardware config
      0x81, contrast,                       // Contrast
      0xD9, 0x22,                           // Pre-charge / discharge period
      0xDB, 0x35,                           // VCOMH deselect level
      0xA4,                                 // Follow RAM contents
      0xA6,                                 // Normal (non-inverted) display
      0xAF,                                 // Display ON
  };
#else
  // SSD1306 0.96" 128x64 init (page addressing mode).
  const uint8_t init_seq[] = {
      0xAE, 0x20, 0x02, 0x40, 0xA1, 0xA8, static_cast<uint8_t>(kHeight - 1),
      0xC8, 0xD3, 0x00, 0xDA, 0x12, 0xD5, 0x80, 0xD9, 0xF1,
      0xDB, 0x30, 0x81, contrast, 0xA4, 0xA6, 0x8D, 0x14, 0xAF,
  };
#endif

  for (uint8_t cmd : init_seq) {
    if (!send_cmd(cmd)) {
      ready_ = false;
      return false;
    }
  }
  ready_ = true;
  clear();
  return flush();
}

bool OledDisplay::flush() {
  return flush_pages(0, OledCanvas::kPages - 1);
}

bool OledDisplay::flush_pages(uint8_t first_page, uint8_t last_page) {
  if (!ready_) {
    return false;
  }
  if (first_page >= OledCanvas::kPages) {
    return true;
  }
  if (last_page >= OledCanvas::kPages) {
    last_page = OledCanvas::kPages - 1;
  }
  if (first_page > last_page) {
    return true;
  }

  constexpr uint8_t kCol = static_cast<uint8_t>(OLED_COL_OFFSET);
  constexpr uint8_t kColLo = static_cast<uint8_t>(0x00 | (kCol & 0x0F));
  constexpr uint8_t kColHi = static_cast<uint8_t>(0x10 | ((kCol >> 4) & 0x0F));
  constexpr size_t kChunk = 16;
  const uint8_t* data = canvas_.data();

  // Universal Page Addressing Mode (native on SH1106 and supported by SSD1306).
  for (uint8_t page = first_page; page <= last_page; ++page) {
    if (!send_cmd(static_cast<uint8_t>(0xB0 | page)) ||
        !send_cmd(kColLo) ||
        !send_cmd(kColHi)) {
      ++failed_frames_;
      return false;
    }
    const size_t page_base = static_cast<size_t>(page) * kWidth;
    for (size_t col = 0; col < kWidth; col += kChunk) {
      Wire.beginTransmission(addr_);
      Wire.write(0x40);
      Wire.write(data + page_base + col, kChunk);
      if (Wire.endTransmission() != 0) {
        ++failed_frames_;
        return false;
      }
    }
  }
  return true;
}

}  // namespace airami
