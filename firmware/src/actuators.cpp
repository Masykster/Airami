#include "actuators.h"

#include <Arduino.h>

#include "load_config.h"

#include "params.h"
#include "pins.h"

namespace airami {

namespace {

// Separate LEDC timers on ESP32 so buzzer tone (1500 Hz) never disturbs servo PWM (50 Hz).
// On Arduino-ESP32 2.x, channels 0-1 share Timer 0 and channels 2-3 share Timer 1.
constexpr uint8_t kServoChannel = 0;
constexpr uint8_t kServoResolutionBits = 16;
constexpr uint32_t kServoFreqHz = 50;

constexpr uint8_t kBuzzerChannel = 2;
constexpr uint8_t kBuzzerResolutionBits = 10;

uint32_t us_to_servo_duty(uint32_t us) {
  constexpr uint32_t kPeriodUs = 20000;  // 50 Hz
  constexpr uint32_t kMaxDuty = (1UL << kServoResolutionBits) - 1;
  return static_cast<uint32_t>((static_cast<uint64_t>(us) * kMaxDuty) / kPeriodUs);
}

}  // namespace

void Actuators::begin() {
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_Y, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);

  digitalWrite(PIN_LED_R, LOW);
  digitalWrite(PIN_LED_Y, LOW);
  digitalWrite(PIN_LED_G, LOW);
  digitalWrite(PIN_FAN, LOW);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_SERVO, kServoFreqHz, kServoResolutionBits);
  ledcAttach(PIN_BUZZER, buzzer_freq_, kBuzzerResolutionBits);
  ledcWrite(PIN_BUZZER, 0);
#else
  ledcSetup(kServoChannel, kServoFreqHz, kServoResolutionBits);
  ledcAttachPin(PIN_SERVO, kServoChannel);

  ledcSetup(kBuzzerChannel, buzzer_freq_, kBuzzerResolutionBits);
  ledcAttachPin(PIN_BUZZER, kBuzzerChannel);
  ledcWrite(kBuzzerChannel, 0);
#endif

  // Safe boot posture: vent open, green LED on, fan and buzzer off.
  set_servo_angle(180);
  set_leds(false, false, true);
  led_state_ = "GREEN";
  vent_state_ = "OPEN_CLEAN(180)";
  set_fan(false);
  set_buzzer(false);
}

void Actuators::set_leds(bool r, bool y, bool g) {
  digitalWrite(PIN_LED_R, r ? HIGH : LOW);
  digitalWrite(PIN_LED_Y, y ? HIGH : LOW);
  digitalWrite(PIN_LED_G, g ? HIGH : LOW);
}

void Actuators::set_fan(bool active) {
  fan_state_ = active;
  digitalWrite(PIN_FAN, fan_state_ ? HIGH : LOW);
}

void Actuators::set_servo_angle(int angle) {
  if (angle < 0) angle = 0;
  if (angle > 180) angle = 180;
  if (angle == servo_angle_) {
    return;
  }
  servo_angle_ = angle;
  const uint32_t us =
      SERVO_MIN_US +
      static_cast<uint32_t>((static_cast<float>(angle) / 180.0f) * (SERVO_MAX_US - SERVO_MIN_US));
  const uint32_t duty = us_to_servo_duty(us);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_SERVO, duty);
#else
  ledcWrite(kServoChannel, duty);
#endif
}

void Actuators::set_buzzer(bool active, uint32_t freq_hz) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  if (active) {
    if (freq_hz != buzzer_freq_) {
      buzzer_freq_ = freq_hz;
      ledcChangeFrequency(PIN_BUZZER, buzzer_freq_, kBuzzerResolutionBits);
    }
    ledcWrite(PIN_BUZZER, 512);
  } else {
    ledcWrite(PIN_BUZZER, 0);
  }
#else
  if (active) {
    if (freq_hz != buzzer_freq_) {
      buzzer_freq_ = freq_hz;
      ledcSetup(kBuzzerChannel, buzzer_freq_, kBuzzerResolutionBits);
    }
    ledcWrite(kBuzzerChannel, 512);
  } else {
    ledcWrite(kBuzzerChannel, 0);
  }
#endif
}

void Actuators::apply_auto(Status status) {
  int angle = 180;
  if (status == Status::BAHAYA) {
    set_leds(true, false, false);
    led_state_ = "RED";
    angle = 0;  // Tutup rapat ventilasi agar asap tidak masuk
    vent_state_ = "CLOSED_SMOKE(0)";
    set_fan(true);
    set_buzzer(true, 1500);
  } else if (status == Status::BERESIKO) {
    set_leds(false, true, false);
    led_state_ = "YELLOW";
    angle = 90;  // Ventilasi menyempit sebagian
    vent_state_ = "PART_CLOSE(90)";
    set_fan(false);
    set_buzzer(false);
  } else {
    set_leds(false, false, true);
    led_state_ = "GREEN";
    angle = 180;  // Buka penuh
    vent_state_ = "OPEN_CLEAN(180)";
    set_fan(false);
    set_buzzer(false);
  }
  set_servo_angle(angle);
}

}  // namespace airami
