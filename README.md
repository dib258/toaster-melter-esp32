# Toaster Melter: PET Plastic Bottle Reprocessor

A DIY ESP32-based temperature controller that repurposes salvaged toaster heating elements to safely soften PET plastic bottles for reprocessing.

## Overview

PET (polyethylene terephthalate) plastic bottles can be heated to their softening range (165-185°C) to become pliable for reshaping—potentially including conversion to 3D printer filament. This project provides precise, safe temperature control using readily available components.

### Key Features

- **PID Temperature Control**: Maintains precise temperature within target range
- **Multiple Safety Layers**: Hardware E-STOP, thermal fuse, software timeout, watchdog
- **Real-time Monitoring**: OLED display shows temperature and runtime
- **BLE Debug Logging**: Remote diagnostics via Bluetooth Low Energy
- **V-shaped Heating Chamber**: Two toaster elements provide uniform heating

## Hardware Components

- **ESP32 DevKitC** - Main microcontroller
- **2× Toaster heating elements** (~400W each, salvaged)
- **SSR-40DA Solid State Relay** - Heater switching
- **10kΩ NTC Thermistor** (Beta 3950) - Temperature sensing
- **SSD1306 OLED Display** (128×64, I²C) - User interface
- **HLK-PM01 Power Supply** (230V AC → 5V DC isolated)
- **Safety components**: Thermal fuse (192°C), slow-blow fuse (4A), E-STOP button, MOV varistor

## Safety Architecture

This project works with **mains voltage (230V AC)** and **high temperatures (185°C)**. Multiple independent safety layers protect against fire and injury:

| Safety Layer | Type | Protection |
|--------------|------|------------|
| E-STOP button (NC) | Hardware | Immediate mains disconnection |
| Thermal fuse (192°C) | Hardware | Physical circuit break at temperature limit |
| Slow-blow fuse (4A) | Hardware | Overcurrent protection |
| Software timeout (10 min) | Firmware | Non-resettable timer |
| ESP32 watchdog | Firmware | Automatic reset if system hangs |
| MOV varistor | Hardware | Surge protection |

⚠️ **WARNING**: The E-STOP and thermal fuse operate independently of all electronics. If the ESP32 fails, these hardware safeguards still protect against dangerous conditions.

## Getting Started

### Prerequisites

- Arduino IDE or PlatformIO
- ESP32 board support installed
- Required libraries (see Dependencies section)
- **Electrical safety knowledge** for mains voltage work

### Installation

1. Clone this repository
2. Install required Arduino libraries via Library Manager:
   - Adafruit_GFX
   - Adafruit_SSD1306
   - PID_v1
   - SmoothThermistor

3. Configure hardware settings in `config.h`:
   - Pin assignments
   - Temperature target (default: 175°C)
   - PID tuning parameters
   - Thermistor calibration values

4. Upload to ESP32 via Arduino IDE or PlatformIO

### Testing Without Hardware

For development and testing, enable simulation mode:
```cpp
// In config.h, uncomment:
#define SIMULATE
```
This generates a fake temperature ramp (25°C → 190°C) without requiring actual hardware.

## Configuration

### Temperature Settings

Edit `config.h` to adjust operating parameters:

```cpp
constexpr float TARGET_TEMP = 175.0f;   // Target temperature (°C)
constexpr unsigned long WARMUP_MS = 30000UL;  // Warmup period
constexpr unsigned long TIMEOUT_MS = 600000UL; // 10-minute safety timeout
```

### PID Tuning

Modify PID constants in `config.h` for your specific heating setup:

```cpp
constexpr double PID_KP = 2.0;  // Proportional gain
constexpr double PID_KI = 5.0;  // Integral gain
constexpr double PID_KD = 1.0;  // Derivative gain
```

### Display I2C Address

If your OLED uses address 0x3D instead of 0x3C:
```cpp
constexpr uint8_t OLED_I2C_ADDR = 0x3D;
```

## Operating Instructions

1. **Power on** the system
2. **Warmup phase** (30 seconds): Display shows countdown, heating disabled
3. **Running phase**: PID controller maintains target temperature
4. **Monitor**: Display shows current temperature, runtime, and heating status
5. **Emergency stop**: Press E-STOP button for immediate shutdown
6. **Automatic timeout**: System stops after 10 minutes and requires power cycle

### BLE Debug Logging

Connect to "ToasterMelterDebug" using a BLE terminal app (e.g., nRF Connect) to view:
- Raw ADC values
- Calculated voltage and resistance
- Temperature readings
- System state
- PID output values

## System States

- **WARMUP**: 30-second safety period before heating begins
- **RUNNING**: Normal PID temperature control active
- **TIMEOUT**: Safety cutoff after 10 minutes
- **ERROR**: Hardware initialization failure or sensor error

## Project Status

### Completed
- ✅ Firmware implementation with PID control
- ✅ Temperature sensing and display
- ✅ BLE debugging system
- ✅ Safety timeout and error handling
- ✅ Electrical schematic (KiCad v9)

### Current Work
- 🔧 Heater control currently disabled in code (safety precaution)
- 🔧 PCB layout with proper mains creepage/clearance
- 🔧 PID parameter tuning

### Planned
- 📋 Physical enclosure design
- 📋 Integration testing with full hardware
- 📋 Production assembly

## Important Notes

⚠️ **The heater is currently disabled in the code** (plastic-melter.ino:147) as a safety measure during development. To enable:

```cpp
// Replace line 147:
heating = (pidOutput > now - windowStartTime);
// heating = false;  // Remove this line
```

## Documentation

- **[CLAUDE.md](CLAUDE.md)** - Detailed development guide and code architecture
- **[PROJECT-OVERVIEW.md](PROJECT-OVERVIEW.md)** - Complete project documentation, motivation, and technical specifications
- **Kicad-README.md** - Schematic documentation

## Safety Disclaimer

⚠️ **This project involves mains voltage (230V AC) and high temperatures (185°C+)**

**Only build and operate this device if you have:**
- Appropriate electrical safety knowledge
- Understanding of mains voltage hazards
- Proper safety equipment (insulated tools, safety glasses)
- RCD/GFCI protection during testing

**Safety requirements:**
- Use RCD/GFCI protection during all testing and operation
- Maintain proper isolation when working on the circuit
- Bond all exposed metal to protective earth
- Follow local electrical codes and regulations
- **Never operate unattended**
- Keep fire extinguisher nearby during operation

## License

[Specify your license here]

## Contributing

Contributions are welcome! Please ensure any modifications maintain or improve the safety architecture.

## Acknowledgments

This project builds on the work of the maker community in plastic recycling and repurposing. Special thanks to the Precious Plastic project for inspiration in plastic reprocessing techniques.
