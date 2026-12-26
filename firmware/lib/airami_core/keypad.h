#pragma once

#include <cstdint>

namespace airami {

// Physical 3x2 control button grid on the right side of the Airami v16 lid:
//   Row 0: [B1: Voice PTT]   [B2: Mute Alarm]
//   Row 1: [B3: Auto/Manual] [B4: OLED Page]
//   Row 2: [B5: Vent Cycle]  [B6: Fan Toggle]
enum class Button : uint8_t {
  VOICE_PTT = 0,
  MUTE_ALARM = 1,
  MODE_TOGGLE = 2,
  OLED_PAGE = 3,
  VENT_CYCLE = 4,
  FAN_TOGGLE = 5,
  COUNT = 6,
};

constexpr uint8_t kButtonCount = static_cast<uint8_t>(Button::COUNT);
constexpr uint8_t kKeypadRows = 3;
constexpr uint8_t kKeypadCols = 2;

inline constexpr uint8_t button_mask(Button b) {
  return static_cast<uint8_t>(1U << static_cast<uint8_t>(b));
}

inline const char* button_name(Button b) {
  switch (b) {
    case Button::VOICE_PTT:   return "B1:VOICE";
    case Button::MUTE_ALARM:  return "B2:MUTE";
    case Button::MODE_TOGGLE: return "B3:MODE";
    case Button::OLED_PAGE:   return "B4:PAGE";
    case Button::VENT_CYCLE:  return "B5:VENT";
    case Button::FAN_TOGGLE:  return "B6:FAN";
    default:                  return "UNKNOWN";
  }
}

enum class OledPage : uint8_t {
  FACE = 0,
  MAIN = 1,
  SCORES = 2,
  CONTROLS = 3,
  COUNT = 4,
};

inline OledPage next_oled_page(OledPage current) {
  return static_cast<OledPage>((static_cast<uint8_t>(current) + 1U) %
                               static_cast<uint8_t>(OledPage::COUNT));
}

struct VentStep {
  int angle;
  const char* label;
};

// Cycles manual vent angle: OPEN(180) -> HALF(90) -> CLOSED(0) -> OPEN(180).
inline VentStep next_manual_vent(int current_angle) {
  if (current_angle > 135) {
    return {90, "MANUAL_HALF(90)"};
  }
  if (current_angle > 45) {
    return {0, "MANUAL_CLOSED(0)"};
  }
  return {180, "MANUAL_OPEN(180)"};
}

// Per-button software debouncer & rising-edge press detector (pure C++, host-testable).
class KeypadTracker {
 public:
  explicit KeypadTracker(uint32_t debounce_ms = 40) : debounce_ms_(debounce_ms) {}

  // Feed current raw pressed bitmask (bit i == 1 means button i is physically closed)
  // and timestamp in ms. Returns bitmask of buttons that transitioned Released -> Pressed.
  uint8_t update(uint8_t raw_mask, uint32_t now_ms) {
    uint8_t pressed_edges = 0;
    for (uint8_t i = 0; i < kButtonCount; ++i) {
      const uint8_t bit = static_cast<uint8_t>(1U << i);
      const bool raw_down = (raw_mask & bit) != 0;
      const bool prev_raw = (last_raw_ & bit) != 0;
      if (raw_down != prev_raw) {
        if (raw_down) {
          last_raw_ |= bit;
        } else {
          last_raw_ &= static_cast<uint8_t>(~bit);
        }
        changed_at_[i] = now_ms;
      }

      const bool stable_down = (stable_ & bit) != 0;
      if (raw_down != stable_down && (now_ms - changed_at_[i]) >= debounce_ms_) {
        if (raw_down) {
          stable_ |= bit;
          pressed_edges |= bit;
        } else {
          stable_ &= static_cast<uint8_t>(~bit);
        }
      }
    }
    return pressed_edges;
  }

  bool is_held(Button b) const { return (stable_ & button_mask(b)) != 0; }
  uint8_t held_mask() const { return stable_; }

 private:
  uint32_t debounce_ms_;
  uint8_t last_raw_ = 0;
  uint8_t stable_ = 0;
  uint32_t changed_at_[kButtonCount]{};
};

}  // namespace airami
