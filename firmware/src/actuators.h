#pragma once

#include <cstdint>

#include "wrs.h"

namespace airami {

class Actuators {
 public:
  void begin();
  void apply_auto(Status status);

  void set_leds(bool r, bool y, bool g);
  void set_fan(bool active);
  void set_servo_angle(int angle);
  void set_buzzer(bool active, uint32_t freq_hz = 1500);

  void set_led_state_label(const char* label) { led_state_ = label; }
  void set_vent_state_label(const char* label) { vent_state_ = label; }

  const char* led_state() const { return led_state_; }
  const char* vent_state() const { return vent_state_; }
  int servo_angle() const { return servo_angle_; }
  bool fan_state() const { return fan_state_; }

 private:
  const char* led_state_ = "GREEN";
  const char* vent_state_ = "OPEN_CLEAN(180)";
  int servo_angle_ = -1;
  bool fan_state_ = false;
  uint32_t buzzer_freq_ = 1200;
};

}  // namespace airami
