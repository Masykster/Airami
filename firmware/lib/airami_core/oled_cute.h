#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "keypad.h"
#include "oled_canvas.h"
#include "wrs.h"

namespace airami {

enum class VoiceVisualState : uint8_t {
  IDLE = 0,
  CONNECTING = 1,
  LISTENING = 2,
  THINKING = 3,
  SPEAKING = 4,
  NOTICE = 5,
};

enum class ToastKind : uint8_t {
  NONE = 0,
  FAN_ON = 1,
  FAN_OFF = 2,
  VENT_OPEN = 3,
  VENT_HALF = 4,
  VENT_CLOSED = 5,
  ALARM_MUTED = 6,
  ALARM_ON = 7,
  MODE_AUTO = 8,
  MODE_MANUAL = 9,
};

// Complete state snapshot passed to the Cute OLED renderer.
struct OledUiState {
  OledPage page = OledPage::FACE;
  Status status = Status::AMAN;
  bool sensor_error = false;

  bool has_prediction = false;
  Status predicted_status = Status::AMAN;
  float confidence = 0.0f;

  float temp = 0.0f;
  float hum = 0.0f;
  float ldr = 0.0f;
  float mq2 = 0.0f;
  float sg = 0.0f;
  float sd = 0.0f;
  float st = 0.0f;
  float sh = 0.0f;
  float sv = 0.0f;
  float wrs = 0.0f;

  int servo_angle = 180;
  bool fan_on = false;
  bool manual_mode = false;
  uint32_t manual_left_s = 0;
  bool alarm_muted = false;
  bool wifi_connected = false;
  bool mqtt_connected = false;
  bool voice_ready = false;
  const char* ip_str = "";
  const char* engine = "edge-ml";

  // Transient button toast (auto-expires when now_ms >= toast_until_ms)
  ToastKind toast = ToastKind::NONE;
  uint32_t toast_until_ms = 0;
};

namespace detail {

// Tiny 7x7 / 6x7 cute pixel icons (MSB-left).
static constexpr uint8_t kIconWifi[6] = {
    0b0111110,
    0b1000001,
    0b0011100,
    0b0100010,
    0b0001000,
    0b0001000,
};

static constexpr uint8_t kIconMute[7] = {
    0b0010001,
    0b0110010,
    0b1110100,
    0b1111000,
    0b0110100,
    0b0010010,
    0b0000001,
};

static constexpr uint8_t kIconDrop[7] = {
    0b00100,
    0b01110,
    0b01110,
    0b11111,
    0b11011,
    0b11111,
    0b01110,
};

static constexpr uint8_t kIconTherm[7] = {
    0b01100,
    0b01010,
    0b01010,
    0b01110,
    0b11111,
    0b11111,
    0b01110,
};

static constexpr uint8_t kIconFanA[7] = {
    0b0011000,
    0b0011000,
    0b1101011,
    0b1111111,
    0b0001011,
    0b0001100,
    0b0001100,
};

static constexpr uint8_t kIconFanB[7] = {
    0b1000010,
    0b1100110,
    0b0111100,
    0b0011000,
    0b0111100,
    0b1100110,
    0b1000010,
};

static constexpr uint8_t kIconSweat[9] = {
    0b00100,
    0b00100,
    0b01110,
    0b01110,
    0b11111,
    0b11011,
    0b11011,
    0b11111,
    0b01110,
};

static constexpr uint8_t kIconHeart[6] = {
    0b0110110,
    0b1111111,
    0b1111111,
    0b0111110,
    0b0011100,
    0b0001000,
};

// Draw a 4-point kawaii sparkle centered at (cx, cy), radius r (2..4).
inline void draw_sparkle(OledCanvas& c, int16_t cx, int16_t cy, int16_t r) {
  if (r <= 1) {
    c.set_pixel(cx, cy, true);
    return;
  }
  c.draw_hline(static_cast<int16_t>(cx - r), cy, static_cast<int16_t>(2 * r + 1), true);
  c.draw_vline(cx, static_cast<int16_t>(cy - r), static_cast<int16_t>(2 * r + 1), true);
  if (r >= 3) {
    c.set_pixel(static_cast<int16_t>(cx - 1), static_cast<int16_t>(cy - 1), true);
    c.set_pixel(static_cast<int16_t>(cx + 1), static_cast<int16_t>(cy - 1), true);
    c.set_pixel(static_cast<int16_t>(cx - 1), static_cast<int16_t>(cy + 1), true);
    c.set_pixel(static_cast<int16_t>(cx + 1), static_cast<int16_t>(cy + 1), true);
  }
}

// Draw cute blush dashes ("///") near cheeks.
inline void draw_blush(OledCanvas& c, int16_t lx, int16_t rx, int16_t y) {
  for (int16_t i = 0; i < 3; ++i) {
    c.draw_line(static_cast<int16_t>(lx + i * 3), static_cast<int16_t>(y + 2),
                static_cast<int16_t>(lx + i * 3 + 1), y, true);
    c.draw_line(static_cast<int16_t>(rx + i * 3), static_cast<int16_t>(y + 2),
                static_cast<int16_t>(rx + i * 3 + 1), y, true);
  }
}

// Draw a happy curved "^" eye (smooth plump arch like EMO / Vector / Dasai Mochi).
inline void draw_happy_eye(OledCanvas& c, int16_t cx, int16_t cy, int16_t w, int16_t h) {
  const int16_t rx = static_cast<int16_t>(w / 2);
  const int16_t ry = static_cast<int16_t>(h / 2);
  // Outer upper arch
  c.fill_ellipse(cx, static_cast<int16_t>(cy + 4), rx, ry, true);
  // Carve inner lower ellipse for uniform ~4px thick smooth crescent
  c.fill_ellipse(cx, static_cast<int16_t>(cy + 9), static_cast<int16_t>(std::max<int16_t>(3, rx - 3)),
                 static_cast<int16_t>(std::max<int16_t>(3, ry - 1)), false);
  // Clean horizontal clip at the arch feet
  c.fill_rect(static_cast<int16_t>(cx - rx - 1), static_cast<int16_t>(cy + 6),
              static_cast<int16_t>(w + 3), static_cast<int16_t>(ry + 6), false);
  // Soft rounded tips
  c.fill_circle(static_cast<int16_t>(cx - rx + 2), static_cast<int16_t>(cy + 5), 2, true);
  c.fill_circle(static_cast<int16_t>(cx + rx - 2), static_cast<int16_t>(cy + 5), 2, true);
}

// Draw a thick X eye for dizzy / coughing BAHAYA state.
inline void draw_x_eye(OledCanvas& c, int16_t cx, int16_t cy, int16_t r) {
  c.draw_thick_line(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r + 1),
                    static_cast<int16_t>(cx + r), static_cast<int16_t>(cy + r - 1), 1, true);
  c.draw_thick_line(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy + r - 1),
                    static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r + 1), 1, true);
}

// Draw a cute "> <" squint eye (dir = +1 for left ">", -1 for right "<").
inline void draw_chevron_eye(OledCanvas& c, int16_t cx, int16_t cy, int16_t w, int16_t h,
                             int8_t dir) {
  const int16_t hw = static_cast<int16_t>(w / 2);
  const int16_t hh = static_cast<int16_t>(h / 2);
  const int16_t tip_x = static_cast<int16_t>(cx + dir * (hw - 2));
  const int16_t back_x = static_cast<int16_t>(cx - dir * (hw - 2));
  c.draw_thick_line(back_x, static_cast<int16_t>(cy - hh), tip_x, cy, 1, true);
  c.draw_thick_line(tip_x, cy, back_x, static_cast<int16_t>(cy + hh), 1, true);
}

// Draw a plump glossy EMO/Mochi rounded-rect eye with optional top/bottom lid carve & glint.
inline void draw_mochi_eye(OledCanvas& c, int16_t cx, int16_t cy, int16_t w, int16_t h,
                           int16_t radius, bool add_glint, int8_t worry_slope = 0,
                           int16_t sleepy_lid = 0, bool happy_cheek = false) {
  if (h <= 3) {
    // Closed blink line with cute rounded ends
    c.fill_round_rect(static_cast<int16_t>(cx - w / 2), static_cast<int16_t>(cy - 1), w, 3, 1,
                      true);
    return;
  }
  const int16_t x = static_cast<int16_t>(cx - w / 2);
  const int16_t y = static_cast<int16_t>(cy - h / 2);
  c.fill_round_rect(x, y, w, h, radius, true);

  // Sleepy heavy top eyelid
  if (sleepy_lid > 0) {
    c.fill_rect(static_cast<int16_t>(x - 1), static_cast<int16_t>(y - 1),
                static_cast<int16_t>(w + 2), sleepy_lid, false);
  }

  // Angled worried eyebrow cutout (slope > 0 drops outer-left, slope < 0 drops outer-right)
  if (worry_slope != 0) {
    const int16_t cut_h = static_cast<int16_t>(std::abs(worry_slope));
    if (worry_slope > 0) {
      c.fill_triangle(static_cast<int16_t>(x - 1), static_cast<int16_t>(y - 1),
                      static_cast<int16_t>(x + w + 1), static_cast<int16_t>(y - 1),
                      static_cast<int16_t>(x - 1), static_cast<int16_t>(y + cut_h), false);
    } else {
      c.fill_triangle(static_cast<int16_t>(x - 1), static_cast<int16_t>(y - 1),
                      static_cast<int16_t>(x + w + 1), static_cast<int16_t>(y - 1),
                      static_cast<int16_t>(x + w + 1), static_cast<int16_t>(y + cut_h), false);
    }
  }

  // Gentle soft cheek lift on bottom of eye when smiling warmly
  if (happy_cheek && h >= 18) {
    c.fill_ellipse(cx, static_cast<int16_t>(y + h + 8), static_cast<int16_t>(w / 2 - 4), 7, false);
  }

  // Crisp kawaii glossy sparkle cutout in upper-right makes eyes look alive!
  if (add_glint && h >= 12 && sleepy_lid < h / 2) {
    const int16_t gx = static_cast<int16_t>(x + w - 7);
    const int16_t gy = static_cast<int16_t>(y + 5 + sleepy_lid / 2);
    c.fill_circle(gx, gy, 2, false);
    c.set_pixel(static_cast<int16_t>(gx - 3), static_cast<int16_t>(gy + 3), false);
  }
}

// Cute tiny ":3" / "u" / "w" / "~" / "O" mouths centered at (cx, y).
inline void draw_cute_smile_mouth(OledCanvas& c, int16_t cx, int16_t y, bool cat_w = true) {
  if (cat_w) {
    // Adorable ":3" / cat-w mouth (width ~11px)
    c.draw_line(static_cast<int16_t>(cx - 5), y, static_cast<int16_t>(cx - 3),
                static_cast<int16_t>(y + 2), true);
    c.draw_line(static_cast<int16_t>(cx - 3), static_cast<int16_t>(y + 2), cx, y, true);
    c.draw_line(cx, y, static_cast<int16_t>(cx + 3), static_cast<int16_t>(y + 2), true);
    c.draw_line(static_cast<int16_t>(cx + 3), static_cast<int16_t>(y + 2),
                static_cast<int16_t>(cx + 5), y, true);
  } else {
    // Open happy 'D' smile
    c.fill_ellipse(cx, static_cast<int16_t>(y + 1), 6, 4, true);
    c.fill_rect(static_cast<int16_t>(cx - 7), static_cast<int16_t>(y - 4), 15, 5, false);
    c.draw_hline(static_cast<int16_t>(cx - 5), static_cast<int16_t>(y + 1), 11, true);
  }
}

inline void draw_worried_mouth(OledCanvas& c, int16_t cx, int16_t y) {
  // Cute tiny wavy "~" worried mouth
  static constexpr int8_t kWave[11] = {1, 0, 0, 1, 2, 2, 1, 0, 0, 1, 2};
  for (int16_t i = 0; i < 11; ++i) {
    c.set_pixel(static_cast<int16_t>(cx - 5 + i), static_cast<int16_t>(y + kWave[i]), true);
    c.set_pixel(static_cast<int16_t>(cx - 5 + i), static_cast<int16_t>(y + kWave[i] + 1), true);
  }
}

inline void draw_talking_mouth(OledCanvas& c, int16_t cx, int16_t y, uint8_t openness) {
  // openness: 0..4
  if (openness == 0) {
    draw_cute_smile_mouth(c, cx, y, true);
    return;
  }
  const int16_t w = static_cast<int16_t>(8 + openness * 2);
  const int16_t h = static_cast<int16_t>(3 + openness * 2);
  c.fill_round_rect(static_cast<int16_t>(cx - w / 2), static_cast<int16_t>(y - 1), w, h,
                    static_cast<int16_t>(h / 2), true);
  if (openness >= 2) {
    c.fill_round_rect(static_cast<int16_t>(cx - w / 2 + 2), static_cast<int16_t>(y + 1),
                      static_cast<int16_t>(w - 4), static_cast<int16_t>(h - 3), 1, false);
  }
}

// Draw page indicator dots in top-right corner (4 dots for 4 pages).
inline void draw_page_dots(OledCanvas& c, OledPage page) {
  const uint8_t cur = static_cast<uint8_t>(page);
  const int16_t start_x = 104;
  for (uint8_t i = 0; i < static_cast<uint8_t>(OledPage::COUNT); ++i) {
    const int16_t x = static_cast<int16_t>(start_x + i * 6);
    if (i == cur) {
      c.fill_round_rect(x, 2, 4, 4, 1, true);
    } else {
      c.draw_rect(x, 2, 3, 3, true);
    }
  }
}

// Draw a crisp rounded progress bar.
inline void draw_progress_bar(OledCanvas& c, int16_t x, int16_t y, int16_t w, int16_t h,
                              float frac) {
  frac = clampf(frac, 0.0f, 1.0f);
  c.draw_round_rect(x, y, w, h, static_cast<int16_t>(h / 2), true);
  const int16_t inner_w = static_cast<int16_t>((w - 4) * frac);
  if (inner_w > 0) {
    c.fill_round_rect(static_cast<int16_t>(x + 2), static_cast<int16_t>(y + 2), inner_w,
                      static_cast<int16_t>(h - 4), static_cast<int16_t>((h - 4) / 2), true);
  }
}

}  // namespace detail

// Pure deterministic-time + stateful Cute OLED Renderer for Airami v3.
class CuteOledRenderer {
 public:
  // ---- Special lifecycle & interactive screens ----

  // Boot wake-up animation: progress in [0.0, 1.0].
  void render_boot_wakeup(OledCanvas& c, float progress) const {
    c.clear();
    progress = clampf(progress, 0.0f, 1.0f);
    const int16_t cy = 28;
    const int16_t lx = 41;
    const int16_t rx = 87;

    if (progress < 0.25f) {
      // Cozy closed eyes
      detail::draw_mochi_eye(c, lx, cy, 24, 2, 1, false);
      detail::draw_mochi_eye(c, rx, cy, 24, 2, 1, false);
      c.draw_text_centered(64, 52, "z z Z", true, 1);
    } else if (progress < 0.50f) {
      // Sleepy half-open blink
      const float t = (progress - 0.25f) / 0.25f;
      const int16_t h = static_cast<int16_t>(4 + t * 14.0f);
      detail::draw_mochi_eye(c, lx, cy, 25, h, 6, true, 0, static_cast<int16_t>(h / 3));
      detail::draw_mochi_eye(c, rx, cy, 25, h, 6, true, 0, static_cast<int16_t>(h / 3));
      c.draw_text_centered(64, 52, "AIRAMI", true, 1);
    } else if (progress < 0.72f) {
      // Wide curious awake eyes!
      detail::draw_mochi_eye(c, lx, cy, 26, 22, 8, true);
      detail::draw_mochi_eye(c, rx, cy, 26, 22, 8, true);
      detail::draw_cute_smile_mouth(c, 64, 43, true);
      c.draw_text_centered(64, 54, "AIRAMI v3", true, 1);
    } else {
      // Super happy ^ ^ greeting with sparkles!
      detail::draw_happy_eye(c, lx, cy, 26, 18);
      detail::draw_happy_eye(c, rx, cy, 26, 18);
      detail::draw_blush(c, 16, 104, 38);
      detail::draw_cute_smile_mouth(c, 64, 42, false);
      detail::draw_sparkle(c, 18, 16, 3);
      detail::draw_sparkle(c, 110, 15, 3);
      detail::draw_sparkle(c, 64, 11, 2);
      c.draw_text_centered(64, 54, "Hi! AIRAMI v3", true, 1);
    }
  }

  // Animated WiFi connecting screen.
  void render_wifi_connecting(OledCanvas& c, uint32_t now_ms) const {
    c.clear();
    const uint32_t phase = (now_ms / 220U) % 4U;

    // Pulsing WiFi arcs at top-center
    c.fill_circle(64, 12, 1, true);
    if (phase >= 1) {
      c.draw_circle(64, 12, 4, true);
      c.fill_rect(58, 12, 13, 6, false);
      c.fill_circle(64, 12, 1, true);
    }
    if (phase >= 2) {
      c.draw_circle(64, 12, 7, true);
      c.fill_rect(55, 12, 19, 9, false);
      c.fill_circle(64, 12, 1, true);
    }

    // Curious eyes looking gently up at the WiFi icon
    const int16_t look_x = static_cast<int16_t>((phase == 1) ? -3 : (phase == 3 ? 3 : 0));
    const bool blink = ((now_ms / 100U) % 35U) == 0U;
    detail::draw_mochi_eye(c, static_cast<int16_t>(42 + look_x), 33, 24, blink ? 2 : 19, 7, true);
    detail::draw_mochi_eye(c, static_cast<int16_t>(86 + look_x), 33, 24, blink ? 2 : 19, 7, true);
    detail::draw_cute_smile_mouth(c, 64, 44, true);

    char msg[24];
    std::snprintf(msg, sizeof(msg), "WiFi%.*s", static_cast<int>(phase), "...");
    c.draw_text_centered(64, 55, msg, true, 1);
  }

  // Cozy animated MQ-2 heater warmup screen.
  void render_warmup(OledCanvas& c, int remaining_s, int total_s, uint32_t now_ms) const {
    c.clear();
    const float frac =
        (total_s > 0) ? clampf(1.0f - static_cast<float>(remaining_s) / static_cast<float>(total_s),
                               0.0f, 1.0f)
                      : 1.0f;

    // Top tiny header
    char hdr[24];
    std::snprintf(hdr, sizeof(hdr), "Warmup MQ-2  %ds", remaining_s);
    c.draw_text_centered(64, 1, hdr, true, 1);

    // Cozy sleepy blinking eyes
    const int16_t bob = static_cast<int16_t>(((now_ms / 500U) % 2U) == 0 ? 0 : 1);
    const bool slow_blink = ((now_ms / 180U) % 16U) == 0U;
    const int16_t h = slow_blink ? 2 : 17;
    detail::draw_mochi_eye(c, 42, static_cast<int16_t>(28 + bob), 24, h, 7, true, 0,
                           slow_blink ? 0 : 6);
    detail::draw_mochi_eye(c, 86, static_cast<int16_t>(28 + bob), 24, h, 7, true, 0,
                           slow_blink ? 0 : 6);
    detail::draw_blush(c, 16, 104, static_cast<int16_t>(37 + bob));

    // Tiny cozy mouth ("o" yawn or calm "u")
    if (((now_ms / 1200U) % 4U) == 0U) {
      c.draw_circle(64, static_cast<int16_t>(39 + bob), 3, true);
    } else {
      detail::draw_cute_smile_mouth(c, 64, static_cast<int16_t>(38 + bob), true);
    }

    // Floating sleepy "z Z" in top-right
    const int16_t z_rise = static_cast<int16_t>((now_ms / 250U) % 6U);
    c.draw_text(106, static_cast<int16_t>(22 - z_rise), "z", true, 1);
    c.draw_text(114, static_cast<int16_t>(16 - (z_rise / 2)), "Z", true, 1);

    // Cozy rounded progress bar at bottom
    detail::draw_progress_bar(c, 14, 51, 100, 9, frac);
  }

  // Curious sniffing baseline calibration screen.
  void render_calibrating(OledCanvas& c, float progress, uint32_t now_ms) const {
    c.clear();
    c.draw_text_centered(64, 1, "Sniffing clean air", true, 1);

    const uint32_t step = (now_ms / 200U) % 4U;
    const int16_t dx = (step == 0) ? -5 : ((step == 2) ? 5 : 0);
    // Asymmetric curious eyes (one slightly taller)
    detail::draw_mochi_eye(c, static_cast<int16_t>(42 + dx), 28, 23, 19, 7, true);
    detail::draw_mochi_eye(c, static_cast<int16_t>(86 + dx), 28, 23, 16, 6, true);

    // Animated little air-sniff waves near center mouth
    const int16_t w_off = static_cast<int16_t>(step % 2U);
    c.draw_line(static_cast<int16_t>(57 - w_off), 40, static_cast<int16_t>(61 - w_off), 38, true);
    c.draw_line(static_cast<int16_t>(71 + w_off), 40, static_cast<int16_t>(67 + w_off), 38, true);
    c.draw_hline(62, 41, 5, true);

    detail::draw_progress_bar(c, 14, 51, 100, 9, progress);
  }

  // Expressive Voice AI screen (connecting / listening / thinking / speaking / notice).
  // audio_level is normalized 0..100 from live mic/speaker RMS.
  void render_voice(OledCanvas& c, VoiceVisualState state, uint8_t audio_level,
                    const char* title, const char* subtitle, uint32_t now_ms) const {
    c.clear();
    if (title != nullptr && title[0] != '\0') {
      c.draw_text_centered(64, 1, title, true, 1);
    }

    const int16_t cy = 28;
    const int16_t lx = 43;
    const int16_t rx = 85;
    const uint32_t tick = now_ms / 120U;

    switch (state) {
      case VoiceVisualState::CONNECTING: {
        const int16_t bob = static_cast<int16_t>((tick % 2U) == 0 ? 0 : -1);
        detail::draw_mochi_eye(c, lx, static_cast<int16_t>(cy + bob), 23, 20, 7, true);
        detail::draw_mochi_eye(c, rx, static_cast<int16_t>(cy + bob), 23, 20, 7, true);
        // Bouncing dots
        for (int16_t i = 0; i < 3; ++i) {
          const int16_t dy = ((tick % 3U) == static_cast<uint32_t>(i)) ? -2 : 0;
          c.fill_circle(static_cast<int16_t>(56 + i * 8), static_cast<int16_t>(44 + dy), 2, true);
        }
        break;
      }

      case VoiceVisualState::LISTENING: {
        // Big attentive raised eyes + live symmetrical soundwave equalizer bars!
        const int16_t perk = static_cast<int16_t>(audio_level > 35 ? -2 : 0);
        detail::draw_mochi_eye(c, lx, static_cast<int16_t>(cy - 1 + perk), 24, 21, 8, true);
        detail::draw_mochi_eye(c, rx, static_cast<int16_t>(cy - 1 + perk), 24, 21, 8, true);
        detail::draw_cute_smile_mouth(c, 64, 43, true);

        // Live equalizer bars on left & right sides reacting to mic audio_level
        const int16_t amp = static_cast<int16_t>(std::min<uint8_t>(100, audio_level));
        for (int16_t b = 0; b < 3; ++b) {
          const int16_t wave = static_cast<int16_t>(((tick + static_cast<uint32_t>(b) * 2U) % 4U));
          int16_t bar_h = static_cast<int16_t>(4 + (amp * (3 - b)) / 14 + wave * 2);
          bar_h = std::max<int16_t>(4, std::min<int16_t>(22, bar_h));
          const int16_t by = static_cast<int16_t>(cy - bar_h / 2);
          c.fill_round_rect(static_cast<int16_t>(6 + b * 6), by, 3, bar_h, 1, true);
          c.fill_round_rect(static_cast<int16_t>(119 - b * 6), by, 3, bar_h, 1, true);
        }
        break;
      }

      case VoiceVisualState::THINKING: {
        // Curious glancing eyes (asymmetric!) + always-visible animated thought bubbles
        const int16_t gx = static_cast<int16_t>(((tick / 3U) % 2U) == 0 ? 3 : -3);
        detail::draw_mochi_eye(c, static_cast<int16_t>(lx + gx), static_cast<int16_t>(cy - 2), 23,
                               19, 8, true);
        detail::draw_mochi_eye(c, static_cast<int16_t>(rx + gx), static_cast<int16_t>(cy - 1), 21,
                               15, 6, true);
        // Cute thoughtful 'o' mouth off-center slightly
        c.draw_circle(67, 43, 2, true);
        // Animated thought bubbles rising on right (at least 1 always visible!)
        const uint32_t p = (tick % 3U) + 1U;
        c.fill_circle(106, 36, 1, true);
        if (p >= 2) c.draw_circle(111, 29, 2, true);
        if (p >= 3) c.draw_circle(117, 20, 4, true);
        break;
      }

      case VoiceVisualState::SPEAKING: {
        // Warm happy eyes + live audio-synced talking mouth + speech ripples!
        const bool happy_squint = (audio_level > 65);
        if (happy_squint) {
          detail::draw_happy_eye(c, lx, static_cast<int16_t>(cy - 1), 24, 16);
          detail::draw_happy_eye(c, rx, static_cast<int16_t>(cy - 1), 24, 16);
        } else {
          detail::draw_mochi_eye(c, lx, static_cast<int16_t>(cy - 1), 24, 19, 7, true, 0, 0, true);
          detail::draw_mochi_eye(c, rx, static_cast<int16_t>(cy - 1), 24, 19, 7, true, 0, 0, true);
        }
        detail::draw_blush(c, 16, 104, 35);

        // Mouth openness follows live speaker amplitude (fallback smooth cadence if low)
        uint8_t open = static_cast<uint8_t>((audio_level + 12U) / 22U);
        if (open > 4) open = 4;
        if (audio_level == 0) {
          open = static_cast<uint8_t>((tick % 3U) + 1U);
        }
        detail::draw_talking_mouth(c, 64, 41, open);

        // Tiny animated voice wave arcs on cheeks when speaking
        if ((tick % 2U) == 0U && open >= 2) {
          c.draw_line(11, 24, 8, 28, true);
          c.draw_line(8, 28, 11, 32, true);
          c.draw_line(117, 24, 120, 28, true);
          c.draw_line(120, 28, 117, 32, true);
        }
        break;
      }

      case VoiceVisualState::NOTICE:
      case VoiceVisualState::IDLE:
      default: {
        // Cute sheepish "> <" face for notice/errors
        detail::draw_chevron_eye(c, lx, cy, 18, 14, +1);
        detail::draw_chevron_eye(c, rx, cy, 18, 14, -1);
        detail::draw_worried_mouth(c, 64, 42);
        break;
      }
    }

    if (subtitle != nullptr && subtitle[0] != '\0') {
      c.draw_text_centered(64, 55, subtitle, true, 1);
    }
  }

  // ---- Main live UI renderer (dispatches Toast or active Page 1..4) ----

  void render(OledCanvas& c, const OledUiState& s, uint32_t now_ms) const {
    c.clear();
    if (s.toast != ToastKind::NONE && static_cast<int32_t>(s.toast_until_ms - now_ms) > 0) {
      render_toast(c, s.toast, now_ms);
      return;
    }

    switch (s.page) {
      case OledPage::FACE:
        render_face_page(c, s, now_ms);
        break;
      case OledPage::MAIN:
        render_summary_page(c, s, now_ms);
        break;
      case OledPage::SCORES:
        render_scores_page(c, s);
        break;
      case OledPage::CONTROLS:
      default:
        render_controls_page(c, s);
        break;
    }
  }

  // ---- Individual page renderers ----

  void render_face_page(OledCanvas& c, const OledUiState& s, uint32_t now_ms) const {
    // 1) Micro status header (y = 0..10) — sits cleanly in yellow band on dual-color OLEDs!
    char badge[10];
    if (s.sensor_error) {
      std::snprintf(badge, sizeof(badge), "ERR!");
    } else if (s.status == Status::AMAN) {
      std::snprintf(badge, sizeof(badge), "AMAN");
    } else if (s.status == Status::BERESIKO) {
      std::snprintf(badge, sizeof(badge), "RISK");
    } else {
      std::snprintf(badge, sizeof(badge), "DANGER");
    }

    const int16_t badge_w = static_cast<int16_t>(OledCanvas::text_width(badge) + 6);
    c.fill_round_rect(1, 0, badge_w, 9, 2, true);
    c.draw_text(4, 1, badge, false, 1);

    // Compact live Temp + RH in center of top bar
    char env[18];
    std::snprintf(env, sizeof(env), "%.1fC %.0f%%", static_cast<double>(s.temp),
                  static_cast<double>(s.hum));
    c.draw_text(static_cast<int16_t>(badge_w + 5), 1, env, true, 1);

    // Tiny status icons on top-right: Fan, Mute, MQTT/WiFi
    int16_t icon_x = 120;
    if (s.mqtt_connected) {
      c.draw_icon(icon_x, 1, detail::kIconWifi, 7, 6, true);
    } else {
      // Hollow tiny dot when offline
      c.draw_circle(static_cast<int16_t>(icon_x + 3), 4, 2, true);
    }
    icon_x = static_cast<int16_t>(icon_x - 10);

    if (s.alarm_muted) {
      c.draw_icon(icon_x, 1, detail::kIconMute, 7, 7, true);
      icon_x = static_cast<int16_t>(icon_x - 10);
    }
    if (s.fan_on) {
      const bool spin = ((now_ms / 130U) % 2U) == 0U;
      c.draw_icon(icon_x, 1, spin ? detail::kIconFanA : detail::kIconFanB, 7, 7, true);
    }

    // 2) Expressive Animated Robot Face (y = 12..63)
    const int16_t base_cy = 35;
    const int16_t base_lx = 41;
    const int16_t base_rx = 87;

    if (s.sensor_error) {
      // Dizzy X-X eyes + "?"
      const int16_t jx = static_cast<int16_t>(((now_ms / 160U) % 2U) == 0 ? -1 : 1);
      detail::draw_x_eye(c, static_cast<int16_t>(base_lx + jx), base_cy, 8);
      detail::draw_x_eye(c, static_cast<int16_t>(base_rx + jx), base_cy, 8);
      detail::draw_worried_mouth(c, 64, 52);
      c.draw_text(112, 16, "?", true, 2);
      return;
    }

    if (s.status == Status::AMAN) {
      render_aman_face(c, s, base_lx, base_rx, base_cy, now_ms);
    } else if (s.status == Status::BERESIKO) {
      render_beresiko_face(c, base_lx, base_rx, base_cy, now_ms);
    } else {
      render_bahaya_face(c, s.alarm_muted, base_lx, base_rx, base_cy, now_ms);
    }
  }

  void render_summary_page(OledCanvas& c, const OledUiState& s, uint32_t now_ms) const {
    // Top bar: inverted status pill + page dots
    char hdr[18];
    if (s.has_prediction) {
      std::snprintf(hdr, sizeof(hdr), "%s %.0f%%", status_name(s.predicted_status),
                    static_cast<double>(s.confidence * 100.0f));
    } else {
      std::snprintf(hdr, sizeof(hdr), "WRS %s", status_name(s.status));
    }
    const int16_t pill_w = static_cast<int16_t>(std::min<int16_t>(98, OledCanvas::text_width(hdr) + 6));
    c.fill_round_rect(1, 0, pill_w, 9, 2, true);
    c.draw_text(4, 1, hdr, false, 1);
    detail::draw_page_dots(c, OledPage::MAIN);

    // Big crisp 2x temperature readout on left
    c.draw_icon(2, 15, detail::kIconTherm, 5, 7, true);
    char t_buf[12];
    std::snprintf(t_buf, sizeof(t_buf), "%.1f", static_cast<double>(s.temp));
    c.draw_text(10, 14, t_buf, true, 2);
    const int16_t deg_x = static_cast<int16_t>(10 + OledCanvas::text_width(t_buf, 2) + 2);
    c.draw_circle(deg_x, 16, 1, true);
    c.draw_text(static_cast<int16_t>(deg_x + 3), 14, "C", true, 1);

    // Humidity card on right
    c.draw_round_rect(82, 13, 44, 17, 4, true);
    c.draw_icon(86, 18, detail::kIconDrop, 5, 7, true);
    char rh_buf[10];
    std::snprintf(rh_buf, sizeof(rh_buf), "%.0f%%", static_cast<double>(s.hum));
    c.draw_text(94, 18, rh_buf, true, 1);

    // WRS + Gas rounded progress bar
    char wrs_buf[20];
    std::snprintf(wrs_buf, sizeof(wrs_buf), "WRS:%2.0f  SG:%2.0f", static_cast<double>(s.wrs),
                  static_cast<double>(s.sg));
    c.draw_text(2, 34, wrs_buf, true, 1);
    detail::draw_progress_bar(c, 2, 43, 124, 7, s.wrs / 100.0f);

    // Bottom icon bar: Vent, Fan, Mode, MQTT
    char bot[24];
    std::snprintf(bot, sizeof(bot), "V:%3d", s.servo_angle);
    c.draw_text(2, 55, bot, true, 1);

    const bool spin_alt = s.fan_on && (((now_ms / 140U) % 2U) != 0U);
    c.draw_icon(35, 55, spin_alt ? detail::kIconFanB : detail::kIconFanA, 7, 7, true);
    c.draw_text(44, 55, s.fan_on ? "ON " : "OFF", true, 1);

    c.draw_text(67, 55, s.manual_mode ? "MAN" : "AUT", true, 1);
    if (s.alarm_muted) {
      c.draw_text(92, 55, "MUTE", true, 1);
    } else {
      c.draw_text(92, 55, s.mqtt_connected ? "MQ:OK" : "MQ:--", true, 1);
    }
  }

  void render_scores_page(OledCanvas& c, const OledUiState& s) const {
    c.fill_round_rect(1, 0, 48, 9, 2, true);
    c.draw_text(4, 1, "SENSORS", false, 1);
    detail::draw_page_dots(c, OledPage::SCORES);

    // 5 feature bars (SG, SD, ST, SH, SV) in crisp 2-column layout: LABEL [bar] VAL
    auto draw_mini_bar = [&](int16_t x, int16_t y, const char* label, float val) {
      c.draw_text(x, y, label, true, 1);
      detail::draw_progress_bar(c, static_cast<int16_t>(x + 14), static_cast<int16_t>(y + 1), 30, 6,
                                val / 100.0f);
      char vbuf[6];
      std::snprintf(vbuf, sizeof(vbuf), "%2.0f", static_cast<double>(val));
      c.draw_text(static_cast<int16_t>(x + 47), y, vbuf, true, 1);
    };

    draw_mini_bar(2, 13, "SG", s.sg);
    draw_mini_bar(66, 13, "SD", s.sd);
    draw_mini_bar(2, 24, "ST", s.st);
    draw_mini_bar(66, 24, "SH", s.sh);
    draw_mini_bar(2, 35, "SV", s.sv);

    // WRS summary box on right of row 3
    char wrs_buf[12];
    std::snprintf(wrs_buf, sizeof(wrs_buf), "WRS:%2.0f", static_cast<double>(s.wrs));
    c.draw_round_rect(66, 34, 60, 10, 2, true);
    c.draw_text(71, 36, wrs_buf, true, 1);

    // Raw ADC + engine footer
    char raw_buf[24];
    std::snprintf(raw_buf, sizeof(raw_buf), "MQ2:%.0f LDR:%.0f", static_cast<double>(s.mq2),
                  static_cast<double>(s.ldr));
    c.draw_text(2, 47, raw_buf, true, 1);

    char eng_buf[24];
    std::snprintf(eng_buf, sizeof(eng_buf), "AI:%s", s.engine ? s.engine : "wrs");
    c.draw_text(2, 56, eng_buf, true, 1);
  }

  void render_controls_page(OledCanvas& c, const OledUiState& s) const {
    c.fill_round_rect(1, 0, 54, 9, 2, true);
    c.draw_text(4, 1, "CONTROLS", false, 1);
    detail::draw_page_dots(c, OledPage::CONTROLS);

    char row[24];
    if (s.manual_mode) {
      std::snprintf(row, sizeof(row), "MANUAL (%lus) %s",
                    static_cast<unsigned long>(s.manual_left_s),
                    s.alarm_muted ? "MUTE" : "");
    } else {
      std::snprintf(row, sizeof(row), "AUTO  Alarm:%s", s.alarm_muted ? "MUTE" : "ON");
    }
    c.draw_text(2, 12, row, true, 1);

    if (s.wifi_connected && s.ip_str != nullptr && s.ip_str[0] != '\0') {
      std::snprintf(row, sizeof(row), "IP:%s", s.ip_str);
    } else {
      std::snprintf(row, sizeof(row), "WiFi:Offline");
    }
    c.draw_text(2, 21, row, true, 1);

    std::snprintf(row, sizeof(row), "Voice:%s  V:%d", s.voice_ready ? "READY" : "OFF",
                  s.servo_angle);
    c.draw_text(2, 30, row, true, 1);

    // Mini 3x2 keypad map with tiny inverted keycap badges matching the lid!
    const char* labels[6] = {"AI", "MUTE", "MODE", "PAGE", "VENT", "FAN"};
    for (int16_t r = 0; r < 3; ++r) {
      for (int16_t col = 0; col < 2; ++col) {
        const int idx = r * 2 + col;
        const int16_t bx = static_cast<int16_t>(2 + col * 64);
        const int16_t by = static_cast<int16_t>(40 + r * 8);
        c.fill_round_rect(bx, by, 9, 7, 1, true);
        char num[2] = {static_cast<char>('1' + idx), '\0'};
        c.draw_text(static_cast<int16_t>(bx + 2), by, num, false, 1);
        c.draw_text(static_cast<int16_t>(bx + 12), by, labels[idx], true, 1);
      }
    }
  }

  void render_toast(OledCanvas& c, ToastKind toast, uint32_t now_ms) const {
    // Cute rounded card frame with expressive mini eyes / animated icon
    c.draw_round_rect(4, 4, 120, 56, 8, true);
    const bool flip = ((now_ms / 130U) % 2U) == 0U;

    switch (toast) {
      case ToastKind::FAN_ON: {
        // Big animated spinning fan + happy eyes!
        const int16_t cx = 64, cy = 26;
        c.draw_circle(cx, cy, 13, true);
        if (flip) {
          c.fill_ellipse(cx, static_cast<int16_t>(cy - 6), 3, 5, true);
          c.fill_ellipse(cx, static_cast<int16_t>(cy + 6), 3, 5, true);
          c.fill_ellipse(static_cast<int16_t>(cx - 6), cy, 5, 3, true);
          c.fill_ellipse(static_cast<int16_t>(cx + 6), cy, 5, 3, true);
        } else {
          c.draw_thick_line(static_cast<int16_t>(cx - 7), static_cast<int16_t>(cy - 7),
                            static_cast<int16_t>(cx + 7), static_cast<int16_t>(cy + 7), 2, true);
          c.draw_thick_line(static_cast<int16_t>(cx - 7), static_cast<int16_t>(cy + 7),
                            static_cast<int16_t>(cx + 7), static_cast<int16_t>(cy - 7), 2, true);
        }
        c.fill_circle(cx, cy, 3, false);
        c.draw_circle(cx, cy, 2, true);
        detail::draw_sparkle(c, 28, 22, 2);
        detail::draw_sparkle(c, 100, 22, 2);
        c.draw_text_centered(64, 46, "FAN ON!", true, 1);
        break;
      }

      case ToastKind::FAN_OFF: {
        detail::draw_mochi_eye(c, 46, 26, 18, 3, 1, false);
        detail::draw_mochi_eye(c, 82, 26, 18, 3, 1, false);
        detail::draw_cute_smile_mouth(c, 64, 34, true);
        c.draw_text_centered(64, 46, "FAN OFF", true, 1);
        break;
      }

      case ToastKind::VENT_OPEN:
      case ToastKind::VENT_HALF:
      case ToastKind::VENT_CLOSED: {
        // Visual vent window with animated blue/white sliding door
        c.draw_round_rect(26, 15, 76, 20, 4, true);
        if (toast == ToastKind::VENT_OPEN) {
          // Open air arrows flowing cleanly
          const int16_t off = flip ? 0 : 2;
          for (int16_t x = 38; x <= 90; x += 17) {
            c.draw_vline(x, static_cast<int16_t>(19 + off), 10, true);
            c.set_pixel(static_cast<int16_t>(x - 1), static_cast<int16_t>(20 + off), true);
            c.set_pixel(static_cast<int16_t>(x + 1), static_cast<int16_t>(20 + off), true);
          }
          c.draw_text_centered(64, 45, "VENT OPEN 180", true, 1);
        } else if (toast == ToastKind::VENT_HALF) {
          c.fill_round_rect(28, 17, 36, 16, 2, true);
          c.draw_text_centered(64, 45, "VENT HALF 90", true, 1);
        } else {
          c.fill_round_rect(28, 17, 72, 16, 2, true);
          c.draw_text_centered(64, 45, "VENT SEALED 0", true, 1);
        }
        break;
      }

      case ToastKind::ALARM_MUTED: {
        // Cute shushing wink!
        detail::draw_mochi_eye(c, 46, 25, 18, 14, 5, true);
        detail::draw_happy_eye(c, 82, 26, 18, 12);
        c.draw_icon(98, 14, detail::kIconMute, 7, 7, true);
        detail::draw_cute_smile_mouth(c, 64, 36, true);
        c.draw_text_centered(64, 47, "ALARM MUTED", true, 1);
        break;
      }

      case ToastKind::ALARM_ON: {
        detail::draw_mochi_eye(c, 46, 25, 20, 17, 6, true);
        detail::draw_mochi_eye(c, 82, 25, 20, 17, 6, true);
        if (flip) {
          c.draw_text(18, 18, "!", true, 2);
          c.draw_text(102, 18, "!", true, 2);
        }
        c.draw_text_centered(64, 47, "ALARM ACTIVE", true, 1);
        break;
      }

      case ToastKind::MODE_AUTO: {
        detail::draw_happy_eye(c, 46, 26, 20, 14);
        detail::draw_happy_eye(c, 82, 26, 20, 14);
        detail::draw_sparkle(c, 22, 20, 3);
        detail::draw_sparkle(c, 106, 20, 3);
        detail::draw_cute_smile_mouth(c, 64, 36, true);
        c.draw_text_centered(64, 47, "AUTO MODE", true, 1);
        break;
      }

      case ToastKind::MODE_MANUAL: {
        detail::draw_mochi_eye(c, 46, 25, 19, 16, 6, true);
        detail::draw_mochi_eye(c, 82, 25, 19, 14, 5, true);
        detail::draw_cute_smile_mouth(c, 64, 36, true);
        c.draw_text_centered(64, 47, "MANUAL (5m)", true, 1);
        break;
      }

      case ToastKind::NONE:
      default:
        break;
    }
  }

 private:
  void render_aman_face(OledCanvas& c, const OledUiState& s, int16_t base_lx, int16_t base_rx,
                        int16_t base_cy, uint32_t now_ms) const {
    // 12-second repeating life cycle full of personality:
    //   0.0 - 3.6s : Calm cute idle looking center -> right -> center, with natural blink
    //   3.6 - 5.2s : Super Happy ^ ^ smile with twinkling sparkles & blush!
    //   5.2 - 8.6s : Curious glance left & up, gentle bounce, natural double-blink
    //   8.6 - 9.4s : Playful wink ;) with tiny heart/sparkle!
    //   9.4 -12.0s : Warm content smile back to center
    const uint32_t cycle_ms = now_ms % 12000U;
    const int16_t bob = static_cast<int16_t>(((now_ms / 600U) % 2U) == 0 ? 0 : 1);

    // Special Joy phase (^ ^ with sparkles!)
    if (cycle_ms >= 3600U && cycle_ms < 5200U) {
      const int16_t hop = static_cast<int16_t>(((now_ms / 240U) % 2U) == 0 ? -1 : 1);
      detail::draw_happy_eye(c, base_lx, static_cast<int16_t>(base_cy + hop), 26, 18);
      detail::draw_happy_eye(c, base_rx, static_cast<int16_t>(base_cy + hop), 26, 18);
      detail::draw_blush(c, 13, 107, static_cast<int16_t>(base_cy + 10 + hop));
      detail::draw_cute_smile_mouth(c, 64, static_cast<int16_t>(base_cy + 15 + hop), false);

      const int16_t sr = static_cast<int16_t>(((now_ms / 200U) % 2U) == 0 ? 3 : 2);
      detail::draw_sparkle(c, 16, 20, sr);
      detail::draw_sparkle(c, 112, 22, static_cast<int16_t>(5 - sr));
      return;
    }

    // Playful Wink phase!
    if (cycle_ms >= 8600U && cycle_ms < 9450U) {
      detail::draw_mochi_eye(c, base_lx, static_cast<int16_t>(base_cy + bob), 26, 22, 8, true, 0, 0,
                             true);
      detail::draw_happy_eye(c, base_rx, static_cast<int16_t>(base_cy + 2 + bob), 24, 15);
      detail::draw_blush(c, 13, 107, static_cast<int16_t>(base_cy + 11 + bob));
      detail::draw_cute_smile_mouth(c, 64, static_cast<int16_t>(base_cy + 15 + bob), true);
      c.draw_icon(106, 17, detail::kIconHeart, 7, 6, true);
      return;
    }

    // Smooth glancing trajectory
    int16_t dx = 0;
    int16_t dy = bob;
    if (cycle_ms >= 1400U && cycle_ms < 2800U) {
      dx = 6;
      dy = static_cast<int16_t>(bob - 1);
    } else if (cycle_ms >= 5800U && cycle_ms < 7400U) {
      dx = -6;
      dy = static_cast<int16_t>(bob - 1);
    } else if (cycle_ms >= 7400U && cycle_ms < 8200U) {
      dx = -3;
      dy = static_cast<int16_t>(bob - 2);
    }

    // Natural blinks (single blink at 1.0s, crisp double-blink around 6.4s)
    int16_t eye_h = 22;
    auto apply_blink = [&](uint32_t start_ms) {
      if (cycle_ms >= start_ms && cycle_ms < start_ms + 240U) {
        const uint32_t dt = cycle_ms - start_ms;
        if (dt < 70U || dt >= 170U) {
          eye_h = 10;
        } else {
          eye_h = 2;
        }
      }
    };
    apply_blink(950U);
    apply_blink(5450U);
    apply_blink(5800U);
    apply_blink(10600U);

    // Subtle EMO/Vector 3D head-turn perspective (eye on side we look toward is slightly taller)
    const int16_t lh = static_cast<int16_t>(
        eye_h > 4 ? std::max<int16_t>(14, eye_h + (dx < 0 ? 1 : (dx > 0 ? -1 : 0))) : eye_h);
    const int16_t rh = static_cast<int16_t>(
        eye_h > 4 ? std::max<int16_t>(14, eye_h + (dx > 0 ? 1 : (dx < 0 ? -1 : 0))) : eye_h);

    detail::draw_mochi_eye(c, static_cast<int16_t>(base_lx + dx), static_cast<int16_t>(base_cy + dy),
                           26, lh, 8, true, 0, 0, eye_h >= 20);
    detail::draw_mochi_eye(c, static_cast<int16_t>(base_rx + dx), static_cast<int16_t>(base_cy + dy),
                           26, rh, 8, true, 0, 0, eye_h >= 20);

    // Rosy blush + cat ":3" mouth
    detail::draw_blush(c, static_cast<int16_t>(13 + dx / 2), static_cast<int16_t>(107 + dx / 2),
                       static_cast<int16_t>(base_cy + 11 + dy));
    detail::draw_cute_smile_mouth(c, static_cast<int16_t>(64 + dx / 2),
                                  static_cast<int16_t>(base_cy + 15 + dy), true);

    // If fan is manually ON during AMAN, draw cute little breeze lines!
    if (s.fan_on) {
      const int16_t shift = static_cast<int16_t>((now_ms / 110U) % 10U);
      c.draw_hline(static_cast<int16_t>(6 + shift), 22, 8, true);
      c.draw_hline(static_cast<int16_t>(110 - shift), 48, 8, true);
    }
  }

  void render_beresiko_face(OledCanvas& c, int16_t base_lx, int16_t base_rx, int16_t base_cy,
                            uint32_t now_ms) const {
    // Nervous glancing left/right + worried angled eyebrows + animated bobbing sweat drop!
    const uint32_t cycle = now_ms % 3600U;
    int16_t dx = 0;
    if (cycle < 900U) {
      dx = -5;
    } else if (cycle >= 1800U && cycle < 2700U) {
      dx = 5;
    }
    const bool blink = (cycle >= 1450U && cycle < 1630U);
    const int16_t h = blink ? 3 : 19;

    // Worried brow cutouts: left eye slopes down on outer-left (+7), right eye on outer-right (-7)
    detail::draw_mochi_eye(c, static_cast<int16_t>(base_lx + dx), base_cy, 25, h, 7, !blink,
                           blink ? 0 : +7);
    detail::draw_mochi_eye(c, static_cast<int16_t>(base_rx + dx), base_cy, 25, h, 7, !blink,
                           blink ? 0 : -7);

    // Cute wavy worried mouth
    detail::draw_worried_mouth(c, static_cast<int16_t>(64 + dx / 2), static_cast<int16_t>(base_cy + 15));

    // Animated bobbing sweat drop on upper-right temple!
    const int16_t drop_y = static_cast<int16_t>(16 + ((now_ms / 180U) % 5U));
    c.draw_icon(112, drop_y, detail::kIconSweat, 5, 9, true);

    // Tiny haze/smoke puffs floating subtly near bottom corners
    const int16_t puff = static_cast<int16_t>((now_ms / 240U) % 4U);
    c.draw_circle(14, static_cast<int16_t>(52 - puff), 2, true);
    c.draw_circle(114, static_cast<int16_t>(54 - ((puff + 2) % 4)), 2, true);
  }

  void render_bahaya_face(OledCanvas& c, bool muted, int16_t base_lx, int16_t base_rx,
                          int16_t base_cy, uint32_t now_ms) const {
    // Urgent yet adorable distressed/coughing animation:
    // Alternates between dizzy/coughing "> <" or "X X" eyes + rising smoke puffs and wide alarmed eyes!
    const uint32_t phase = (now_ms / 750U) % 3U;
    const int16_t shake_x = muted ? 0 : static_cast<int16_t>(((now_ms / 85U) % 2U) == 0 ? -2 : 2);
    const int16_t shake_y = muted ? 0 : static_cast<int16_t>(((now_ms / 120U) % 2U) == 0 ? -1 : 1);

    if (phase == 0) {
      // Coughing "> <" tight squint!
      detail::draw_chevron_eye(c, static_cast<int16_t>(base_lx + shake_x),
                               static_cast<int16_t>(base_cy + shake_y), 22, 18, +1);
      detail::draw_chevron_eye(c, static_cast<int16_t>(base_rx + shake_x),
                               static_cast<int16_t>(base_cy + shake_y), 22, 18, -1);
      // Distressed coughing "O" mouth + cough puff!
      c.draw_circle(static_cast<int16_t>(64 + shake_x), static_cast<int16_t>(base_cy + 16), 4, true);
      c.draw_circle(static_cast<int16_t>(75 + ((now_ms / 120U) % 4U)), 47, 2, true);
      c.draw_circle(static_cast<int16_t>(81 + ((now_ms / 120U) % 4U)), 44, 3, true);
    } else if (phase == 1) {
      // Dizzy "X X" eyes!
      detail::draw_x_eye(c, static_cast<int16_t>(base_lx + shake_x),
                         static_cast<int16_t>(base_cy + shake_y), 8);
      detail::draw_x_eye(c, static_cast<int16_t>(base_rx + shake_x),
                         static_cast<int16_t>(base_cy + shake_y), 8);
      detail::draw_worried_mouth(c, static_cast<int16_t>(64 + shake_x),
                                 static_cast<int16_t>(base_cy + 16));
    } else {
      // Wide shocked alarmed eyes with tiny scared pinpoint pupils!
      detail::draw_mochi_eye(c, static_cast<int16_t>(base_lx + shake_x),
                             static_cast<int16_t>(base_cy + shake_y), 26, 23, 9, false);
      detail::draw_mochi_eye(c, static_cast<int16_t>(base_rx + shake_x),
                             static_cast<int16_t>(base_cy + shake_y), 26, 23, 9, false);
      // Tiny dark shocked pinpoint pupils (super expressive!)
      c.fill_circle(static_cast<int16_t>(base_lx + shake_x + 1),
                    static_cast<int16_t>(base_cy + shake_y + 1), 2, false);
      c.fill_circle(static_cast<int16_t>(base_rx + shake_x - 1),
                    static_cast<int16_t>(base_cy + shake_y + 1), 2, false);
      c.fill_round_rect(static_cast<int16_t>(59 + shake_x), static_cast<int16_t>(base_cy + 14), 10,
                        6, 3, true);
      c.fill_round_rect(static_cast<int16_t>(61 + shake_x), static_cast<int16_t>(base_cy + 16), 6,
                        2, 1, false);
    }

    // Flashing exclamation alert marks on outer edges (unless muted)
    if (!muted && ((now_ms / 240U) % 2U) == 0U) {
      c.draw_text(5, 22, "!", true, 2);
      c.draw_text(114, 22, "!", true, 2);
    } else {
      // Rising smoke clouds on sides
      const int16_t rise = static_cast<int16_t>((now_ms / 180U) % 6U);
      c.draw_circle(11, static_cast<int16_t>(48 - rise), 3, true);
      c.draw_circle(116, static_cast<int16_t>(45 - rise), 3, true);
    }
  }
};

}  // namespace airami
