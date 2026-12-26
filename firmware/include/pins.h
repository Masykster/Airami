#pragma once

#include <cstdint>

// Pin map AIRAMI v3 (mengikuti diagram.json terbaru: Fan di GPIO23,
// GPIO27 dicadangkan untuk jalur I2S audio mendatang).
// Override PIN_FAN di airami_config.h (mis. #define PIN_FAN 27) jika prototipe fisik
// masih menghubungkan MOSFET gate ke GPIO27.

#ifndef PIN_DHT
#define PIN_DHT 15     // DHT11 fisik / DHT22 Wokwi
#endif

#ifndef PIN_LED_R
#define PIN_LED_R 2    // Merah  (BAHAYA / Asap Pekat)
#endif

#ifndef PIN_LED_Y
#define PIN_LED_Y 4    // Kuning (BERESIKO / Waspada)
#endif

#ifndef PIN_LED_G
#define PIN_LED_G 5    // Hijau  (AMAN / Udara Bersih)
#endif

#ifndef PIN_LDR
#define PIN_LDR 34     // Sensor cahaya (ADC1, input-only)
#endif

#ifndef PIN_GAS
#define PIN_GAS 35     // Sensor gas MQ-2 via pembagi tegangan (ADC1, input-only)
#endif

#ifndef PIN_FAN
#define PIN_FAN 23     // Fan via MOSFET logic-level (override ke 27 di config.h bila perlu)
#endif

#ifndef PIN_SERVO
#define PIN_SERVO 18   // Ventilasi proporsional SG90 (PWM 50 Hz)
#endif

#ifndef PIN_BUZZER
#define PIN_BUZZER 19  // Buzzer pasif (PWM 1500 Hz, timer LEDC terpisah dari servo)
#endif

#ifndef PIN_SCL
#define PIN_SCL 22     // I2C OLED SSD1306
#endif

#ifndef PIN_SDA
#define PIN_SDA 21     // I2C OLED SSD1306
#endif

#ifndef OLED_I2C_ADDR
#define OLED_I2C_ADDR 0x3C
#endif
