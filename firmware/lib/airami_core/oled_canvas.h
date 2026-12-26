#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace airami {

// Pure C++17 128x64 1-bit framebuffer in SSD1306 vertical-page layout (1024 bytes).
// Zero Arduino dependency so it compiles identically on ESP32 and native host tests.
class OledCanvas {
 public:
  static constexpr int16_t kWidth = 128;
  static constexpr int16_t kHeight = 64;
  static constexpr uint8_t kPages = 8;
  static constexpr size_t kBufferSize = static_cast<size_t>(kWidth * kPages);  // 1024 bytes

  void clear(bool on = false) {
    std::memset(buffer_, on ? 0xFF : 0x00, sizeof(buffer_));
  }

  uint8_t* data() { return buffer_; }
  const uint8_t* data() const { return buffer_; }

  void set_pixel(int16_t x, int16_t y, bool on = true) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
      return;
    }
    const size_t idx = static_cast<size_t>((y >> 3) * kWidth + x);
    const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
    if (on) {
      buffer_[idx] |= mask;
    } else {
      buffer_[idx] &= static_cast<uint8_t>(~mask);
    }
  }

  bool get_pixel(int16_t x, int16_t y) const {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
      return false;
    }
    const size_t idx = static_cast<size_t>((y >> 3) * kWidth + x);
    const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
    return (buffer_[idx] & mask) != 0;
  }

  size_t count_lit_pixels() const {
    size_t n = 0;
    for (uint8_t b : buffer_) {
      uint8_t v = b;
      while (v != 0) {
        v &= static_cast<uint8_t>(v - 1);
        ++n;
      }
    }
    return n;
  }

  void draw_hline(int16_t x, int16_t y, int16_t w, bool on = true) {
    if (y < 0 || y >= kHeight || w <= 0) {
      return;
    }
    int16_t x0 = std::max<int16_t>(0, x);
    int16_t x1 = std::min<int16_t>(kWidth, static_cast<int16_t>(x + w));
    if (x0 >= x1) {
      return;
    }
    const size_t row_off = static_cast<size_t>((y >> 3) * kWidth);
    const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
    if (on) {
      for (int16_t cx = x0; cx < x1; ++cx) {
        buffer_[row_off + static_cast<size_t>(cx)] |= mask;
      }
    } else {
      const uint8_t inv = static_cast<uint8_t>(~mask);
      for (int16_t cx = x0; cx < x1; ++cx) {
        buffer_[row_off + static_cast<size_t>(cx)] &= inv;
      }
    }
  }

  void draw_vline(int16_t x, int16_t y, int16_t h, bool on = true) {
    if (x < 0 || x >= kWidth || h <= 0) {
      return;
    }
    int16_t y0 = std::max<int16_t>(0, y);
    int16_t y1 = std::min<int16_t>(kHeight, static_cast<int16_t>(y + h));
    for (int16_t cy = y0; cy < y1; ++cy) {
      set_pixel(x, cy, on);
    }
  }

  void draw_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, bool on = true) {
    int16_t dx = static_cast<int16_t>(std::abs(x1 - x0));
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = static_cast<int16_t>(-std::abs(y1 - y0));
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = static_cast<int16_t>(dx + dy);
    while (true) {
      set_pixel(x0, y0, on);
      if (x0 == x1 && y0 == y1) {
        break;
      }
      const int16_t e2 = static_cast<int16_t>(2 * err);
      if (e2 >= dy) {
        err = static_cast<int16_t>(err + dy);
        x0 = static_cast<int16_t>(x0 + sx);
      }
      if (e2 <= dx) {
        err = static_cast<int16_t>(err + dx);
        y0 = static_cast<int16_t>(y0 + sy);
      }
    }
  }

  void draw_thick_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t radius,
                       bool on = true) {
    if (radius <= 0) {
      draw_line(x0, y0, x1, y1, on);
      return;
    }
    int16_t dx = static_cast<int16_t>(std::abs(x1 - x0));
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = static_cast<int16_t>(-std::abs(y1 - y0));
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = static_cast<int16_t>(dx + dy);
    while (true) {
      fill_circle(x0, y0, radius, on);
      if (x0 == x1 && y0 == y1) {
        break;
      }
      const int16_t e2 = static_cast<int16_t>(2 * err);
      if (e2 >= dy) {
        err = static_cast<int16_t>(err + dy);
        x0 = static_cast<int16_t>(x0 + sx);
      }
      if (e2 <= dx) {
        err = static_cast<int16_t>(err + dx);
        y0 = static_cast<int16_t>(y0 + sy);
      }
    }
  }

  void draw_rect(int16_t x, int16_t y, int16_t w, int16_t h, bool on = true) {
    if (w <= 0 || h <= 0) {
      return;
    }
    draw_hline(x, y, w, on);
    draw_hline(x, static_cast<int16_t>(y + h - 1), w, on);
    draw_vline(x, y, h, on);
    draw_vline(static_cast<int16_t>(x + w - 1), y, h, on);
  }

  void fill_rect(int16_t x, int16_t y, int16_t w, int16_t h, bool on = true) {
    if (w <= 0 || h <= 0) {
      return;
    }
    for (int16_t dy = 0; dy < h; ++dy) {
      draw_hline(x, static_cast<int16_t>(y + dy), w, on);
    }
  }

  void fill_circle(int16_t cx, int16_t cy, int16_t r, bool on = true) {
    if (r < 0) {
      return;
    }
    if (r == 0) {
      set_pixel(cx, cy, on);
      return;
    }
    const int32_t r2 = static_cast<int32_t>(r) * static_cast<int32_t>(r);
    for (int16_t dy = static_cast<int16_t>(-r); dy <= r; ++dy) {
      int16_t dx = r;
      while (dx > 0 && (static_cast<int32_t>(dx) * dx + static_cast<int32_t>(dy) * dy) > r2) {
        --dx;
      }
      draw_hline(static_cast<int16_t>(cx - dx), static_cast<int16_t>(cy + dy),
                 static_cast<int16_t>(2 * dx + 1), on);
    }
  }

  void draw_circle(int16_t cx, int16_t cy, int16_t r, bool on = true) {
    if (r < 0) {
      return;
    }
    int16_t x = r;
    int16_t y = 0;
    int16_t err = static_cast<int16_t>(1 - x);
    while (x >= y) {
      set_pixel(static_cast<int16_t>(cx + x), static_cast<int16_t>(cy + y), on);
      set_pixel(static_cast<int16_t>(cx + y), static_cast<int16_t>(cy + x), on);
      set_pixel(static_cast<int16_t>(cx - y), static_cast<int16_t>(cy + x), on);
      set_pixel(static_cast<int16_t>(cx - x), static_cast<int16_t>(cy + y), on);
      set_pixel(static_cast<int16_t>(cx - x), static_cast<int16_t>(cy - y), on);
      set_pixel(static_cast<int16_t>(cx - y), static_cast<int16_t>(cy - x), on);
      set_pixel(static_cast<int16_t>(cx + y), static_cast<int16_t>(cy - x), on);
      set_pixel(static_cast<int16_t>(cx + x), static_cast<int16_t>(cy - y), on);
      ++y;
      if (err < 0) {
        err = static_cast<int16_t>(err + 2 * y + 1);
      } else {
        --x;
        err = static_cast<int16_t>(err + 2 * (y - x + 1));
      }
    }
  }

  void fill_ellipse(int16_t cx, int16_t cy, int16_t rx, int16_t ry, bool on = true) {
    if (rx <= 0 || ry <= 0) {
      return;
    }
    const int32_t rx2 = static_cast<int32_t>(rx) * rx;
    const int32_t ry2 = static_cast<int32_t>(ry) * ry;
    const int32_t rhs = rx2 * ry2;
    for (int16_t dy = static_cast<int16_t>(-ry); dy <= ry; ++dy) {
      int16_t dx = rx;
      const int32_t y_term = static_cast<int32_t>(dy) * dy * rx2;
      while (dx > 0 && (static_cast<int32_t>(dx) * dx * ry2 + y_term) > rhs) {
        --dx;
      }
      draw_hline(static_cast<int16_t>(cx - dx), static_cast<int16_t>(cy + dy),
                 static_cast<int16_t>(2 * dx + 1), on);
    }
  }

  void fill_round_rect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool on = true) {
    if (w <= 0 || h <= 0) {
      return;
    }
    const int16_t max_r = std::min<int16_t>(static_cast<int16_t>(w / 2), static_cast<int16_t>(h / 2));
    r = std::max<int16_t>(0, std::min<int16_t>(r, max_r));
    if (r == 0) {
      fill_rect(x, y, w, h, on);
      return;
    }

    // Center band
    if (h > 2 * r) {
      fill_rect(x, static_cast<int16_t>(y + r), w, static_cast<int16_t>(h - 2 * r), on);
    }

    // Top and bottom rounded caps (exact integer circle scanlines)
    const int32_t r2 = static_cast<int32_t>(r) * r;
    for (int16_t dy = 0; dy < r; ++dy) {
      const int16_t cy = static_cast<int16_t>(r - dy);
      int16_t dx = r;
      while (dx > 0 && (static_cast<int32_t>(dx) * dx + static_cast<int32_t>(cy) * cy) > r2) {
        --dx;
      }
      const int16_t inset = static_cast<int16_t>(r - dx);
      const int16_t span = static_cast<int16_t>(w - 2 * inset);
      if (span > 0) {
        draw_hline(static_cast<int16_t>(x + inset), static_cast<int16_t>(y + dy), span, on);
        draw_hline(static_cast<int16_t>(x + inset), static_cast<int16_t>(y + h - 1 - dy), span, on);
      }
    }
  }

  void draw_round_rect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool on = true) {
    if (w <= 0 || h <= 0) {
      return;
    }
    const int16_t max_r = std::min<int16_t>(static_cast<int16_t>(w / 2), static_cast<int16_t>(h / 2));
    r = std::max<int16_t>(0, std::min<int16_t>(r, max_r));
    if (r == 0) {
      draw_rect(x, y, w, h, on);
      return;
    }
    draw_hline(static_cast<int16_t>(x + r), y, static_cast<int16_t>(w - 2 * r), on);
    draw_hline(static_cast<int16_t>(x + r), static_cast<int16_t>(y + h - 1),
               static_cast<int16_t>(w - 2 * r), on);
    draw_vline(x, static_cast<int16_t>(y + r), static_cast<int16_t>(h - 2 * r), on);
    draw_vline(static_cast<int16_t>(x + w - 1), static_cast<int16_t>(y + r),
               static_cast<int16_t>(h - 2 * r), on);

    const int16_t lx = static_cast<int16_t>(x + r);
    const int16_t rx = static_cast<int16_t>(x + w - 1 - r);
    const int16_t ty = static_cast<int16_t>(y + r);
    const int16_t by = static_cast<int16_t>(y + h - 1 - r);

    int16_t cx = r;
    int16_t cy = 0;
    int16_t err = static_cast<int16_t>(1 - cx);
    while (cx >= cy) {
      // Top-left
      set_pixel(static_cast<int16_t>(lx - cx), static_cast<int16_t>(ty - cy), on);
      set_pixel(static_cast<int16_t>(lx - cy), static_cast<int16_t>(ty - cx), on);
      // Top-right
      set_pixel(static_cast<int16_t>(rx + cx), static_cast<int16_t>(ty - cy), on);
      set_pixel(static_cast<int16_t>(rx + cy), static_cast<int16_t>(ty - cx), on);
      // Bottom-left
      set_pixel(static_cast<int16_t>(lx - cx), static_cast<int16_t>(by + cy), on);
      set_pixel(static_cast<int16_t>(lx - cy), static_cast<int16_t>(by + cx), on);
      // Bottom-right
      set_pixel(static_cast<int16_t>(rx + cx), static_cast<int16_t>(by + cy), on);
      set_pixel(static_cast<int16_t>(rx + cy), static_cast<int16_t>(by + cx), on);
      ++cy;
      if (err < 0) {
        err = static_cast<int16_t>(err + 2 * cy + 1);
      } else {
        --cx;
        err = static_cast<int16_t>(err + 2 * (cy - cx + 1));
      }
    }
  }

  void fill_triangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                     bool on = true) {
    if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }
    if (y1 > y2) { std::swap(y1, y2); std::swap(x1, x2); }
    if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }

    if (y0 == y2) {
      int16_t a = std::min<int16_t>({x0, x1, x2});
      int16_t b = std::max<int16_t>({x0, x1, x2});
      draw_hline(a, y0, static_cast<int16_t>(b - a + 1), on);
      return;
    }

    auto span = [&](int16_t y, int16_t xa, int16_t xb) {
      if (xa > xb) std::swap(xa, xb);
      draw_hline(xa, y, static_cast<int16_t>(xb - xa + 1), on);
    };

    const int32_t dx01 = x1 - x0, dy01 = y1 - y0;
    const int32_t dx02 = x2 - x0, dy02 = y2 - y0;
    const int32_t dx12 = x2 - x1, dy12 = y2 - y1;
    const int16_t last = (y1 == y2) ? y1 : static_cast<int16_t>(y1 - 1);

    int32_t sa = 0, sb = 0;
    int16_t y = y0;
    for (; y <= last; ++y) {
      int16_t a = static_cast<int16_t>(x0 + (dy01 != 0 ? sa / dy01 : 0));
      int16_t b = static_cast<int16_t>(x0 + sa * 0 + (dy02 != 0 ? sb / dy02 : 0));
      sa += dx01;
      sb += dx02;
      span(y, a, b);
    }
    sa = dx12 * (y - y1);
    sb = dx02 * (y - y0);
    for (; y <= y2; ++y) {
      int16_t a = static_cast<int16_t>(x1 + (dy12 != 0 ? sa / dy12 : 0));
      int16_t b = static_cast<int16_t>(x0 + (dy02 != 0 ? sb / dy02 : 0));
      sa += dx12;
      sb += dx02;
      span(y, a, b);
    }
  }

  // Draw row-major 1-bit icon (width <= 16, MSB-left per row in uint16_t array).
  void draw_icon(int16_t x, int16_t y, const uint8_t* rows, int16_t w, int16_t h, bool on = true) {
    for (int16_t r = 0; r < h; ++r) {
      const uint8_t bits = rows[r];
      for (int16_t c = 0; c < w; ++c) {
        if ((bits & static_cast<uint8_t>(1U << (w - 1 - c))) != 0) {
          set_pixel(static_cast<int16_t>(x + c), static_cast<int16_t>(y + r), on);
        }
      }
    }
  }

  static int16_t text_width(const char* text, uint8_t scale = 1) {
    if (!text || *text == '\0') {
      return 0;
    }
    const size_t len = std::strlen(text);
    return static_cast<int16_t>((len * 6U - 1U) * scale);
  }

  void draw_text(int16_t x, int16_t y, const char* text, bool on = true, uint8_t scale = 1) {
    if (!text || scale == 0) {
      return;
    }
    int16_t cursor_x = x;
    const int16_t step = static_cast<int16_t>(6 * scale);
    for (const char* p = text; *p != '\0'; ++p) {
      if (cursor_x >= kWidth) {
        break;
      }
      uint8_t ch = static_cast<uint8_t>(*p);
      if (ch < 0x20 || ch > 0x7E) {
        ch = '?';
      }
      const uint8_t* glyph = kFont5x7[ch - 0x20];
      for (int16_t col = 0; col < 5; ++col) {
        const uint8_t col_bits = glyph[col];
        if (col_bits == 0) {
          continue;
        }
        for (int16_t row = 0; row < 7; ++row) {
          if ((col_bits & static_cast<uint8_t>(1U << row)) != 0) {
            if (scale == 1) {
              set_pixel(static_cast<int16_t>(cursor_x + col), static_cast<int16_t>(y + row), on);
            } else {
              fill_rect(static_cast<int16_t>(cursor_x + col * scale),
                        static_cast<int16_t>(y + row * scale), scale, scale, on);
            }
          }
        }
      }
      cursor_x = static_cast<int16_t>(cursor_x + step);
    }
  }

  void draw_text_centered(int16_t cx, int16_t y, const char* text, bool on = true,
                          uint8_t scale = 1) {
    const int16_t w = text_width(text, scale);
    draw_text(static_cast<int16_t>(cx - w / 2), y, text, on, scale);
  }

 private:
  uint8_t buffer_[kBufferSize]{};

  // Compact 5x7 ASCII font (0x20..0x7E) stored in Flash (.rodata / DROM).
  static constexpr uint8_t kFont5x7[95][5] = {
      {0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
      {0x00, 0x00, 0x5F, 0x00, 0x00},  // '!'
      {0x00, 0x07, 0x00, 0x07, 0x00},  // '"'
      {0x14, 0x7F, 0x14, 0x7F, 0x14},  // '#'
      {0x24, 0x2A, 0x7F, 0x2A, 0x12},  // '$'
      {0x23, 0x13, 0x08, 0x64, 0x62},  // '%'
      {0x36, 0x49, 0x55, 0x22, 0x50},  // '&'
      {0x00, 0x05, 0x03, 0x00, 0x00},  // '\''
      {0x00, 0x1C, 0x22, 0x41, 0x00},  // '('
      {0x00, 0x41, 0x22, 0x1C, 0x00},  // ')'
      {0x14, 0x08, 0x3E, 0x08, 0x14},  // '*'
      {0x08, 0x08, 0x3E, 0x08, 0x08},  // '+'
      {0x00, 0x50, 0x30, 0x00, 0x00},  // ','
      {0x08, 0x08, 0x08, 0x08, 0x08},  // '-'
      {0x00, 0x60, 0x60, 0x00, 0x00},  // '.'
      {0x20, 0x10, 0x08, 0x04, 0x02},  // '/'
      {0x3E, 0x51, 0x49, 0x45, 0x3E},  // '0'
      {0x00, 0x42, 0x7F, 0x40, 0x00},  // '1'
      {0x42, 0x61, 0x51, 0x49, 0x46},  // '2'
      {0x21, 0x41, 0x45, 0x4B, 0x31},  // '3'
      {0x18, 0x14, 0x12, 0x7F, 0x10},  // '4'
      {0x27, 0x45, 0x45, 0x45, 0x39},  // '5'
      {0x3C, 0x4A, 0x49, 0x49, 0x30},  // '6'
      {0x01, 0x71, 0x09, 0x05, 0x03},  // '7'
      {0x36, 0x49, 0x49, 0x49, 0x36},  // '8'
      {0x06, 0x49, 0x49, 0x29, 0x1E},  // '9'
      {0x00, 0x36, 0x36, 0x00, 0x00},  // ':'
      {0x00, 0x56, 0x36, 0x00, 0x00},  // ';'
      {0x08, 0x14, 0x22, 0x41, 0x00},  // '<'
      {0x14, 0x14, 0x14, 0x14, 0x14},  // '='
      {0x00, 0x41, 0x22, 0x14, 0x08},  // '>'
      {0x02, 0x01, 0x51, 0x09, 0x06},  // '?'
      {0x32, 0x49, 0x79, 0x41, 0x3E},  // '@'
      {0x7E, 0x11, 0x11, 0x11, 0x7E},  // 'A'
      {0x7F, 0x49, 0x49, 0x49, 0x36},  // 'B'
      {0x3E, 0x41, 0x41, 0x41, 0x22},  // 'C'
      {0x7F, 0x41, 0x41, 0x22, 0x1C},  // 'D'
      {0x7F, 0x49, 0x49, 0x49, 0x41},  // 'E'
      {0x7F, 0x09, 0x09, 0x09, 0x01},  // 'F'
      {0x3E, 0x41, 0x49, 0x49, 0x7A},  // 'G'
      {0x7F, 0x08, 0x08, 0x08, 0x7F},  // 'H'
      {0x00, 0x41, 0x7F, 0x41, 0x00},  // 'I'
      {0x20, 0x40, 0x41, 0x3F, 0x01},  // 'J'
      {0x7F, 0x08, 0x14, 0x22, 0x41},  // 'K'
      {0x7F, 0x40, 0x40, 0x40, 0x40},  // 'L'
      {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // 'M'
      {0x7F, 0x04, 0x08, 0x10, 0x7F},  // 'N'
      {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 'O'
      {0x7F, 0x09, 0x09, 0x09, 0x06},  // 'P'
      {0x3E, 0x41, 0x51, 0x21, 0x5E},  // 'Q'
      {0x7F, 0x09, 0x19, 0x29, 0x46},  // 'R'
      {0x46, 0x49, 0x49, 0x49, 0x31},  // 'S'
      {0x01, 0x01, 0x7F, 0x01, 0x01},  // 'T'
      {0x3F, 0x40, 0x40, 0x40, 0x3F},  // 'U'
      {0x1F, 0x20, 0x40, 0x20, 0x1F},  // 'V'
      {0x3F, 0x40, 0x38, 0x40, 0x3F},  // 'W'
      {0x63, 0x14, 0x08, 0x14, 0x63},  // 'X'
      {0x07, 0x08, 0x70, 0x08, 0x07},  // 'Y'
      {0x61, 0x51, 0x49, 0x45, 0x43},  // 'Z'
      {0x00, 0x7F, 0x41, 0x41, 0x00},  // '['
      {0x02, 0x04, 0x08, 0x10, 0x20},  // '\\'
      {0x00, 0x41, 0x41, 0x7F, 0x00},  // ']'
      {0x04, 0x02, 0x01, 0x02, 0x04},  // '^'
      {0x40, 0x40, 0x40, 0x40, 0x40},  // '_'
      {0x00, 0x01, 0x02, 0x04, 0x00},  // '`'
      {0x20, 0x54, 0x54, 0x54, 0x78},  // 'a'
      {0x7F, 0x48, 0x44, 0x44, 0x38},  // 'b'
      {0x38, 0x44, 0x44, 0x44, 0x20},  // 'c'
      {0x38, 0x44, 0x44, 0x48, 0x7F},  // 'd'
      {0x38, 0x54, 0x54, 0x54, 0x18},  // 'e'
      {0x08, 0x7E, 0x09, 0x01, 0x02},  // 'f'
      {0x0C, 0x52, 0x52, 0x52, 0x3E},  // 'g'
      {0x7F, 0x08, 0x04, 0x04, 0x78},  // 'h'
      {0x00, 0x44, 0x7D, 0x40, 0x00},  // 'i'
      {0x20, 0x40, 0x44, 0x3D, 0x00},  // 'j'
      {0x7F, 0x10, 0x28, 0x44, 0x00},  // 'k'
      {0x00, 0x41, 0x7F, 0x40, 0x00},  // 'l'
      {0x7C, 0x04, 0x18, 0x04, 0x78},  // 'm'
      {0x7C, 0x08, 0x04, 0x04, 0x78},  // 'n'
      {0x38, 0x44, 0x44, 0x44, 0x38},  // 'o'
      {0x7C, 0x14, 0x14, 0x14, 0x08},  // 'p'
      {0x08, 0x14, 0x14, 0x18, 0x7C},  // 'q'
      {0x7C, 0x08, 0x04, 0x04, 0x08},  // 'r'
      {0x48, 0x54, 0x54, 0x54, 0x20},  // 's'
      {0x04, 0x3F, 0x44, 0x40, 0x20},  // 't'
      {0x3C, 0x40, 0x40, 0x20, 0x7C},  // 'u'
      {0x1C, 0x20, 0x40, 0x20, 0x1C},  // 'v'
      {0x3C, 0x40, 0x30, 0x40, 0x3C},  // 'w'
      {0x44, 0x28, 0x10, 0x28, 0x44},  // 'x'
      {0x0C, 0x50, 0x50, 0x50, 0x3C},  // 'y'
      {0x44, 0x64, 0x54, 0x4C, 0x44},  // 'z'
      {0x00, 0x08, 0x36, 0x41, 0x00},  // '{'
      {0x00, 0x00, 0x7F, 0x00, 0x00},  // '|'
      {0x00, 0x41, 0x36, 0x08, 0x00},  // '}'
      {0x10, 0x08, 0x08, 0x10, 0x08},  // '~'
  };
};

}  // namespace airami
