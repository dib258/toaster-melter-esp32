# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is an ESP32-based temperature controller for a PET plastic bottle reprocessing system. The firmware ("ToasterMelterDebug") controls ~800W of mains-powered heating elements using PID temperature control, thermistor sensing, SSR switching, and an OLED display. BLE logging provides real-time diagnostics.

**Current Status:** Firmware is functional but heater output is disabled (line 147) as a safety precaution. The system is ready for bench testing but not yet integrated with full hardware.

## Project Context and Motivation

### End Goal
This controller is designed to soften PET (polyethylene terephthalate) plastic bottles for reprocessing. By heating PET to its softening range (165-185°C), the material becomes pliable enough to reshape—potentially for conversion into 3D printer filament or other forms.

### Physical Design
The heating system uses two salvaged toaster element halves (~400W each, totaling ~800W) arranged in a V-shape to create a uniform heating chamber. This V-configuration allows easy insertion/removal while concentrating heat on the plastic material.

### Electrical Context
- **Mains powered:** 230V AC, ~980W maximum draw (4.45A)
- **Power supply:** HLK-PM01 provides isolated 5V DC for ESP32 and logic
- **Switching:** SSR-40DA solid-state relay with zero-cross switching
- This is a **mains voltage project**—future work must maintain safety margins

See [PROJECT-OVERVIEW.md](PROJECT-OVERVIEW.md) for complete design rationale and electrical specifications.

## Hardware Platform

### Currently Implemented in Firmware
- ESP32 DevKitC (main microcontroller)
- SSD1306 I2C OLED Display (128x64, address 0x3C)
- 10k NTC Thermistor (Beta 3950) for temperature sensing
- Solid State Relay (SSR) for heater control via GPIO pin 7
- Target temperature range: 165-185°C (configurable via `TARGET_TEMP` in config.h)

### Complete System (per PROJECT-OVERVIEW.md)
Additional components specified in the design but not yet integrated:
- **Heating elements:** 2× salvaged toaster elements (~400W each, 230V AC)
- **Power supply:** HLK-PM01 (230V AC → 5V DC isolated, 600mA)
- **Relay:** SSR-40DA (3-32V DC input, 40A AC switching capacity)
- **Safety hardware:** Thermal fuse (192°C), slow-blow fuse (4A), MOV varistor
- **User interface (planned):** Start/Stop buttons, Status LED, E-STOP mushroom button

### Development Testing
For firmware development without hardware, use simulation mode:
```cpp
// In config.h, uncomment:
#define SIMULATE
```
This generates a fake temperature ramp (25°C → 190°C) for testing display, PID, and state logic.

## Build and Upload

This is an Arduino project for ESP32. Use Arduino IDE or PlatformIO:

**Arduino IDE:**
- Select board: ESP32 Dev Module
- Upload via USB

**PlatformIO (if using):**
```bash
pio run --target upload
```

## Code Architecture

### System States
The controller operates in four states (defined in `plastic-melter.ino`):
- `WARMUP`: Initial 30-second safety period where heating is disabled
- `RUNNING`: Normal operation with PID temperature control
- `TIMEOUT`: Safety cutoff after 10 minutes of operation
- `ERROR`: Hardware initialization or sensor failure

### Module Organization

**config.h**
- Central configuration for all hardware pins, calibration values, and control parameters
- Pin definitions: I2C (SDA=21, SCL=20), SSR (pin 7), NTC (pin 4)
- Thermistor parameters: R25=10k, Beta=3950, series resistor=10k
- PID tuning constants: Kp=2.0, Ki=5.0, Kd=1.0
- Timing: WARMUP_MS (30s), TIMEOUT_MS (10min), WINDOW_SIZE_MS (5s PID window)
- **Important**: Uncomment `#define SIMULATE` to test without hardware (generates fake temperature ramp)

**adc.cpp/h**
- Thermistor reading via ESP32 ADC
- Uses SmoothThermistor library for Beta equation calculation and smoothing
- `adcInit()`: Configures 12-bit ADC resolution and 11dB attenuation (~0-3.1V range)
- `readTemperature()`: Returns temperature in Celsius
- Simulation mode available when `SIMULATE` is defined

**heater.cpp/h**
- Simple SSR control abstraction
- `heaterInit(pin)`: Configure output pin
- `heaterWrite(bool)`: Turn heater on/off

**display.cpp/h**
- Manages SSD1306 OLED using Adafruit libraries
- `displayInit()`: Returns false if I2C communication fails
- `displayUpdate()`: Shows temperature, runtime, and heating status with icon
- `displayError()`: Shows error message with raw ADC and temperature for debugging
- Implements display optimization (only redraws when values change)

**icons.h**
- Contains 24x24 bitmap arrays for heating/not-heating icons in PROGMEM

### BLE Debug Logging

The system initializes a BLE UART service (Nordic UART Service UUID) named "ToasterMelterDebug" for remote debugging:
- TX Characteristic sends log messages via notify
- Connect with nRF Connect or similar BLE terminal app
- Logs include: raw ADC values, voltage, calculated resistance, temperature, state, and PID output

### PID Control Loop

Located in `loop()` in plastic-melter.ino:
- Uses Arduino PID_v1 library (not the bang-bang control originally planned in PROJECT-OVERVIEW.md)
- Time-proportional relay control with 5-second window (WINDOW_SIZE_MS)
- PID output (0-5000ms) determines SSR on-time within each 5s window
- **Heater output currently disabled** (`heating = false` at line 147) until hardware is connected
- To enable: uncomment line 145 and comment line 147

**Why PID instead of bang-bang:**
PID control provides smoother temperature regulation and reduces thermal stress on heating elements compared to simple hysteresis control. The 5-second window is long enough to avoid rapid SSR cycling while maintaining responsive control.

**Tuning:**
Current PID constants (Kp=2.0, Ki=5.0, Kd=1.0) in config.h are initial estimates. These will require tuning once integrated with the full heating system. Use BLE logging to observe temperature response and adjust parameters.

### Safety Features

This project operates at **230V AC mains voltage** and **185°C temperatures**. Safety is implemented through multiple independent layers:

**Hardware Safety (operates even if firmware fails):**
- **E-STOP button (NC):** Immediately disconnects mains power (planned for physical implementation)
- **Thermal fuse (192°C):** Physical circuit break if temperature exceeds safe limit
- **Slow-blow fuse (4A):** Overcurrent protection on mains input
- **MOV varistor:** Surge protection against voltage spikes

**Firmware Safety (implemented in current code):**
- **10-minute timeout:** Non-resettable timer in TIMEOUT state (requires power cycle)
- **30-second warmup:** WARMUP state prevents heating until sensors stabilize
- **NTC error detection:** Temperature must be between -10°C and 300°C (checked after warmup)
- **ESP32 watchdog:** Automatic reset if main loop blocks (1.6s timeout)
- **WiFi/Bluetooth disabled:** Reduces power consumption and potential interference

**Implementation Status:**
- Firmware safety features are fully implemented and active
- Hardware safety components are specified in PROJECT-OVERVIEW.md
- E-STOP button functionality is **not yet implemented in firmware** (no GPIO pin monitoring code exists)

See [PROJECT-OVERVIEW.md](PROJECT-OVERVIEW.md) for complete 6-layer safety architecture table.

## Implementation Status vs. Design

This codebase is in **active development**. The original design (documented in PROJECT-OVERVIEW.md) differs from the current implementation in several key areas:

### What's Different from Original Design

**Control Algorithm:**
- **Design:** Bang-bang control with hysteresis (165-185°C dead-band)
- **Implemented:** PID control with time-proportional SSR switching (5-second window)
- **Why changed:** PID provides smoother temperature control and reduces thermal cycling
- **Code location:** plastic-melter.ino lines 97-98, 143-149

**User Interface:**
- **Design:** Start/Stop buttons, Status LED, E-STOP button monitoring
- **Implemented:** OLED display only, no physical buttons or LEDs in firmware
- **Status:** No GPIO code exists for buttons/LEDs (pins not defined in config.h)
- **Code location:** Display implementation in display.cpp/h only

**Heater Control:**
- **Current state:** Heater output is **disabled** (line 147: `heating = false;`)
- **Reason:** Safety precaution during development/testing
- **To enable:** Uncomment line 145, comment line 147 (see "Enabling Heater Control" section)

### What Matches the Design

- Temperature target: 165-185°C range (setpoint at 175°C mid-point)
- Safety timeout: 10 minutes
- Warmup period: 30 seconds
- NTC thermistor sensing: 10kΩ Beta 3950
- SSR control via GPIO pin
- OLED display for monitoring

### Future Development Priorities

Based on the design document, these features are planned but not yet implemented:
1. **Start/Stop button GPIO monitoring** - Currently auto-starts after warmup
2. **Status LED feedback** - Currently only OLED display provides status
3. **E-STOP button monitoring** - Hardware E-STOP exists but no firmware monitoring
4. **PCB layout** - Currently using breadboard/prototype wiring

When adding these features, reference PROJECT-OVERVIEW.md for component specifications and pin assignments.

## Common Development Tasks

### Adjusting Temperature Target
Edit `TARGET_TEMP` in config.h (default: 175.0°C)

### PID Tuning
Modify `PID_KP`, `PID_KI`, `PID_KD` in config.h. Current values are initial estimates.

### Testing Without Hardware
Uncomment `#define SIMULATE` in config.h to enable sawtooth temperature simulation (25°C → 190°C)

### Changing Display I2C Address
If your OLED uses address 0x3D instead of 0x3C, update `OLED_I2C_ADDR` in config.h

### Enabling Heater Control
In plastic-melter.ino line 145-147, replace `heating = false;` with the PID-based heating logic:
```cpp
heating = (pidOutput > now - windowStartTime);
// heating = false;  // Remove this line
```

## Dependencies

Required Arduino libraries (install via Library Manager):
- Adafruit_GFX
- Adafruit_SSD1306
- PID_v1
- SmoothThermistor
- Wire (built-in)
- ESP32 BLE libraries (built-in to ESP32 core)

## Skills Required for Development

Working on this project safely requires knowledge in multiple domains:

**Critical (required for any hardware work):**
- **Mains electrical safety:** Understanding of creepage/clearance distances, protective earth bonding, and isolation requirements
- **High-temperature safety:** Thermal management, material selection, fire prevention

**Firmware Development:**
- **Embedded C/C++:** Arduino framework, ESP32-specific features
- **I2C communication:** OLED display and sensor interfacing
- **ADC usage:** ESP32 analog input, attenuation settings, voltage dividers
- **PID control theory:** Tuning parameters, time-proportional output

**Hardware Integration:**
- **Thermistor characterization:** Beta equation, resistance-temperature curves, calibration
- **SSR interfacing:** Zero-cross switching, DC control voltage, thermal management
- **Power supply design:** Isolated AC-DC conversion, noise filtering

**PCB Design (for future hardware work):**
- **High-voltage PCB layout:** IPC-2221 creepage/clearance standards for 230V AC
- **Thermal management:** Component placement, heatsinking, airflow

If you're unfamiliar with mains voltage work, **do not attempt hardware modifications**. Focus on simulation mode (`#define SIMULATE`) for firmware development.

## Important Notes

- The heater is currently **disabled** in code (line 147) as a safety measure
- I2C pins are explicitly set in setup(): Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL)
- BLE logging provides detailed sensor diagnostics including raw ADC, voltage, and calculated resistance
- Power optimization: WiFi stopped, BT classic disabled, only BLE active
