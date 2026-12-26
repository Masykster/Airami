// Airami v3 interactive C++ hardware test suite ([env:hwtest]) over Serial at 115200 baud.
// Flash with: tools/hwtest   (or: pio run -d firmware -e hwtest -t upload -t monitor)

#include <Arduino.h>
#include <DHT.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "load_config.h"

#include "keypad_hw.h"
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
airami::KeypadHardware g_keypad;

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

void case_buttons() {
  g_keypad.begin();
  Serial.printf("buttons: 3x2 keypad Rows=[%d,%d,%d] Cols=[%d,%d] — press B1..B6 for 12 s\n",
                PIN_BTN_ROW0, PIN_BTN_ROW1, PIN_BTN_ROW2, PIN_BTN_COL0, PIN_BTN_COL1);
  Serial.println("  Row0: B1:VOICE  B2:MUTE | Row1: B3:MODE  B4:PAGE | Row2: B5:VENT  B6:FAN");
  uint8_t seen_mask = 0;
  const char* last_name = "Press B1..B6";
  const uint32_t end_ms = millis() + 12000;
  char line2[24];
  while (static_cast<int32_t>(end_ms - millis()) > 0) {
    const uint8_t pressed = g_keypad.poll(millis());
    if (pressed != 0) {
      seen_mask |= pressed;
      for (uint8_t i = 0; i < airami::kButtonCount; ++i) {
        if ((pressed & (1U << i)) != 0) {
          last_name = airami::button_name(static_cast<airami::Button>(i));
          Serial.printf("  PRESSED %s\n", last_name);
        }
      }
    }
    int seen_count = 0;
    for (uint8_t i = 0; i < airami::kButtonCount; ++i) {
      if ((seen_mask & (1U << i)) != 0) ++seen_count;
    }
    std::snprintf(line2, sizeof(line2), "Tested: %d/6", seen_count);
    show4("6-BTN KEYPAD", last_name, line2);
    delay(15);
  }
  Serial.printf("buttons: done (seen bitmask=0x%02X)\n", seen_mask);
}

void case_mic() {
  // Keep MAX98357A silent while sharing BCLK/WS clocks with INMP441.
  pinMode(PIN_I2S_SPK_DIN, OUTPUT);
  digitalWrite(PIN_I2S_SPK_DIN, LOW);

  i2s_config_t cfg{};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = 16000;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = 256;

  i2s_pin_config_t pins{};
  pins.bck_io_num = PIN_I2S_MIC_SCK;
  pins.ws_io_num = PIN_I2S_MIC_WS;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_I2S_MIC_SD;

  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK ||
      i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
    Serial.println("mic: I2S init FAILED");
    i2s_driver_uninstall(I2S_NUM_0);
    return;
  }
  Serial.printf("mic: INMP441 SCK=%d WS=%d SD=%d (speak for 4 s)\n",
                PIN_I2S_MIC_SCK, PIN_I2S_MIC_WS, PIN_I2S_MIC_SD);
  int32_t raw[256];
  size_t bytes_read = 0;
  for (int i = 0; i < 2; ++i) {
    i2s_read(I2S_NUM_0, raw, sizeof(raw), &bytes_read, pdMS_TO_TICKS(100));
  }

  const uint32_t end_ms = millis() + 4000;
  char line2[24];
  while (static_cast<int32_t>(end_ms - millis()) > 0) {
    int32_t peak = 0;
    double sum_sq = 0.0;
    int total = 0;
    for (int f = 0; f < 16; ++f) {
      if (i2s_read(I2S_NUM_0, raw, sizeof(raw), &bytes_read, pdMS_TO_TICKS(100)) != ESP_OK) continue;
      const size_t n = bytes_read / sizeof(int32_t);
      for (size_t i = 0; i < n; ++i) {
        int32_t s = raw[i] >> 14;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        const int32_t a = s < 0 ? -s : s;
        if (a > peak) peak = a;
        sum_sq += static_cast<double>(s) * static_cast<double>(s);
        ++total;
      }
    }
    const int rms = total > 0 ? static_cast<int>(std::sqrt(sum_sq / total)) : 0;
    Serial.printf("  rms=%5d  peak=%5ld\n", rms, static_cast<long>(peak));
    std::snprintf(line2, sizeof(line2), "RMS:%d PK:%ld", rms, static_cast<long>(peak));
    show4("INMP441 MIC", line2, "Speak now...");
  }
  i2s_driver_uninstall(I2S_NUM_0);
  Serial.println("mic: done (if rms=0 always, check VDD=3V3, L/R=GND, SCK/WS/SD)");
}

void case_spk() {
  i2s_config_t cfg{};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = 16000;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = 256;
  cfg.tx_desc_auto_clear = true;

  i2s_pin_config_t pins{};
  pins.bck_io_num = PIN_I2S_SPK_BCLK;
  pins.ws_io_num = PIN_I2S_SPK_LRC;
  pins.data_out_num = PIN_I2S_SPK_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  if (i2s_driver_install(I2S_NUM_1, &cfg, 0, nullptr) != ESP_OK ||
      i2s_set_pin(I2S_NUM_1, &pins) != ESP_OK) {
    Serial.println("spk: I2S init FAILED");
    i2s_driver_uninstall(I2S_NUM_1);
    return;
  }

  Serial.printf("spk: MAX98357A BCLK=%d LRC=%d DIN=%d (playing 440/660/880 Hz chime)\n",
                PIN_I2S_SPK_BCLK, PIN_I2S_SPK_LRC, PIN_I2S_SPK_DIN);
  show4("MAX98357A SPK", "440/660/880 Hz", "Listen now...");
  const float freqs[3] = {440.0f, 660.0f, 880.0f};
  int16_t buf[256];
  size_t written = 0;
  for (int t = 0; t < 3; ++t) {
    float phase = 0.0f;
    const float step = 2.0f * 3.14159265f * freqs[t] / 16000.0f;
    // ~0.4 s per tone = 25 frames of 256 samples @ 16 kHz
    for (int f = 0; f < 25; ++f) {
      for (int i = 0; i < 256; ++i) {
        buf[i] = static_cast<int16_t>(std::sin(phase) * 9000.0f);
        phase += step;
        if (phase >= 6.2831853f) phase -= 6.2831853f;
      }
      i2s_write(I2S_NUM_1, buf, sizeof(buf), &written, pdMS_TO_TICKS(500));
    }
  }
  i2s_zero_dma_buffer(I2S_NUM_1);
  delay(40);
  i2s_driver_uninstall(I2S_NUM_1);
  pinMode(PIN_I2S_SPK_DIN, OUTPUT);
  digitalWrite(PIN_I2S_SPK_DIN, LOW);
  Serial.println("spk: done");
}

void case_voice_ping() {
  if (std::strlen(VOICE_HOST) == 0) {
    Serial.println("voice: VOICE_HOST is empty in airami_config.h");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("voice: connecting WiFi '%s'...", WIFI_SSID);
    show4("VOICE PING", "Connecting WiFi");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 12000) {
      delay(300);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("voice: WiFi connect timeout");
      return;
    }
    Serial.printf("voice: WiFi IP=%s\n", WiFi.localIP().toString().c_str());
  }

  Serial.printf("voice: GET http://%s:%d/health\n", VOICE_HOST, VOICE_PORT);
  show4("VOICE PING", VOICE_HOST, "GET /health");
  WiFiClient client;
  client.setTimeout(3000);
  if (!client.connect(VOICE_HOST, VOICE_PORT)) {
    Serial.println("voice: TCP connect FAILED (check firewall / dashboard running / IP)");
    return;
  }
  client.printf("GET /health HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n",
                VOICE_HOST, VOICE_PORT);
  const uint32_t t0 = millis();
  while ((client.connected() || client.available()) && (millis() - t0) < 5000) {
    while (client.available()) {
      Serial.write(client.read());
    }
    delay(10);
  }
  Serial.println();
  client.stop();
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
      "  buttons (or ptt)       - Test all 6 lid control buttons (3x2 matrix, 12 s)\n"
      "  mic                    - INMP441 I2S live RMS/peak test (4 s)\n"
      "  spk                    - MAX98357A I2S 440/660/880 Hz chime test\n"
      "  voice                  - Connect WiFi and ping LAN Voice Gateway /health\n"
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
  } else if (std::strcmp(line, "buttons") == 0 || std::strcmp(line, "ptt") == 0) {
    case_buttons();
  } else if (std::strcmp(line, "mic") == 0) {
    case_mic();
  } else if (std::strcmp(line, "spk") == 0) {
    case_spk();
  } else if (std::strcmp(line, "voice") == 0) {
    case_voice_ping();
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
