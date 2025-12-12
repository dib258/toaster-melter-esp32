#pragma once

// ===== Build options =====
// #define SIMULATE  // uncomment to fake a temperature ramp for testing without hardware

// ===== Pins (ESP32 DevKitC) =====
constexpr int PIN_I2C_SDA   = 21;
constexpr int PIN_I2C_SCL   = 20;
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

// ===== Control Settings =====
constexpr float TARGET_TEMP           = 175.0f;   // PID setpoint (mid of 165-185°C window)
constexpr float MAX_TEMP_SAFE_TESTING = 50.0f;    // Safety cap for initial testing
constexpr unsigned long WARMUP_MS = 30000UL; // 30s warmup phase
constexpr unsigned long TIMEOUT_MS = 600000UL; // 10min safety timeout
constexpr unsigned long WINDOW_SIZE_MS = 5000UL; // PID relay window for SSR (5s cycle)

// ===== PID Tunings (initial; tune as needed) =====
constexpr double PID_KP = 0.8;   // Reduced for 50°C testing (was 2.0 for 175°C)
constexpr double PID_KI = 2.5;   // Reduced for 50°C testing (was 5.0 for 175°C)
constexpr double PID_KD = 0.5;   // Reduced for 50°C testing (was 1.0 for 175°C)

// ===== BLE Safety =====
constexpr unsigned long BLE_HEARTBEAT_TIMEOUT_MS = 5000;   // 5 seconds while connected
constexpr unsigned long BLE_DISCONNECT_GRACE_MS = 60000;   // 60 seconds grace period on disconnect