#include "keypad_hw.h"

#include <Arduino.h>

#include "load_config.h"
#include "pins.h"

namespace airami {

namespace {

constexpr uint8_t kRowPins[kKeypadRows] = {PIN_BTN_ROW0, PIN_BTN_ROW1, PIN_BTN_ROW2};
constexpr uint8_t kColPins[kKeypadCols] = {PIN_BTN_COL0, PIN_BTN_COL1};

}  // namespace

void KeypadHardware::begin() {
  for (uint8_t r = 0; r < kKeypadRows; ++r) {
    // Keep inactive rows high-Z (INPUT) so simultaneous multi-key presses never short pins.
    pinMode(kRowPins[r], INPUT);
  }
  for (uint8_t c = 0; c < kKeypadCols; ++c) {
    pinMode(kColPins[c], INPUT_PULLUP);
  }
}

uint8_t KeypadHardware::scan_raw() const {
  uint8_t mask = 0;
  for (uint8_t r = 0; r < kKeypadRows; ++r) {
    pinMode(kRowPins[r], OUTPUT);
    digitalWrite(kRowPins[r], LOW);
    delayMicroseconds(30);
    for (uint8_t c = 0; c < kKeypadCols; ++c) {
      if (digitalRead(kColPins[c]) == LOW) {
        const uint8_t idx = static_cast<uint8_t>(r * kKeypadCols + c);
        mask |= static_cast<uint8_t>(1U << idx);
      }
    }
    pinMode(kRowPins[r], INPUT);
  }
  return mask;
}

uint8_t KeypadHardware::poll(uint32_t now_ms) {
  return tracker_.update(scan_raw(), now_ms);
}

bool KeypadHardware::is_ptt_physically_held() const {
  pinMode(PIN_BTN_ROW0, OUTPUT);
  digitalWrite(PIN_BTN_ROW0, LOW);
  delayMicroseconds(30);
  const bool pressed = (digitalRead(PIN_BTN_COL0) == LOW);
  pinMode(PIN_BTN_ROW0, INPUT);
  return pressed;
}

}  // namespace airami
