#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "params.h"

namespace airami {

enum class Status : uint8_t {
  AMAN = 0,
  BERESIKO = 1,
  BAHAYA = 2,
};

constexpr const char* status_name(Status s) {
  switch (s) {
    case Status::AMAN:
      return "AMAN";
    case Status::BERESIKO:
      return "BERESIKO";
    case Status::BAHAYA:
      return "BAHAYA";
  }
  return "BAHAYA";
}

constexpr float clampf(float x, float lo = 0.0f, float hi = 100.0f) {
  return (x < lo) ? lo : ((x > hi) ? hi : x);
}

template <size_t N>
class MovingAverage {
 public:
  float push(float value) {
    buf_[head_] = value;
    head_ = (head_ + 1) % N;
    if (count_ < N) {
      ++count_;
    }
    float total = 0.0f;
    for (size_t i = 0; i < count_; ++i) {
      total += buf_[i];
    }
    return total / static_cast<float>(count_);
  }

  void reset() {
    head_ = 0;
    count_ = 0;
  }

  size_t count() const { return count_; }

 private:
  float buf_[N]{};
  size_t head_ = 0;
  size_t count_ = 0;
};

struct Calibration {
  float baseline_mq2 = 0.0f;
  float baseline_ldr = 0.0f;
  float mq2_reference_adc = MQ2_REFERENCE_SPAN_DEFAULT;
  float ldr_reference_drop = 1.0f;
};

inline Calibration make_calibration(float baseline_mq2, float baseline_ldr) {
  Calibration cal;
  cal.baseline_mq2 = baseline_mq2;
  cal.baseline_ldr = baseline_ldr;
  cal.mq2_reference_adc = std::min(4095.0f, baseline_mq2 + MQ2_REFERENCE_SPAN_DEFAULT);
  cal.ldr_reference_drop = std::max(1.0f, baseline_ldr * LDR_DROP_REFERENCE_RATIO);
  return cal;
}

inline float calc_ST(float temp_c) {
  return clampf((temp_c - TEMP_MIN_C) * 100.0f / (TEMP_MAX_C - TEMP_MIN_C));
}

inline float calc_SH(float rh) {
  return clampf((RH_WET - rh) * 100.0f / (RH_WET - RH_DRY));
}

inline float calc_SV(float ldr_now, const Calibration& cal, bool ldr_dark_high) {
  const float drop = ldr_dark_high
                         ? std::max(0.0f, ldr_now - cal.baseline_ldr)
                         : std::max(0.0f, cal.baseline_ldr - ldr_now);
  return clampf(drop * 100.0f / cal.ldr_reference_drop);
}

inline float calc_SG(float mq2_now, const Calibration& cal) {
  const float denom = std::max(1.0f, cal.mq2_reference_adc - cal.baseline_mq2);
  return clampf((mq2_now - cal.baseline_mq2) * 100.0f / denom);
}

inline float calc_SD(float mq2_now, bool has_prev, float mq2_prev, float dt_seconds) {
  if (!has_prev || dt_seconds <= 0.0f) {
    return 0.0f;
  }
  const float rise = std::max(0.0f, mq2_now - mq2_prev);
  return clampf(rise * 100.0f / (MQ2_RATE_REFERENCE_ADC_PER_SEC * dt_seconds));
}

inline float calc_WRS(float sg, float sd, float st, float sh, float sv) {
  return W_SG * sg + W_SD * sd + W_ST * st + W_SH * sh + W_SV * sv;
}

// Klasifikasi WRS cadangan (tanpa model AI): override prioritas + histeresis pemulihan.
inline Status classify_wrs(float score, Status old_status, float sg, float sd) {
  if (sg >= OVERRIDE_THRESHOLD || sd >= OVERRIDE_THRESHOLD) {
    return Status::BAHAYA;
  }
  if (score >= DANGER_THRESHOLD) {
    return Status::BAHAYA;
  }
  if (old_status == Status::BAHAYA && score >= DANGER_CLEAR_THRESHOLD) {
    return Status::BAHAYA;
  }
  if (score >= RISK_THRESHOLD) {
    return Status::BERESIKO;
  }
  if (old_status == Status::BERESIKO && score >= RISK_CLEAR_THRESHOLD) {
    return Status::BERESIKO;
  }
  return Status::AMAN;
}

}  // namespace airami
