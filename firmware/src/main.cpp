#include <Arduino.h>
#include <DHT.h>
#include <WiFi.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "load_config.h"

#include "actuators.h"
#include "classifier.h"
#include "keypad.h"
#include "keypad_hw.h"
#include "network_mqtt.h"
#include "oled.h"
#include "oled_cute.h"
#include "params.h"
#include "pins.h"
#include "telemetry.h"
#include "voice_ptt.h"
#include "wrs.h"

#if __has_include("edge_model.h")
#include "edge_model.h"
#endif

namespace {

#if AIRAMI_DHT_TYPE == 22
constexpr uint8_t kDhtSensorType = DHT22;
#else
constexpr uint8_t kDhtSensorType = DHT11;
#endif

#ifdef AIRAMI_HAS_EDGE_MODEL
constexpr const char* kInferenceEngine = "edge-ml";
#else
constexpr const char* kInferenceEngine = "wrs-fallback";
#endif

constexpr uint32_t kOledFaceAnimMs = 85;   // ~12 FPS smooth expressive eyes & toasts
constexpr uint32_t kOledSlowAnimMs = 180;  // Subtle icon animation on summary page
constexpr uint32_t kToastDurationMs = 1200;

DHT g_dht(PIN_DHT, kDhtSensorType);
airami::OledDisplay g_oled;
airami::CuteOledRenderer g_ui;
airami::Actuators g_actuators;
airami::NetworkMqtt g_net;
airami::KeypadHardware g_keypad;
airami::VoicePtt g_voice;

airami::Calibration g_cal;
airami::MovingAverage<airami::FILTER_SIZE> g_buf_temp;
airami::MovingAverage<airami::FILTER_SIZE> g_buf_hum;
airami::MovingAverage<airami::FILTER_SIZE> g_buf_ldr;
airami::MovingAverage<airami::FILTER_SIZE> g_buf_mq2;
airami::Debouncer g_debouncer(airami::CONFIRM_READINGS);

// System state
bool g_manual_mode = false;
uint32_t g_manual_since_ms = 0;
bool g_alarm_muted = false;
airami::OledPage g_oled_page = airami::OledPage::FACE;

airami::ToastKind g_toast = airami::ToastKind::NONE;
uint32_t g_toast_until_ms = 0;
bool g_oled_err_logged = false;

airami::Status g_current_status = airami::Status::AMAN;
bool g_has_prediction = false;
airami::Prediction g_last_prediction;

float g_temp = 0.0f;
float g_hum = 0.0f;
float g_ldr = 0.0f;
float g_mq2 = 0.0f;
float g_st = 0.0f, g_sh = 0.0f, g_sv = 0.0f, g_sg = 0.0f, g_sd = 0.0f, g_wrs = 0.0f;

bool g_have_data = false;
bool g_has_prev_mq2 = false;
float g_prev_mq2 = 0.0f;
uint32_t g_prev_sample_ms = 0;
uint8_t g_dht_fail_count = 0;

uint32_t g_last_read_ms = 0;
uint32_t g_last_pub_ms = 0;
uint32_t g_last_oled_ms = 0;

void flush_oled_safe(bool partial_face_only = false) {
  if (!g_oled.is_ready()) {
    return;
  }
  const bool ok = partial_face_only ? g_oled.flush_pages(1, 6) : g_oled.flush();
  if (ok) {
    g_oled_err_logged = false;
  } else if (!g_oled_err_logged) {
    g_oled_err_logged = true;
    Serial.println("[OLED] gagal kirim frame");
  }
}

void trigger_toast(airami::ToastKind kind, uint32_t now_ms) {
  g_toast = kind;
  g_toast_until_ms = now_ms + kToastDurationMs;
}

void on_voice_visual(airami::VoiceVisualState state, uint8_t audio_level, const char* title,
                     const char* subtitle, bool partial_face_only) {
  if (!g_oled.is_ready()) {
    return;
  }
  g_ui.render_voice(g_oled.canvas(), state, audio_level, title, subtitle, millis());
  flush_oled_safe(partial_face_only);
}

void on_wifi_tick(uint32_t now_ms) {
  if (!g_oled.is_ready()) {
    return;
  }
  g_ui.render_wifi_connecting(g_oled.canvas(), now_ms);
  flush_oled_safe(false);
}

void play_boot_wakeup() {
  if (!g_oled.is_ready()) {
    return;
  }
  constexpr uint32_t kBootDurMs = 1400;
  const uint32_t t0 = millis();
  while (true) {
    const uint32_t elapsed = millis() - t0;
    const float p = static_cast<float>(elapsed) / static_cast<float>(kBootDurMs);
    g_ui.render_boot_wakeup(g_oled.canvas(), p);
    flush_oled_safe(false);
    if (elapsed >= kBootDurMs) {
      break;
    }
    delay(70);
  }
}

void enter_manual() {
  g_manual_mode = true;
  g_manual_since_ms = millis();
}

void apply_auto_with_mute() {
  if (g_current_status != airami::Status::BAHAYA) {
    // Auto-clear alarm mute once danger passes so future BAHAYA events always alarm.
    g_alarm_muted = false;
  }
  g_actuators.apply_auto(g_current_status);
  if (g_current_status == airami::Status::BAHAYA && g_alarm_muted) {
    g_actuators.set_buzzer(false);
  }
}

bool is_ptt_held_trampoline() {
  return g_keypad.is_ptt_physically_held();
}

void on_mqtt_command(const char* cmd) {
  const uint32_t now = millis();
  if (std::strcmp(cmd, "MODE_AUTO") == 0) {
    g_manual_mode = false;
    if (g_have_data) {
      apply_auto_with_mute();
    }
    trigger_toast(airami::ToastKind::MODE_AUTO, now);
  } else if (std::strcmp(cmd, "MODE_MANUAL") == 0) {
    enter_manual();
    g_actuators.set_buzzer(false);
    trigger_toast(airami::ToastKind::MODE_MANUAL, now);
  } else if (std::strcmp(cmd, "ON") == 0) {
    enter_manual();
    g_actuators.set_leds(true, true, true);
    g_actuators.set_led_state_label("ALL_ON");
  } else if (std::strcmp(cmd, "OFF") == 0) {
    enter_manual();
    g_actuators.set_leds(false, false, false);
    g_actuators.set_led_state_label("OFF");
    g_actuators.set_buzzer(false);
  } else if (std::strcmp(cmd, "VENT_OPEN") == 0) {
    enter_manual();
    g_actuators.set_servo_angle(180);
    g_actuators.set_vent_state_label("MANUAL_OPEN(180)");
    trigger_toast(airami::ToastKind::VENT_OPEN, now);
  } else if (std::strcmp(cmd, "VENT_CLOSE") == 0) {
    enter_manual();
    g_actuators.set_servo_angle(0);
    g_actuators.set_vent_state_label("MANUAL_CLOSED(0)");
    trigger_toast(airami::ToastKind::VENT_CLOSED, now);
  }
}

void calibrate_baseline() {
  Serial.printf("[BOOT] Pemanasan MQ-2 selama %d s...\n", GAS_WARMUP_S);
  const uint32_t warmup_ms = static_cast<uint32_t>(GAS_WARMUP_S) * 1000U;
  const uint32_t t0 = millis();
  while ((millis() - t0) < warmup_ms) {
    const uint32_t now = millis();
    const uint32_t elapsed = now - t0;
    const int remaining_s = static_cast<int>((warmup_ms - elapsed + 999U) / 1000U);
    if (g_oled.is_ready()) {
      g_ui.render_warmup(g_oled.canvas(), remaining_s, GAS_WARMUP_S, now);
      flush_oled_safe(false);
    }
    delay(110);
  }

  uint32_t total_mq = 0;
  uint32_t total_ldr = 0;
  for (uint8_t i = 0; i < airami::CALIBRATION_SAMPLES; ++i) {
    total_mq += static_cast<uint32_t>(analogRead(PIN_GAS));
    total_ldr += static_cast<uint32_t>(analogRead(PIN_LDR));
    if (g_oled.is_ready()) {
      const float frac =
          static_cast<float>(i + 1U) / static_cast<float>(airami::CALIBRATION_SAMPLES);
      g_ui.render_calibrating(g_oled.canvas(), frac, millis());
      flush_oled_safe(false);
    }
    delay(airami::CALIBRATION_DELAY_MS);
  }

  const float base_mq2 = static_cast<float>(total_mq) / airami::CALIBRATION_SAMPLES;
  const float base_ldr = static_cast<float>(total_ldr) / airami::CALIBRATION_SAMPLES;
  g_cal = airami::make_calibration(base_mq2, base_ldr);

  Serial.printf("BASELINE MQ2 ADC: %.1f\n", g_cal.baseline_mq2);
  Serial.printf("BASELINE LDR ADC: %.1f\n", g_cal.baseline_ldr);
  Serial.printf("MQ2 reference ADC: %.1f\n", g_cal.mq2_reference_adc);
  Serial.printf("LDR reference drop: %.1f\n", g_cal.ldr_reference_drop);
  Serial.println("NOTE: WRS adalah indeks relatif, bukan ppm / PM2.5 / visibilitas meter.");
}

airami::Status predict_status() {
#ifdef AIRAMI_HAS_EDGE_MODEL
  const float features[airami::N_FEATURES] = {g_temp, g_hum, g_sg, g_sd, g_sv};
  g_last_prediction = airami::predict_forest(airami::edge_model::MODEL, features);
  g_has_prediction = true;
  return g_last_prediction.label;
#else
  g_has_prediction = false;
  return airami::classify_wrs(g_wrs, g_current_status, g_sg, g_sd);
#endif
}

bool read_sensors(uint32_t now_ms) {
  // 1 & 2. Temperature & humidity (DHT11 physical / DHT22 Wokwi).
  const float raw_hum = g_dht.readHumidity();
  const float raw_temp = g_dht.readTemperature();
  if (!std::isnan(raw_temp) && !std::isnan(raw_hum)) {
    g_temp = g_buf_temp.push(raw_temp);
    g_hum = g_buf_hum.push(raw_hum);
    g_dht_fail_count = 0;
  } else {
    if (g_dht_fail_count < 255) {
      ++g_dht_fail_count;
    }
    Serial.printf("[DHT] gagal baca %u/%u\n", g_dht_fail_count, airami::DHT_MAX_FAILS);
  }

  // 3 & 4. Light (LDR) and gas/smoke (MQ-2) on ADC1.
  g_ldr = g_buf_ldr.push(static_cast<float>(analogRead(PIN_LDR)));
  g_mq2 = g_buf_mq2.push(static_cast<float>(analogRead(PIN_GAS)));

  const float dt = g_has_prev_mq2
                       ? (static_cast<float>(now_ms - g_prev_sample_ms) / 1000.0f)
                       : (static_cast<float>(airami::READ_MS) / 1000.0f);

  // 5 WRS v3 features
  g_st = airami::calc_ST(g_temp);
  g_sh = airami::calc_SH(g_hum);
  g_sv = airami::calc_SV(g_ldr, g_cal, LDR_DARK_HIGH);
  g_sg = airami::calc_SG(g_mq2, g_cal);
  g_sd = airami::calc_SD(g_mq2, g_has_prev_mq2, g_prev_mq2, dt);
  g_wrs = airami::calc_WRS(g_sg, g_sd, g_st, g_sh, g_sv);

  g_current_status = g_debouncer.update(g_current_status, predict_status());
  g_have_data = true;

  g_prev_mq2 = g_mq2;
  g_prev_sample_ms = now_ms;
  g_has_prev_mq2 = true;

  return g_dht_fail_count < airami::DHT_MAX_FAILS;
}

void update_oled_screen(uint32_t now_ms) {
  if (!g_oled.is_ready()) {
    return;
  }
  if (g_toast != airami::ToastKind::NONE && static_cast<int32_t>(g_toast_until_ms - now_ms) <= 0) {
    g_toast = airami::ToastKind::NONE;
  }

  char ip_buf[20] = "";
  const bool wifi_ok = (WiFi.status() == WL_CONNECTED);
  if (wifi_ok && g_oled_page == airami::OledPage::CONTROLS) {
    const IPAddress ip = WiFi.localIP();
    std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  }

  airami::OledUiState ui_state;
  ui_state.page = g_oled_page;
  ui_state.status = g_current_status;
  ui_state.sensor_error = (g_dht_fail_count >= airami::DHT_MAX_FAILS);
  ui_state.has_prediction = g_has_prediction;
  ui_state.predicted_status = g_last_prediction.label;
  ui_state.confidence = g_last_prediction.confidence;
  ui_state.temp = g_temp;
  ui_state.hum = g_hum;
  ui_state.ldr = g_ldr;
  ui_state.mq2 = g_mq2;
  ui_state.sg = g_sg;
  ui_state.sd = g_sd;
  ui_state.st = g_st;
  ui_state.sh = g_sh;
  ui_state.sv = g_sv;
  ui_state.wrs = g_wrs;
  ui_state.servo_angle = g_actuators.servo_angle();
  ui_state.fan_on = g_actuators.fan_state();
  ui_state.manual_mode = g_manual_mode;
  if (g_manual_mode) {
    const uint32_t elapsed = now_ms - g_manual_since_ms;
    ui_state.manual_left_s =
        elapsed < airami::MANUAL_TIMEOUT_MS ? (airami::MANUAL_TIMEOUT_MS - elapsed) / 1000U : 0;
  }
  ui_state.alarm_muted = g_alarm_muted;
  ui_state.wifi_connected = wifi_ok;
  ui_state.mqtt_connected = g_net.mqtt_connected();
  ui_state.voice_ready = g_voice.is_configured();
  ui_state.ip_str = ip_buf;
  ui_state.engine = kInferenceEngine;
  ui_state.toast = g_toast;
  ui_state.toast_until_ms = g_toast_until_ms;

  g_ui.render(g_oled.canvas(), ui_state, now_ms);
  flush_oled_safe(false);
  g_last_oled_ms = now_ms;
}

void publish_telemetry() {
  if (!g_have_data || !g_net.mqtt_connected()) {
    return;
  }
  airami::TelemetrySnapshot snap;
  snap.temperature = g_temp;
  snap.humidity = g_hum;
  snap.light = g_ldr;
  snap.mq2 = g_mq2;
  snap.sg = g_sg;
  snap.sd = g_sd;
  snap.st = g_st;
  snap.sh = g_sh;
  snap.sv = g_sv;
  snap.wrs = g_wrs;
  snap.status = g_current_status;
  snap.engine = kInferenceEngine;
  snap.led = g_actuators.led_state();
  snap.vent = g_actuators.vent_state();
  snap.servo_angle = g_actuators.servo_angle();
  snap.fan = g_actuators.fan_state();
  snap.mode = g_manual_mode ? "MANUAL" : "AUTO";

  if (g_has_prediction) {
    snap.has_prediction = true;
    snap.prediction = g_last_prediction.label;
    snap.confidence = g_last_prediction.confidence;
    for (uint8_t c = 0; c < airami::N_CLASSES; ++c) {
      snap.probabilities[c] = g_last_prediction.probabilities[c];
    }
#ifdef AIRAMI_HAS_EDGE_MODEL
    snap.model_version = airami::edge_model::MODEL_VERSION;
#endif
  }

  char payload[512];
  if (airami::format_telemetry_json(snap, payload, sizeof(payload)) < 0) {
    Serial.println("[PUB] buffer JSON tidak cukup");
    return;
  }
  g_net.publish_telemetry(payload);
}

void handle_keypad(uint32_t now) {
  const uint8_t pressed = g_keypad.poll(now);
  if (pressed == 0) {
    return;
  }

  // B1: Hold-to-talk Voice AI (read-only Q&A & recommendations)
  if ((pressed & airami::button_mask(airami::Button::VOICE_PTT)) != 0) {
    Serial.println("[BTN] B1: Voice PTT");
    if (g_voice.is_configured()) {
      g_actuators.set_buzzer(false);
      g_voice.run_session();
      if (!g_manual_mode && g_have_data) {
        apply_auto_with_mute();
      }
    } else {
      on_voice_visual(airami::VoiceVisualState::NOTICE, 0, "Voice nonaktif", "Set VOICE_ENABLED",
                      false);
      delay(1000);
    }
    update_oled_screen(millis());
    return;
  }

  bool state_changed = false;

  // B2: Mute / unmute passive alarm buzzer (LEDs, vent, fan stay safe)
  if ((pressed & airami::button_mask(airami::Button::MUTE_ALARM)) != 0) {
    g_alarm_muted = !g_alarm_muted;
    Serial.printf("[BTN] B2: Alarm buzzer %s\n", g_alarm_muted ? "MUTED" : "UNMUTED");
    if (g_alarm_muted) {
      g_actuators.set_buzzer(false);
      trigger_toast(airami::ToastKind::ALARM_MUTED, now);
    } else {
      if (!g_manual_mode && g_have_data) {
        apply_auto_with_mute();
      }
      trigger_toast(airami::ToastKind::ALARM_ON, now);
    }
  }

  // B3: Toggle AUTO <-> MANUAL mode
  if ((pressed & airami::button_mask(airami::Button::MODE_TOGGLE)) != 0) {
    if (g_manual_mode) {
      g_manual_mode = false;
      Serial.println("[BTN] B3: Mode -> AUTO");
      if (g_have_data) {
        apply_auto_with_mute();
      }
      trigger_toast(airami::ToastKind::MODE_AUTO, now);
    } else {
      enter_manual();
      g_actuators.set_buzzer(false);
      Serial.println("[BTN] B3: Mode -> MANUAL (5 mnt)");
      trigger_toast(airami::ToastKind::MODE_MANUAL, now);
    }
    state_changed = true;
  }

  // B4: Cycle OLED display page (Face -> Summary -> Sensors -> Controls)
  if ((pressed & airami::button_mask(airami::Button::OLED_PAGE)) != 0) {
    g_toast = airami::ToastKind::NONE;
    g_oled_page = airami::next_oled_page(g_oled_page);
    Serial.printf("[BTN] B4: OLED page -> %u/%u\n",
                  static_cast<unsigned int>(g_oled_page) + 1U,
                  static_cast<unsigned int>(airami::OledPage::COUNT));
  }

  // B5: Cycle manual vent position (OPEN 180 -> HALF 90 -> CLOSED 0)
  if ((pressed & airami::button_mask(airami::Button::VENT_CYCLE)) != 0) {
    enter_manual();
    g_actuators.set_buzzer(false);
    const auto next = airami::next_manual_vent(g_actuators.servo_angle());
    g_actuators.set_servo_angle(next.angle);
    g_actuators.set_vent_state_label(next.label);
    Serial.printf("[BTN] B5: Vent -> %s\n", next.label);
    if (next.angle > 135) {
      trigger_toast(airami::ToastKind::VENT_OPEN, now);
    } else if (next.angle > 45) {
      trigger_toast(airami::ToastKind::VENT_HALF, now);
    } else {
      trigger_toast(airami::ToastKind::VENT_CLOSED, now);
    }
    state_changed = true;
  }

  // B6: Toggle mitigation fan ON <-> OFF (enters MANUAL mode)
  if ((pressed & airami::button_mask(airami::Button::FAN_TOGGLE)) != 0) {
    enter_manual();
    g_actuators.set_buzzer(false);
    const bool next_fan = !g_actuators.fan_state();
    g_actuators.set_fan(next_fan);
    Serial.printf("[BTN] B6: Fan -> %s\n", next_fan ? "ON" : "OFF");
    trigger_toast(next_fan ? airami::ToastKind::FAN_ON : airami::ToastKind::FAN_OFF, now);
    state_changed = true;
  }

  update_oled_screen(now);
  if (state_changed) {
    publish_telemetry();
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== AIRAMI v3 Firmware (C++ / ESP32) ===");
  Serial.printf("[MEM] Free heap boot: %u B\n", ESP.getFreeHeap());
  Serial.printf("[PIN] Fan=GPIO%d DHT=GPIO%d(DHT%d) LDR=GPIO%d(dark_high=%d) GAS=GPIO%d\n",
                PIN_FAN, PIN_DHT, AIRAMI_DHT_TYPE, PIN_LDR, LDR_DARK_HIGH ? 1 : 0, PIN_GAS);

  g_actuators.begin();
  g_dht.begin();

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_LDR, ADC_11db);
  analogSetPinAttenuation(PIN_GAS, ADC_11db);

  if (!g_oled.begin(PIN_SDA, PIN_SCL, OLED_I2C_ADDR, 0xFF)) {
    Serial.println("[OLED] tidak terdeteksi, lanjut tanpa layar");
  } else {
    play_boot_wakeup();
  }

#ifdef AIRAMI_HAS_EDGE_MODEL
  Serial.printf("[AI] Model edge %s, %u pohon (Flash DROM)\n",
                airami::edge_model::MODEL_VERSION, airami::edge_model::N_TREES);
  if (airami::edge_model::SYNTHETIC) {
    Serial.println("[AI] PERINGATAN: model dilatih dengan data SINTETIS (hanya pengembangan)");
  }
#else
  Serial.println("[AI] edge_model.h tidak tersedia: memakai aturan WRS cadangan");
#endif

  g_net.begin(on_mqtt_command);
  g_keypad.begin();
  g_voice.begin(is_ptt_held_trampoline, on_voice_visual);
  g_net.connect_wifi_blocking(airami::WIFI_CONNECT_TIMEOUT_MS, on_wifi_tick);

  calibrate_baseline();
  g_net.try_connect_mqtt();

  const uint32_t t0 = millis();
  g_last_read_ms = t0 - airami::READ_MS;
  g_last_pub_ms = t0 - airami::PUB_MS;
  g_last_oled_ms = t0;
}

void loop() {
  const uint32_t now = millis();
  g_net.tick(now);

  if (g_manual_mode && (now - g_manual_since_ms) >= airami::MANUAL_TIMEOUT_MS) {
    g_manual_mode = false;
    Serial.println("[MODE] Timeout MANUAL -> AUTO");
    if (g_have_data) {
      apply_auto_with_mute();
    }
    trigger_toast(airami::ToastKind::MODE_AUTO, now);
  }

  if ((now - g_last_read_ms) >= airami::READ_MS) {
    g_last_read_ms = now;
    const bool sensor_ok = read_sensors(now);
    if (!sensor_ok) {
      Serial.printf("SENSOR/SYSTEM ERROR: DHT gagal %ux berturut-turut\n", g_dht_fail_count);
      // Fail-safe prototipe: alarm, tutup ventilasi, fan nyala.
      g_current_status = airami::Status::BAHAYA;
      g_alarm_muted = false;
      g_actuators.apply_auto(g_current_status);
    } else if (!g_manual_mode) {
      apply_auto_with_mute();
    }
    // Di luar fail-safe: gangguan OLED tidak boleh memicu alarm.
    update_oled_screen(now);
  }

  if ((now - g_last_pub_ms) >= airami::PUB_MS) {
    g_last_pub_ms = now;
    publish_telemetry();
  }

  handle_keypad(now);

  // Smooth non-blocking OLED animation ticks (face life, active toasts, spinning fan icon).
  if (g_oled.is_ready()) {
    const bool toast_active =
        (g_toast != airami::ToastKind::NONE) && (static_cast<int32_t>(g_toast_until_ms - now) > 0);
    const bool toast_just_ended =
        (g_toast != airami::ToastKind::NONE) && (static_cast<int32_t>(g_toast_until_ms - now) <= 0);
    const bool fast_anim = toast_active || (g_oled_page == airami::OledPage::FACE);
    const bool slow_anim = (g_oled_page == airami::OledPage::MAIN && g_actuators.fan_state()) ||
                           (g_oled_page == airami::OledPage::CONTROLS && g_manual_mode);

    if (toast_just_ended ||
        (fast_anim && (now - g_last_oled_ms) >= kOledFaceAnimMs) ||
        (slow_anim && (now - g_last_oled_ms) >= kOledSlowAnimMs)) {
      update_oled_screen(now);
    }
  }

  delay(20);
}
