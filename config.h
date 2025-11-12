#pragma once

// ===== Build options =====
// #define SIMULATE  // uncomment to fake a temperature ramp for testing without hardware

// ===== Pins (ESP32 DevKitC) =====
constexpr int PIN_I2C_SDA   = 2;
constexpr int PIN_I2C_SCL   = 1;
constexpr int PIN_SSR       = 7;   // SSR control input (DC side)
constexpr int PIN_NTC       = 4;   // ADC1_CH6 (input-only)

// ===== OLED (SSD1306 I2C 128x64) =====
constexpr int  SCREEN_WIDTH     = 128;
constexpr int  SCREEN_HEIGHT    = 64;
constexpr int  OLED_RESET_PIN   = -1;   // no reset wire
constexpr uint8_t OLED_I2C_ADDR = 0x3C; // change to 0x3D if your module uses that address

// ===== Thermistor (10k, Beta 3950) =====
constexpr float NTC_R25_OHMS     = 10000.0f; // 10k @ 25°C
constexpr float NTC_BETA_K       = 3950.0f;  // B25/50 (K)
constexpr float NTC_SERIES_OHMS  = 10000.0f; // your divider resistor
constexpr float NTC_T0_C         = 25.0f;    // nominal temp (°C)
constexpr int   NTC_SAMPLES      = 10;       // smoothing samples
