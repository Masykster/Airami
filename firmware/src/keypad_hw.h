#pragma once

#include <cstdint>

#include "keypad.h"

namespace airami {

// Hardware 3x2 keypad matrix driver using safe high-Z inactive rows + internal INPUT_PULLUP
// columns (requires zero external resistors and zero diodes for single-key presses).
class KeypadHardware {
 public:
  void begin();

  // Scans the 3x2 matrix once and returns a 6-bit raw pressed mask (bit i == 1 when pressed).
  uint8_t scan_raw() const;

  // Polls the matrix and returns debounced rising-edge press bitmask for this tick.
  uint8_t poll(uint32_t now_ms);

  bool is_held(Button b) const { return tracker_.is_held(b); }
  uint8_t held_mask() const { return tracker_.held_mask(); }

  // Direct fast check for Row 0 / Col 0 (B1: Voice PTT) used inside streaming record loop.
  bool is_ptt_physically_held() const;

 private:
  KeypadTracker tracker_{40};
};

}  // namespace airami
