// Airami v3 interactive C++ hardware test suite ([env:hwtest]) over Serial at 115200 baud.
// Flash with: tools/hwtest   (or: pio run -d firmware -e hwtest -t upload -t monitor)

#include <Arduino.h>
#include <DHT.h>
#include <Wire.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "load_config.h"

#include "oled.h"
#include "params.h"
#include "pins.h"

namespace {

#if AIRAMI_DHT_TYPE == 22
constexpr uint8_t kDhtSensorType = DHT22;
#else
constexpr uint8_t kDhtSensorType = DHT11;
#endif

constexpr uint8_t kOledTestContrast = 0x60;  // Avoids 3V3 brownout under heavy pixel load.
constexpr uint8_t kServoChannel = 0;
constexpr uint8_t kServoResBits = 16;
constexpr uint8_t kBuzzerChannel = 2;
constexpr uint8_t kBuzzerResBits = 10;

DHT g_dht(PIN_DHT, kDhtSensorType);
airami::OledDisplay g_oled;

uint32_t us_to_duty(uint32_t us) {
  return static_cast<uint32_t>((static_cast<uint64_t>(us) * 65535ULL) / 20000ULL);
}

uint16_t angle_to_us(int angle) {
  return static_cast<uint16_t>(
      airami::SERVO_MIN_US +
      static_cast<int>((static_cast<float>(angle) / 180.0f) *
                       (airami::SERVO_MAX_US - airami::SERVO_MIN_US)));
}

void write_servo_us(uint16_t us) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_SERVO, us_to_duty(us));
#else
  ledcWrite(kServoChannel, us_to_duty(us));
#endif
}

void write_buzzer(bool on, uint32_t freq = 1500) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  if (on) {
    ledcChangeFrequency(PIN_BUZZER, freq, kBuzzerResBits);
    ledcWrite(PIN_BUZZER, 512);
  } else {
    ledcWrite(PIN_BUZZER, 0);
  }
#else
  if (on) {
    ledcSetup(kBuzzerChannel, freq, kBuzzerResBits);
    ledcWrite(kBuzzerChannel, 512);
  } else {
    ledcWrite(kBuzzerChannel, 0);
  }
#endif
}

void safe_actuators() {
  digitalWrite(PIN_LED_R, LOW);
  digitalWrite(PIN_LED_Y, LOW);
  digitalWrite(PIN_LED_G, LOW);
  digitalWrite(PIN_FAN, LOW);
  write_buzzer(false);
}

void show4(const char* l0, const char* l1 = "", const char* l2 = "", const char* l3 = "") {
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (!g_oled.is_ready()) {
      g_oled.reinit(kOledTestContrast);
    }
    if (!g_oled.is_ready()) {
      continue;
    }
    g_oled.clear();
    g_oled.draw_text(0, 0, l0);
    g_oled.draw_text(0, 16, l1);
    g_oled.draw_text(0, 32, l2);
    g_oled.draw_text(0, 48, l3);
    if (g_oled.flush()) {
      return;
    }
    g_oled.reinit(kOledTestContrast);
  }
}

int adc_avg(uint8_t pin, int n = 16) {
  int total = 0;
  for (int i = 0; i < n; ++i) {
    total += analogRead(pin);
  }
  return total / n;
}

struct SampleStats {
  int min_v = 4095;
  int max_v = 0;
  int64_t sum = 0;
  int count = 0;

  void add(int v) {
    if (v < min_v) min_v = v;
    if (v > max_v) max_v = v;
    sum += v;
    ++count;
  }

  void print(const char* name) const {
    if (count == 0) {
      Serial.printf("%-12s no samples\n", name);
      return;
    }
    Serial.printf("%-12s min=%4d mean=%4d max=%4d n=%d\n",
                  name, min_v, static_cast<int>(sum / count), max_v, count);
  }
};

SampleStats countdown(const char* title, int seconds, const char* line3 = "",
                      int sample_pin = -1) {
  SampleStats stats;
  const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000U;
  char left_buf[24];
  char val_buf[24];
  while (static_cast<int32_t>(end_ms - millis()) > 0) {
    const int32_t left_ms = static_cast<int32_t>(end_ms - millis());
    std::snprintf(left_buf, sizeof(left_buf), "%2d s left", (left_ms + 999) / 1000);
    if (sample_pin >= 0) {
      const int v = adc_avg(static_cast<uint8_t>(sample_pin));
      stats.add(v);
      std::snprintf(val_buf, sizeof(val_buf), "value %d", v);
    } else {
      val_buf[0] = '\0';
    }
    show4(title, left_buf, line3, val_buf);
    delay(300);
  }
  return stats;
}

void case_lines() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);
  Wire.setTimeOut(20);
  bool found_oled = false;
  Serial.print("i2c scan: [");
  bool first = true;
  for (uint8_t addr = 1; addr < 127; ++addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      if (!first) Serial.print(", ");
      Serial.printf("0x%02x", addr);
      first = false;
      if (addr == OLED_I2C_ADDR) found_oled = true;
    }
  }
  Serial.printf("] -> %s\n", found_oled ? "OLED OK" : "OLED NOT FOUND");

  Wire.end();
  const struct { const char* name; uint8_t pin; } lines[2] = {
      {"SDA D21", PIN_SDA}, {"SCL D22", PIN_SCL},
  };
  for (const auto& l : lines) {
    int down = 0, up = 0;
    pinMode(l.pin, INPUT_PULLDOWN);
    for (int i = 0; i < 20; ++i) down += digitalRead(l.pin);
    pinMode(l.pin, INPUT_PULLUP);
    for (int i = 0; i < 20; ++i) up += digitalRead(l.pin);
    const char* level = "HELD LOW (short to GND?)";
    if (down == 20) {
      level = "pulled HIGH by the module";
    } else if (up == 20) {
      level = "floats (no module pull-up: unpowered or wire off)";
    }
    Serial.printf("%-8s pulldown_high=%2d/20 pullup_high=%2d/20 -> %s\n", l.name, down, up, level);
  }
  g_oled.begin(PIN_SDA, PIN_SCL, OLED_I2C_ADDR, kOledTestContrast);
}

void case_oled() {
  int ok = 0;
  char pass_buf[24];
  for (int i = 0; i < 20; ++i) {
    const uint32_t before = g_oled.failed_frames();
    g_oled.reinit(kOledTestContrast);
    std::snprintf(pass_buf, sizeof(pass_buf), "PASS %d/20", i + 1);
    show4("AIRAMI OLED", pass_buf, "T:31.0C RH:48%", "AI:AMAN 97%");
    if (g_oled.failed_frames() == before && g_oled.is_ready()) {
      ++ok;
    } else {
      Serial.printf("pass %d FAIL\n", i + 1);
    }
    delay(500);
  }
  Serial.printf("oled %d/20 ok\n", ok);
}

void case_oled_load() {
  g_oled.reinit(kOledTestContrast);
  g_oled.send_cmd(0xAE);  // Display OFF
  int off_ok = 0;
  for (int i = 0; i < 10; ++i) {
    if (g_oled.send_cmd(0xE3)) ++off_ok;  // NOP
    delay(300);
  }
  g_oled.send_cmd(0x81);
  g_oled.send_cmd(0xFF);
  g_oled.send_cmd(0xA5);  // Entire display ON
  g_oled.send_cmd(0xAF);
  delay(500);
  int on_ok = 0;
  for (int i = 0; i < 20; ++i) {
    if (g_oled.send_cmd(0xE3)) ++on_ok;
    delay(300);
  }
  g_oled.send_cmd(0xA4);
  g_oled.send_cmd(0xAE);
  g_oled.reinit(kOledTestContrast);
  Serial.printf("display OFF %d/10 ok | all lit, full contrast %d/20 ok\n", off_ok, on_ok);
}

void case_dht() {
  char r_buf[24], v_buf[24];
  for (int i = 0; i < 5; ++i) {
    std::snprintf(r_buf, sizeof(r_buf), "read %d/5", i + 1);
    show4("DHT D15", r_buf);
    delay(2000);
    const float h = g_dht.readHumidity();
    const float t = g_dht.readTemperature();
    if (std::isnan(t) || std::isnan(h)) {
      Serial.printf("read %d: ERROR (NaN)\n", i + 1);
    } else {
      Serial.printf("read %d: %.1f C, %.0f %%\n", i + 1, t, h);
      std::snprintf(v_buf, sizeof(v_buf), "%.1f C  %.0f %%", t, h);
      show4("DHT D15", r_buf, v_buf);
    }
  }
}

void case_ldr() {
  countdown("LDR: HANDS OFF", 8, "next: FLASHLIGHT", PIN_LDR).print("hands off");
  countdown("LDR: FLASHLIGHT", 10, "next: COVER", PIN_LDR).print("flashlight");
  countdown("LDR: COVER IT", 12, "", PIN_LDR).print("cover");
}

void case_mq2() {
  countdown("MQ2: HANDS OFF", 8, "next: GAS", PIN_GAS).print("clean air");
  countdown("MQ2: GAS NOW", 12, "unlit lighter", PIN_GAS).print("gas");
  countdown("MQ2: STOP GAS", 15, "let it clear", PIN_GAS).print("recovery");
}

void case_leds() {
  const struct { const char* name; uint8_t pin; } leds[3] = {
      {"LED RED D2", PIN_LED_R},
      {"LED YELLOW D4", PIN_LED_Y},
      {"LED GREEN D5", PIN_LED_G},
  };
  for (const auto& l : leds) {
    digitalWrite(l.pin, HIGH);
    countdown(l.name, 2, "should be ON");
    digitalWrite(l.pin, LOW);
  }
  Serial.println("leds: red, yellow, green, 2 s each");
}

void case_buzzer() {
  char buf[24];
  for (int i = 0; i < 3; ++i) {
    std::snprintf(buf, sizeof(buf), "beep %d/3", i + 1);
    show4("BUZZER D19", buf);
    write_buzzer(true, 1500);
    delay(300);
    write_buzzer(false);
    delay(400);
  }
  Serial.println("buzzer: 3 beeps");
}

void case_fan(const char* arg) {
  int seconds = (arg && *arg) ? std::atoi(arg) : 5;
  if (seconds < 1 || seconds > 60) seconds = 5;
  char title[24];
  std::snprintf(title, sizeof(title), "FAN D%d ON", PIN_FAN);
  digitalWrite(PIN_LED_G, HIGH);
  digitalWrite(PIN_FAN, HIGH);
  Serial.printf("fan: GPIO%d HIGH for %d s, GREEN LED on\n", PIN_FAN, seconds);
  countdown(title, seconds, "GREEN LED");
  digitalWrite(PIN_FAN, LOW);
  digitalWrite(PIN_LED_G, LOW);
  digitalWrite(PIN_LED_R, HIGH);
  Serial.println("fan: off, RED LED on");
  std::snprintf(title, sizeof(title), "FAN D%d OFF", PIN_FAN);
  countdown(title, 3, "RED LED");
}

void case_servo() {
  const struct { int angle; const char* pos; const char* label; const char* color; uint8_t led; }
      steps[4] = {
          {180, "OPEN", "AMAN", "GREEN", PIN_LED_G},
          {90, "HALF", "BERESIKO", "YELLOW", PIN_LED_Y},
          {0, "CLOSED", "BAHAYA", "RED", PIN_LED_R},
          {180, "OPEN", "AMAN", "GREEN", PIN_LED_G},
      };
  char title[24], line3[24];
  for (const auto& s : steps) {
    digitalWrite(PIN_LED_R, LOW);
    digitalWrite(PIN_LED_Y, LOW);
    digitalWrite(PIN_LED_G, LOW);
    digitalWrite(s.led, HIGH);
    const uint16_t us = angle_to_us(s.angle);
    write_servo_us(us);
    Serial.printf("%-6s %3d deg %4u us %s LED %s\n", s.pos, s.angle, us, s.color, s.label);
    std::snprintf(title, sizeof(title), "SERVO %s", s.pos);
    std::snprintf(line3, sizeof(line3), "%d deg %s", s.angle, s.color);
    countdown(title, 8, line3);
  }
  Serial.println("servo: done (green=180 yellow=90 red=0)");
}

void case_servo_range() {
  const struct { uint16_t us; const char* label; } steps[5] = {
      {1500, "CENTER"},
      {airami::SERVO_MAX_US, "CAL HIGH"},
      {airami::SERVO_MIN_US, "CAL LOW"},
      {airami::SERVO_MAX_US, "CAL HIGH"},
      {1500, "CENTER"},
  };
  char title[24], line3[24];
  for (const auto& s : steps) {
    write_servo_us(s.us);
    Serial.printf("%-12s %4u us\n", s.label, s.us);
    std::snprintf(title, sizeof(title), "SERVO %s", s.label);
    std::snprintf(line3, sizeof(line3), "%u us", s.us);
    countdown(title, 6, line3);
  }
  Serial.println("servo-range: done");
}

void case_servo_cal() {
  const uint16_t targets[] = {1200, 1000, 800, 600, 500, 1800, 2000, 2200, 2400, 2500};
  constexpr int n = sizeof(targets) / sizeof(targets[0]);
  char title[24], line3[24];
  for (int i = 0; i < n; ++i) {
    write_servo_us(1520);
    std::snprintf(title, sizeof(title), "%d/%d CENTER", i + 1, n);
    std::snprintf(line3, sizeof(line3), "next: %u us", targets[i]);
    countdown(title, 1, line3);

    write_servo_us(targets[i]);
    Serial.printf("target %2d: %4u us\n", i + 1, targets[i]);
    std::snprintf(title, sizeof(title), "%d/%d TARGET", i + 1, n);
    std::snprintf(line3, sizeof(line3), "%u us", targets[i]);
    countdown(title, 4, line3);
  }
  write_servo_us(1520);
  countdown("SERVO CAL DONE", 1, "back to center");
  Serial.println("servo-cal: done");
}

void case_servo_pulse(const char* arg) {
  int us = 1520;
  int seconds = 15;
  if (arg && *arg) {
    std::sscanf(arg, "%d %d", &us, &seconds);
  }
  if (us < 500 || us > 2500) {
    Serial.println("pulse must be 500..2500 us");
    return;
  }
  if (seconds < 1 || seconds > 120) seconds = 15;
  char line3[24];
  write_servo_us(1520);
  std::snprintf(line3, sizeof(line3), "then %d us", us);
  countdown("SERVO CENTER", 1, line3);
  write_servo_us(static_cast<uint16_t>(us));
  Serial.printf("holding %d us for %d s\n", us, seconds);
  std::snprintf(line3, sizeof(line3), "%d us", us);
  countdown("SERVO HOLD", seconds, line3);
}

void case_heap() {
  Serial.printf("free_heap=%u B  min_free_heap=%u B  flash_size=%u B\n",
                ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getFlashChipSize());
}

void print_help() {
  Serial.println(
      "\nAIRAMI v3 C++ Hardware Test CLI (115200 baud)\n"
      "Commands:\n"
      "  lines                  - I2C scan + SDA/SCL pull-up diagnostic\n"
      "  oled                   - 20 OLED init+draw passes\n"
      "  oled-load              - Display OFF vs all-lit full-contrast sag test\n"
      "  dht                    - 5 DHT11/DHT22 reads (GPIO15)\n"
      "  ldr                    - LDR hands-off / flashlight / cover (GPIO34)\n"
      "  mq2                    - MQ-2 clean / gas / recovery (GPIO35)\n"
      "  leds                   - Red/Yellow/Green LEDs 2 s each\n"
      "  buzzer                 - 3 passive buzzer beeps (GPIO19)\n"
      "  fan [sec]              - Fan MOSFET ON for [sec] (default 5, GPIO"
      " per pins.h/config.h)\n"
      "  servo                  - 180 (green) -> 90 (yellow) -> 0 (red) -> 180\n"
      "  servo-range            - Calibrated 600-2400 us span\n"
      "  servo-cal              - Sweep 500..2500 us from center\n"
      "  servo-pulse <us> [sec] - Hold exact pulse width (500..2500 us)\n"
      "  heap                   - Print ESP32 free/min heap & flash size\n"
      "  all                    - Run lines, oled, dht, ldr, mq2, leds, buzzer, fan, servo\n"
      "  help                   - Show this menu\n");
}

void run_command(char* line) {
  while (*line == ' ' || *line == '\t') ++line;
  size_t len = std::strlen(line);
  while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
    line[--len] = '\0';
  }
  if (len == 0) return;

  char* arg = std::strchr(line, ' ');
  if (arg != nullptr) {
    *arg++ = '\0';
    while (*arg == ' ') ++arg;
  }

  if (std::strcmp(line, "help") == 0) {
    print_help();
  } else if (std::strcmp(line, "lines") == 0) {
    case_lines();
  } else if (std::strcmp(line, "oled") == 0) {
    case_oled();
  } else if (std::strcmp(line, "oled-load") == 0) {
    case_oled_load();
  } else if (std::strcmp(line, "dht") == 0) {
    case_dht();
  } else if (std::strcmp(line, "ldr") == 0) {
    case_ldr();
  } else if (std::strcmp(line, "mq2") == 0) {
    case_mq2();
  } else if (std::strcmp(line, "leds") == 0) {
    case_leds();
  } else if (std::strcmp(line, "buzzer") == 0) {
    case_buzzer();
  } else if (std::strcmp(line, "fan") == 0) {
    case_fan(arg);
  } else if (std::strcmp(line, "servo") == 0) {
    case_servo();
  } else if (std::strcmp(line, "servo-range") == 0) {
    case_servo_range();
  } else if (std::strcmp(line, "servo-cal") == 0) {
    case_servo_cal();
  } else if (std::strcmp(line, "servo-pulse") == 0) {
    case_servo_pulse(arg);
  } else if (std::strcmp(line, "heap") == 0) {
    case_heap();
  } else if (std::strcmp(line, "all") == 0) {
    Serial.println("\n=== lines ==="); case_lines();
    Serial.println("\n=== oled ==="); case_oled();
    Serial.println("\n=== dht ==="); case_dht();
    Serial.println("\n=== ldr ==="); case_ldr();
    Serial.println("\n=== mq2 ==="); case_mq2();
    Serial.println("\n=== leds ==="); case_leds();
    Serial.println("\n=== buzzer ==="); case_buzzer();
    Serial.println("\n=== fan ==="); case_fan(nullptr);
    Serial.println("\n=== servo ==="); case_servo();
  } else {
    Serial.printf("Unknown command '%s'. Type 'help'.\n", line);
    return;
  }

  safe_actuators();
  show4("DONE", line);
  if (g_oled.failed_frames() > 0) {
    Serial.printf("oled frame failures: %lu\n", static_cast<unsigned long>(g_oled.failed_frames()));
  }
}

char g_cmd_buf[64];
size_t g_cmd_len = 0;

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_Y, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_SERVO, 50, kServoResBits);
  ledcAttach(PIN_BUZZER, 1500, kBuzzerResBits);
#else
  ledcSetup(kServoChannel, 50, kServoResBits);
  ledcAttachPin(PIN_SERVO, kServoChannel);
  ledcSetup(kBuzzerChannel, 1500, kBuzzerResBits);
  ledcAttachPin(PIN_BUZZER, kBuzzerChannel);
#endif

  safe_actuators();
  g_dht.begin();
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_LDR, ADC_11db);
  analogSetPinAttenuation(PIN_GAS, ADC_11db);

  g_oled.begin(PIN_SDA, PIN_SCL, OLED_I2C_ADDR, kOledTestContrast);
  show4("AIRAMI HWTEST", "Serial 115200", "Type 'help'");
  print_help();
  Serial.print("hwtest> ");
}

void loop() {
  while (Serial.available() > 0) {
    const char ch = static_cast<char>(Serial.read());
    if (ch == '\r' || ch == '\n') {
      if (g_cmd_len > 0) {
        g_cmd_buf[g_cmd_len] = '\0';
        Serial.println();
        run_command(g_cmd_buf);
        g_cmd_len = 0;
        Serial.print("hwtest> ");
      }
    } else if (g_cmd_len + 1 < sizeof(g_cmd_buf)) {
      g_cmd_buf[g_cmd_len++] = ch;
      Serial.print(ch);
    }
  }
  delay(10);
}
