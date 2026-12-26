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

// Controller OLED: 1 = SH1106 (layar 1.3" I2C, offset kolom +2), 0 = SSD1306 (0.96" / Wokwi).
#ifndef OLED_SH1106
#define OLED_SH1106 1
#endif

#ifndef OLED_COL_OFFSET
#define OLED_COL_OFFSET (OLED_SH1106 ? 2 : 0)
#endif

// Jalur Audio I2S Half-Duplex (INMP441 RX + MAX98357A TX berbagi BCLK & WS;
// tidak pernah aktif bersamaan sehingga 5 pin INPUT_PULLUP bebas untuk keypad 3x2).
// INMP441: 3.3V, L/R -> GND (kanal kiri). MAX98357A: 5V eksternal + GND bersama.
#ifndef PIN_I2S_MIC_SCK
#define PIN_I2S_MIC_SCK 27   // Berbagi dengan MAX98357A BCLK (cadangan I2S GPIO27)
#endif

#ifndef PIN_I2S_MIC_WS
#define PIN_I2S_MIC_WS 25    // Berbagi dengan MAX98357A LRC
#endif

#ifndef PIN_I2S_MIC_SD
#define PIN_I2S_MIC_SD 33    // INMP441 SD (input data mic)
#endif

#ifndef PIN_I2S_SPK_BCLK
#define PIN_I2S_SPK_BCLK 27  // MAX98357A BCLK (berbagi dengan INMP441 SCK)
#endif

#ifndef PIN_I2S_SPK_LRC
#define PIN_I2S_SPK_LRC 25   // MAX98357A LRC (berbagi dengan INMP441 WS)
#endif

#ifndef PIN_I2S_SPK_DIN
#define PIN_I2S_SPK_DIN 26   // MAX98357A DIN (output data speaker, ditahan LOW saat rekam)
#endif

// Keypad 6 Tombol Kontrol pada tutup Airami v16 (matriks 3 baris x 2 kolom, 0 resistor):
//   Baris 0 (GPIO32): [B1: Voice PTT]    [B2: Mute Alarm]
//   Baris 1 (GPIO16): [B3: Auto/Manual]  [B4: Halaman OLED]
//   Baris 2 (GPIO17): [B5: Siklus Vent]  [B6: Toggle Fan]
//   Kolom 0 (GPIO14, INPUT_PULLUP): B1, B3, B5 (kolom kiri)
//   Kolom 1 (GPIO13, INPUT_PULLUP): B2, B4, B6 (kolom kanan)
#ifndef PIN_BTN_ROW0
#define PIN_BTN_ROW0 32
#endif

#ifndef PIN_BTN_ROW1
#define PIN_BTN_ROW1 16
#endif

#ifndef PIN_BTN_ROW2
#define PIN_BTN_ROW2 17
#endif

#ifndef PIN_BTN_COL0
#define PIN_BTN_COL0 14
#endif

#ifndef PIN_BTN_COL1
#define PIN_BTN_COL1 13
#endif
