#pragma once

// Salin berkas ini menjadi firmware/include/airami_config.h lalu isi kredensial lokal.
// firmware/include/airami_config.h tercantum di .gitignore: jangan pernah di-commit.

// Wi-Fi
#define WIFI_SSID "nama-wifi"
#define WIFI_PASS "password-wifi"

// Sensor DHT: 11 untuk DHT11 (perangkat fisik), 22 untuk DHT22 (simulasi Wokwi).
#define AIRAMI_DHT_TYPE 11

// Polaritas LDR:
//   true  -> ADC naik saat gelap (modul fisik LM393)
//   false -> ADC turun saat cahaya berkurang (Wokwi)
#define LDR_DARK_HIGH true

// Broker MQTT TLS (EMQX Cloud)
#define BROKER_HOST "xxxxxxxx.ala.asia-southeast1.emqxsl.com"
#define BROKER_PORT 8883
#define BROKER_USER "username-emqx"
#define BROKER_PASS "password-emqx"

// Nama perangkat untuk topik MQTT:
//   iot/<DEVICE_NAME>/telemetry
//   iot/<DEVICE_NAME>/cmd/led
#define DEVICE_NAME "esp32-lab-01"

// Verifikasi sertifikat TLS broker menggunakan Mozilla/system Root CA bundle
// (dihasilkan otomatis saat build via scripts/build_crt_bundle.py ke Flash).
// Set false hanya untuk pengujian lokal tanpa verifikasi CA (tidak disarankan).
#define MQTT_USE_CA_CERT true

// Opsional: ganti pin fan ke 27 bila papan fisik masih menghubungkan MOSFET ke GPIO27.
// Default (sesuai diagram.json terbaru): GPIO23 (GPIO27 dicadangkan untuk I2S audio).
// #define PIN_FAN 27

// Opsional: durasi pemanasan MQ-2 saat boot (detik). Default 120 s.
// #define GAS_WARMUP_S 120

// Controller OLED: 1 untuk 1.3" SH1106 (default perangkat fisik), 0 untuk 0.96" SSD1306 / Wokwi.
#define OLED_SH1106 1

// Opsional: Voice-to-Talk Gen AI via LAN Voice Gateway di airami-dashboard.
// Set VOICE_ENABLED true dan arahkan VOICE_HOST ke IP lokal PC/laptop yang menjalankan dasbor.
#define VOICE_ENABLED false
#define VOICE_HOST "192.168.1.100"
#define VOICE_PORT 8765
#define VOICE_TOKEN ""
#define VOICE_MAX_RECORD_MS 10000
