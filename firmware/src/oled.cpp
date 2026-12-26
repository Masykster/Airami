#include "oled.h"

#include <Arduino.h>
#include <Wire.h>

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
  const uint8_t init_seq[] = {
      0xAE, 0x20, 0x00, 0x40, 0xA1, 0xA8, static_cast<uint8_t>(kHeight - 1),
      0xC8, 0xD3, 0x00, 0xDA, 0x12, 0xD5, 0x80, 0xD9, 0xF1,
      0xDB, 0x30, 0x81, contrast, 0xA4, 0xA6, 0x8D, 0x14, 0xAF,
  };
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

  const uint8_t addr_cmds[] = {0x21, 0, static_cast<uint8_t>(kWidth - 1),
                               0x22, first_page, last_page};
  for (uint8_t cmd : addr_cmds) {
    if (!send_cmd(cmd)) {
      ++failed_frames_;
      return false;
    }
  }

  // Send framebuffer slice in 16-byte chunks so Wire's internal buffer never overflows.
  constexpr size_t kChunk = 16;
  const uint8_t* data = canvas_.data();
  const size_t start = static_cast<size_t>(first_page) * kWidth;
  const size_t end = static_cast<size_t>(last_page + 1U) * kWidth;
  for (size_t offset = start; offset < end; offset += kChunk) {
    Wire.beginTransmission(addr_);
    Wire.write(0x40);
    Wire.write(data + offset, kChunk);
    if (Wire.endTransmission() != 0) {
      ++failed_frames_;
      return false;
    }
  }
  return true;
}

}  // namespace airami
