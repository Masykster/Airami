#pragma once

#include <cstddef>
#include <cstdint>

namespace airami {

// Batas pulsa servo hasil kalibrasi (SG90 bergerak penuh 180 derajat pada 500-2500 us).
constexpr uint16_t SERVO_MIN_US = 600;
constexpr uint16_t SERVO_MAX_US = 2400;

// Interval sistem (ms)
constexpr uint32_t READ_MS           = 2500;
constexpr uint32_t PUB_MS            = 5000;
constexpr uint32_t RETRY_MS          = 5000;
constexpr uint32_t MANUAL_TIMEOUT_MS = 300000;  // Auto-timeout mode MANUAL (5 menit)
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;

// Sampling & kalibrasi
constexpr size_t   FILTER_SIZE          = 5;    // Moving average 5 sampel
constexpr uint8_t  DHT_MAX_FAILS        = 3;    // Fail-safe hanya setelah 3x gagal berturut-turut
constexpr uint8_t  CALIBRATION_SAMPLES  = 12;
constexpr uint32_t CALIBRATION_DELAY_MS = 200;

#ifndef GAS_WARMUP_S
#define GAS_WARMUP_S 120  // Pemanasan heater MQ-2 sebelum kalibrasi titik nol
#endif

// Referensi fitur WRS v3 (identik dengan main.py & airami/simulator.py)
constexpr float TEMP_MIN_C                     = 28.0f;
constexpr float TEMP_MAX_C                     = 45.0f;
constexpr float RH_WET                         = 60.0f;
constexpr float RH_DRY                         = 20.0f;
constexpr float MQ2_REFERENCE_SPAN_DEFAULT     = 1800.0f;
constexpr float MQ2_RATE_REFERENCE_ADC_PER_SEC = 120.0f;
constexpr float LDR_DROP_REFERENCE_RATIO       = 0.60f;

// Bobot WRS v3 (jumlah = 1.00)
constexpr float W_SG = 0.55f;
constexpr float W_SD = 0.20f;
constexpr float W_ST = 0.10f;
constexpr float W_SH = 0.05f;
constexpr float W_SV = 0.10f;

// Ambang klasifikasi WRS cadangan & override prioritas
constexpr float RISK_THRESHOLD         = 30.0f;
constexpr float DANGER_THRESHOLD       = 60.0f;
constexpr float RISK_CLEAR_THRESHOLD   = 27.0f;
constexpr float DANGER_CLEAR_THRESHOLD = 57.0f;
constexpr float OVERRIDE_THRESHOLD     = 85.0f;

// Debounce prediksi (penurunan status butuh 2 prediksi berturut-turut)
constexpr uint8_t CONFIRM_READINGS = 2;

}  // namespace airami
