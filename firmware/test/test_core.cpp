#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "classifier.h"
#include "keypad.h"
#include "oled_canvas.h"
#include "oled_cute.h"
#include "telemetry.h"
#include "wrs.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL [line %d]: %s\n", line, msg);
    ++g_failures;
  }
}

void check_near(float actual, float expected, float tol, const char* msg, int line) {
  if (std::fabs(actual - expected) > tol) {
    std::fprintf(stderr, "FAIL [line %d]: %s (got %.6f, expected %.6f)\n",
                 line, msg, static_cast<double>(actual), static_cast<double>(expected));
    ++g_failures;
  }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_NEAR(a, b, tol) check_near((a), (b), (tol), #a " ~= " #b, __LINE__)

void test_moving_average() {
  airami::MovingAverage<5> ma;
  CHECK_NEAR(ma.push(10.0f), 10.0f, 1e-5f);
  CHECK_NEAR(ma.push(20.0f), 15.0f, 1e-5f);
  CHECK_NEAR(ma.push(30.0f), 20.0f, 1e-5f);
  CHECK_NEAR(ma.push(40.0f), 25.0f, 1e-5f);
  CHECK_NEAR(ma.push(50.0f), 30.0f, 1e-5f);
  // 6th sample evicts 10.0 -> (20+30+40+50+60)/5 = 40.0
  CHECK_NEAR(ma.push(60.0f), 40.0f, 1e-5f);
  CHECK(ma.count() == 5);
}

void test_wrs_features_and_score() {
  // Match airami/simulator.py reference calibration: MQ2=900, LDR=1800
  const auto cal = airami::make_calibration(900.0f, 1800.0f);
  CHECK_NEAR(cal.mq2_reference_adc, 2700.0f, 1e-5f);
  CHECK_NEAR(cal.ldr_reference_drop, 1080.0f, 1e-5f);

  // ST: (36.5 - 28) / 17 * 100 = 50.0
  CHECK_NEAR(airami::calc_ST(36.5f), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_ST(20.0f), 0.0f, 1e-4f);
  CHECK_NEAR(airami::calc_ST(55.0f), 100.0f, 1e-4f);

  // SH: (60 - 40) / 40 * 100 = 50.0
  CHECK_NEAR(airami::calc_SH(40.0f), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SH(80.0f), 0.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SH(10.0f), 100.0f, 1e-4f);

  // SV dark-high (physical): ldr rises by 540 -> 50.0
  CHECK_NEAR(airami::calc_SV(2340.0f, cal, true), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SV(1200.0f, cal, true), 0.0f, 1e-4f);
  // SV dark-low (Wokwi): ldr drops by 540 -> 50.0
  CHECK_NEAR(airami::calc_SV(1260.0f, cal, false), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SV(2400.0f, cal, false), 0.0f, 1e-4f);

  // SG: (1800 - 900) / 1800 * 100 = 50.0
  CHECK_NEAR(airami::calc_SG(1800.0f, cal), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SG(500.0f, cal), 0.0f, 1e-4f);

  // SD: rise 150 over 2.5 s -> 150 / (120 * 2.5) * 100 = 50.0
  CHECK_NEAR(airami::calc_SD(1050.0f, false, 900.0f, 2.5f), 0.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SD(1050.0f, true, 900.0f, 2.5f), 50.0f, 1e-4f);
  CHECK_NEAR(airami::calc_SD(800.0f, true, 900.0f, 2.5f), 0.0f, 1e-4f);

  // WRS: all 50.0 -> 50.0
  CHECK_NEAR(airami::calc_WRS(50.0f, 50.0f, 50.0f, 50.0f, 50.0f), 50.0f, 1e-4f);
}

void test_wrs_hysteresis_and_override() {
  using airami::Status;
  // Escalation
  CHECK(airami::classify_wrs(29.9f, Status::AMAN, 10.0f, 0.0f) == Status::AMAN);
  CHECK(airami::classify_wrs(30.0f, Status::AMAN, 10.0f, 0.0f) == Status::BERESIKO);
  CHECK(airami::classify_wrs(60.0f, Status::BERESIKO, 50.0f, 0.0f) == Status::BAHAYA);

  // Hysteresis hold during recovery
  CHECK(airami::classify_wrs(58.0f, Status::BAHAYA, 50.0f, 0.0f) == Status::BAHAYA);
  CHECK(airami::classify_wrs(56.9f, Status::BAHAYA, 50.0f, 0.0f) == Status::BERESIKO);
  CHECK(airami::classify_wrs(28.0f, Status::BERESIKO, 10.0f, 0.0f) == Status::BERESIKO);
  CHECK(airami::classify_wrs(26.9f, Status::BERESIKO, 10.0f, 0.0f) == Status::AMAN);

  // Priority override (SG or SD >= 85)
  CHECK(airami::classify_wrs(20.0f, Status::AMAN, 85.0f, 0.0f) == Status::BAHAYA);
  CHECK(airami::classify_wrs(20.0f, Status::AMAN, 0.0f, 85.0f) == Status::BAHAYA);
}

void test_debouncer() {
  using airami::Status;
  airami::Debouncer d(2);

  // Escalations are immediate
  CHECK(d.update(Status::AMAN, Status::BERESIKO) == Status::BERESIKO);
  CHECK(d.update(Status::BERESIKO, Status::BAHAYA) == Status::BAHAYA);

  // De-escalation needs 2 consecutive identical lower readings
  CHECK(d.update(Status::BAHAYA, Status::BERESIKO) == Status::BAHAYA);
  CHECK(d.update(Status::BAHAYA, Status::BERESIKO) == Status::BERESIKO);

  // Non-consecutive lower readings reset pending count
  CHECK(d.update(Status::BAHAYA, Status::BERESIKO) == Status::BAHAYA);
  CHECK(d.update(Status::BAHAYA, Status::AMAN) == Status::BAHAYA);
  CHECK(d.update(Status::BAHAYA, Status::AMAN) == Status::AMAN);
}

void test_tiny_forest() {
  // Two-tree toy forest:
  // Tree 0: if sg (feat 2) <= 30.0 -> leaf 0 (AMAN 0.9, BERESIKO 0.1, BAHAYA 0.0)
  //         else                   -> leaf 1 (AMAN 0.0, BERESIKO 0.2, BAHAYA 0.8)
  // Tree 1: if temp (feat 0) <= 35.0 -> leaf 0 (AMAN 0.8, BERESIKO 0.2, BAHAYA 0.0)
  //         else                     -> leaf 1 (AMAN 0.1, BERESIKO 0.7, BAHAYA 0.2)
  static constexpr uint16_t node_off[2] = {0, 3};
  static constexpr uint16_t leaf_off[2] = {0, 2};
  static constexpr int8_t feat[6] = {2, -1, -1, 0, -1, -1};
  static constexpr float thresh[6] = {30.0f, 0.0f, 0.0f, 35.0f, 0.0f, 0.0f};
  static constexpr int16_t left[6] = {1, 0, 1, 1, 0, 1};
  static constexpr int16_t right[6] = {2, 0, 0, 2, 0, 0};
  static constexpr float probs[12] = {
      0.9f, 0.1f, 0.0f,
      0.0f, 0.2f, 0.8f,
      0.8f, 0.2f, 0.0f,
      0.1f, 0.7f, 0.2f,
  };
  const airami::ForestModel model{
      "test-v1", true, 2, 3, feat, thresh, left, right, probs, node_off, leaf_off};

  const float clean[5] = {30.0f, 60.0f, 10.0f, 0.0f, 0.0f};
  const auto p1 = airami::predict_forest(model, clean);
  CHECK(p1.label == airami::Status::AMAN);
  CHECK_NEAR(p1.probabilities[0], 0.85f, 1e-6f);
  CHECK_NEAR(p1.probabilities[1], 0.15f, 1e-6f);
  CHECK_NEAR(p1.probabilities[2], 0.00f, 1e-6f);
  CHECK_NEAR(p1.confidence, 0.85f, 1e-6f);

  const float smoky[5] = {38.0f, 40.0f, 55.0f, 10.0f, 20.0f};
  const auto p2 = airami::predict_forest(model, smoky);
  // avg([0.0,0.2,0.8], [0.1,0.7,0.2]) = [0.05, 0.45, 0.50]
  CHECK(p2.label == airami::Status::BAHAYA);
  CHECK_NEAR(p2.probabilities[0], 0.05f, 1e-6f);
  CHECK_NEAR(p2.probabilities[1], 0.45f, 1e-6f);
  CHECK_NEAR(p2.probabilities[2], 0.50f, 1e-6f);
}

void test_telemetry_json() {
  airami::TelemetrySnapshot snap;
  snap.temperature = 30.14f;
  snap.humidity = 58.4f;
  snap.light = 1820.2f;
  snap.mq2 = 940.6f;
  snap.sg = 12.5f;
  snap.sd = 3.2f;
  snap.st = 12.4f;
  snap.sh = 4.0f;
  snap.sv = 8.7f;
  snap.wrs = 10.1f;
  snap.status = airami::Status::AMAN;
  snap.engine = "edge-ml";
  snap.led = "GREEN";
  snap.vent = "OPEN_CLEAN(180)";
  snap.servo_angle = 180;
  snap.fan = false;
  snap.mode = "AUTO";
  snap.has_prediction = true;
  snap.prediction = airami::Status::AMAN;
  snap.confidence = 0.94f;
  snap.probabilities[0] = 0.94f;
  snap.probabilities[1] = 0.06f;
  snap.probabilities[2] = 0.0f;
  snap.model_version = "2026-12-26T05:28:10+00:00";

  char buf[512];
  const int n = airami::format_telemetry_json(snap, buf, sizeof(buf));
  CHECK(n > 0 && static_cast<size_t>(n) < sizeof(buf));
  const std::string json(buf);
  CHECK(json.find("\"temperature\":30.1") != std::string::npos);
  CHECK(json.find("\"humidity\":58") != std::string::npos);
  CHECK(json.find("\"mq2\":941") != std::string::npos);
  CHECK(json.find("\"fan\":false") != std::string::npos);
  CHECK(json.find("\"engine\":\"edge-ml\"") != std::string::npos);
  CHECK(json.find("\"probabilities\":{\"AMAN\":0.940,\"BERESIKO\":0.060,\"BAHAYA\":0.000}") !=
        std::string::npos);
  CHECK(json.find("\"model\":\"2026-12-26T05:28:10+00:00\"}") != std::string::npos);

  // Fallback mode omits prediction/probabilities/model
  snap.has_prediction = false;
  snap.engine = "wrs-fallback";
  const int n2 = airami::format_telemetry_json(snap, buf, sizeof(buf));
  CHECK(n2 > 0);
  const std::string json2(buf);
  CHECK(json2.find("\"engine\":\"wrs-fallback\"") != std::string::npos);
  CHECK(json2.find("\"prediction\"") == std::string::npos);
  CHECK(json2.back() == '}');
}

void test_keypad_debounce_and_helpers() {
  using airami::Button;
  using airami::button_mask;
  airami::KeypadTracker tracker(40);

  // Brief contact bounce (< 40 ms) must not trigger a press.
  CHECK(tracker.update(button_mask(Button::VOICE_PTT), 100) == 0);
  CHECK(tracker.update(button_mask(Button::VOICE_PTT), 130) == 0);
  CHECK(tracker.update(0, 135) == 0);
  CHECK(!tracker.is_held(Button::VOICE_PTT));

  // Stable press (>= 40 ms) fires rising edge exactly once and remains held.
  CHECK(tracker.update(button_mask(Button::MUTE_ALARM), 200) == 0);
  CHECK(tracker.update(button_mask(Button::MUTE_ALARM), 240) == button_mask(Button::MUTE_ALARM));
  CHECK(tracker.is_held(Button::MUTE_ALARM));
  CHECK(tracker.update(button_mask(Button::MUTE_ALARM), 280) == 0);

  // Independent simultaneous second button triggers without re-triggering first.
  const uint8_t both = static_cast<uint8_t>(button_mask(Button::MUTE_ALARM) | button_mask(Button::FAN_TOGGLE));
  CHECK(tracker.update(both, 300) == 0);
  CHECK(tracker.update(both, 340) == button_mask(Button::FAN_TOGGLE));
  CHECK(tracker.is_held(Button::MUTE_ALARM) && tracker.is_held(Button::FAN_TOGGLE));

  // Release after debounce clears held state.
  CHECK(tracker.update(0, 400) == 0);
  CHECK(tracker.update(0, 440) == 0);
  CHECK(tracker.held_mask() == 0);

  // Vent cycle: 180 -> 90 -> 0 -> 180.
  const auto s1 = airami::next_manual_vent(180);
  CHECK(s1.angle == 90);
  const auto s2 = airami::next_manual_vent(s1.angle);
  CHECK(s2.angle == 0);
  const auto s3 = airami::next_manual_vent(s2.angle);
  CHECK(s3.angle == 180);

  // OLED page cycle: FACE -> MAIN -> SCORES -> CONTROLS -> FACE.
  auto page = airami::OledPage::FACE;
  page = airami::next_oled_page(page);
  CHECK(page == airami::OledPage::MAIN);
  page = airami::next_oled_page(page);
  CHECK(page == airami::OledPage::SCORES);
  page = airami::next_oled_page(page);
  CHECK(page == airami::OledPage::CONTROLS);
  page = airami::next_oled_page(page);
  CHECK(page == airami::OledPage::FACE);
}

void test_cute_oled_canvas_and_renderer() {
  airami::OledCanvas c;
  c.clear();
  CHECK(c.count_lit_pixels() == 0);

  // Out-of-bounds pixels must be safely ignored.
  c.set_pixel(-5, 10, true);
  c.set_pixel(128, 10, true);
  c.set_pixel(10, -1, true);
  c.set_pixel(10, 64, true);
  CHECK(c.count_lit_pixels() == 0);

  c.fill_round_rect(10, 10, 20, 14, 4, true);
  CHECK(c.get_pixel(20, 17));
  CHECK(!c.get_pixel(10, 10));  // Rounded corner carved out

  airami::CuteOledRenderer ui;
  airami::OledUiState s;
  s.temp = 27.4f;
  s.hum = 58.0f;
  s.wrs = 10.0f;
  s.sg = 8.0f;
  s.wifi_connected = true;
  s.mqtt_connected = true;
  s.ip_str = "192.168.1.42";

  // Verify every page & mood renders non-empty and stays power-safe (<35% lit pixels).
  constexpr size_t kMaxSafePixels = (128 * 64 * 35) / 100;
  for (uint8_t p = 0; p < static_cast<uint8_t>(airami::OledPage::COUNT); ++p) {
    s.page = static_cast<airami::OledPage>(p);
    for (airami::Status st : {airami::Status::AMAN, airami::Status::BERESIKO, airami::Status::BAHAYA}) {
      s.status = st;
      ui.render(c, s, 4000);
      CHECK(c.count_lit_pixels() > 100);
      CHECK(c.count_lit_pixels() < kMaxSafePixels);
    }
  }

  // Verify animations actually change frames across idle/blink/happy phases.
  s.page = airami::OledPage::FACE;
  s.status = airami::Status::AMAN;
  ui.render(c, s, 200);
  const size_t idle_px = c.count_lit_pixels();
  ui.render(c, s, 1050);  // Blink
  const size_t blink_px = c.count_lit_pixels();
  CHECK(blink_px < idle_px);

  // Verify lifecycle & voice screens stay within bounds and non-empty.
  ui.render_boot_wakeup(c, 0.85f);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
  ui.render_wifi_connecting(c, 440);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
  ui.render_warmup(c, 60, 120, 500);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
  ui.render_calibrating(c, 0.5f, 300);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
  ui.render_voice(c, airami::VoiceVisualState::LISTENING, 70, "Mendengarkan...", "Rekam 2s/8s", 240);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
  ui.render_voice(c, airami::VoiceVisualState::SPEAKING, 60, "Menjawab...", "Status: AMAN", 240);
  CHECK(c.count_lit_pixels() > 100 && c.count_lit_pixels() < kMaxSafePixels);
}

}  // namespace

int main() {
  test_moving_average();
  test_wrs_features_and_score();
  test_wrs_hysteresis_and_override();
  test_debouncer();
  test_tiny_forest();
  test_telemetry_json();
  test_keypad_debounce_and_helpers();
  test_cute_oled_canvas_and_renderer();
  if (g_failures == 0) {
    std::printf("ALL airami_core TESTS PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "%d TEST(S) FAILED\n", g_failures);
  return 1;
}
