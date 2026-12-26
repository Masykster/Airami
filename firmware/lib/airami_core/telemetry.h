#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>

#include "classifier.h"
#include "wrs.h"

namespace airami {

struct TelemetrySnapshot {
  float temperature = 0.0f;
  float humidity = 0.0f;
  float light = 0.0f;
  float mq2 = 0.0f;
  float sg = 0.0f;
  float sd = 0.0f;
  float st = 0.0f;
  float sh = 0.0f;
  float sv = 0.0f;
  float wrs = 0.0f;
  Status status = Status::AMAN;
  const char* engine = "wrs-fallback";
  const char* led = "GREEN";
  const char* vent = "OPEN_CLEAN(180)";
  int servo_angle = 180;
  bool fan = false;
  const char* mode = "AUTO";

  // Populated when edge ML prediction is active.
  bool has_prediction = false;
  Status prediction = Status::AMAN;
  float confidence = 0.0f;
  float probabilities[N_CLASSES]{0.0f, 0.0f, 0.0f};
  const char* model_version = nullptr;
};

inline float sanitize_float(float v) {
  if (!std::isfinite(v)) {
    return 0.0f;
  }
  // Avoid "-0.0" in JSON output.
  return (v == 0.0f) ? 0.0f : v;
}

inline long round_int(float v) {
  return std::lround(sanitize_float(v));
}

// Formats telemetry JSON matching main.py and airami-dashboard/airami/link.py
// using zero dynamic allocations. Returns bytes written, or -1 on truncation/error.
inline int format_telemetry_json(const TelemetrySnapshot& s, char* out, size_t out_size) {
  if (out == nullptr || out_size == 0) {
    return -1;
  }

  int written = std::snprintf(
      out,
      out_size,
      "{\"temperature\":%.1f,\"humidity\":%ld,\"light\":%ld,\"mq2\":%ld,"
      "\"sg\":%.1f,\"sd\":%.1f,\"st\":%.1f,\"sh\":%.1f,\"sv\":%.1f,\"wrs\":%.1f,"
      "\"status\":\"%s\",\"engine\":\"%s\",\"led\":\"%s\",\"vent\":\"%s\","
      "\"servo_angle\":%d,\"fan\":%s,\"mode\":\"%s\"",
      static_cast<double>(sanitize_float(s.temperature)),
      round_int(s.humidity),
      round_int(s.light),
      round_int(s.mq2),
      static_cast<double>(sanitize_float(s.sg)),
      static_cast<double>(sanitize_float(s.sd)),
      static_cast<double>(sanitize_float(s.st)),
      static_cast<double>(sanitize_float(s.sh)),
      static_cast<double>(sanitize_float(s.sv)),
      static_cast<double>(sanitize_float(s.wrs)),
      status_name(s.status),
      s.engine ? s.engine : "wrs-fallback",
      s.led ? s.led : "OFF",
      s.vent ? s.vent : "",
      s.servo_angle,
      s.fan ? "true" : "false",
      s.mode ? s.mode : "AUTO");

  if (written < 0 || static_cast<size_t>(written) >= out_size) {
    return -1;
  }

  if (s.has_prediction) {
    int extra = std::snprintf(
        out + written,
        out_size - static_cast<size_t>(written),
        ",\"prediction\":\"%s\",\"confidence\":%.3f,"
        "\"probabilities\":{\"AMAN\":%.3f,\"BERESIKO\":%.3f,\"BAHAYA\":%.3f},"
        "\"model\":\"%s\"}",
        status_name(s.prediction),
        static_cast<double>(sanitize_float(s.confidence)),
        static_cast<double>(sanitize_float(s.probabilities[0])),
        static_cast<double>(sanitize_float(s.probabilities[1])),
        static_cast<double>(sanitize_float(s.probabilities[2])),
        s.model_version ? s.model_version : "");
    if (extra < 0 || static_cast<size_t>(written + extra) >= out_size) {
      return -1;
    }
    return written + extra;
  }

  int tail = std::snprintf(out + written, out_size - static_cast<size_t>(written), "}");
  if (tail < 0 || static_cast<size_t>(written + tail) >= out_size) {
    return -1;
  }
  return written + tail;
}

}  // namespace airami
