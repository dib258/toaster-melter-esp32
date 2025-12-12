# Firmware TODO: iOS App Integration

## Overview

This document lists the firmware modifications required in this Arduino/ESP32 project to enable full bidirectional BLE communication with the iOS companion app.

**Current State:** BLE transmission (TX) works - the ESP32 sends telemetry data. Reception (RX) is commented out and not implemented.

**Target State:** Full bidirectional communication with JSON protocol, command handling, and safety failsafes.

**Prerequisite:** The iOS app project documentation (`docs/ios-app-project/`) should be created before or during implementation. Key documents needed:
- `BLE-PROTOCOL-SPEC.md` - Define exact JSON message formats for commands/telemetry/acks
- `SAFETY-CONSIDERATIONS.md` - Document safety requirements (referenced as SCR-1, etc.)
- `APP-REQUIREMENTS.md` - iOS app functional requirements

**Note:** This TODO document includes inline protocol definitions. The separate spec documents are for cross-referencing and iOS developer handoff.

---

## Priority 1: Critical Safety Features

These features are MANDATORY before the iOS app can safely control the device.

### TASK 1: Implement BLE Safety Mechanisms

**Why:** Prevents runaway heating if iOS app crashes, phone backgrounded, or BLE disconnects.

**Design Philosophy:**
- The machine has a physical E-STOP button for true emergencies
- The firmware has a 10-minute overall timeout as ultimate failsafe
- BLE safety should be graceful, not disruptive to normal operation
- Temporary connection drops shouldn't abort a heating session

**Two-Layer BLE Safety:**
1. **Heartbeat Watchdog (when connected):** If no heartbeat received for 5 seconds while connected, trigger safe shutdown
2. **Disconnect Grace Period:** If BLE disconnects during heating, allow 60 seconds for reconnection before safe shutdown

**Implementation:**

**File: config.h**
Add constants:
```cpp
// BLE Safety
constexpr unsigned long BLE_HEARTBEAT_TIMEOUT_MS = 5000;   // 5 seconds while connected
constexpr unsigned long BLE_DISCONNECT_GRACE_MS = 60000;   // 60 seconds grace period on disconnect
```

**File: plastic-melter.ino**
Add global variables (near other globals, after line 21):
```cpp
unsigned long lastBLEHeartbeat = 0;      // Timestamp of last heartbeat from iOS
unsigned long bleDisconnectTime = 0;     // Timestamp when BLE disconnected (0 if connected)
bool wasHeatingOnDisconnect = false;     // Track if we were heating when disconnect occurred
```

**File: plastic-melter.ino**
Update `onConnect` callback in `MyServerCallbacks` class:
```cpp
void onConnect(BLEServer* pServer) {
    deviceConnected = true;
    lastBLEHeartbeat = millis();  // Initialize heartbeat timestamp
    bleDisconnectTime = 0;        // Clear disconnect timer
    wasHeatingOnDisconnect = false;
}
```

**File: plastic-melter.ino**
Update `onDisconnect` callback in `MyServerCallbacks` class:
```cpp
void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;

    // Track disconnect time if we were in an active heating state
    if (state == RUNNING || state == WARMUP) {
        bleDisconnectTime = millis();
        wasHeatingOnDisconnect = true;
    }

    pServer->startAdvertising();  // Restart advertising for reconnection
}
```

**File: plastic-melter.ino**
Add BLE safety checks in `loop()` function (before the main state switch):
```cpp
// ============== BLE SAFETY CHECKS ==============

// Safety Check 1: Heartbeat timeout while connected
if (deviceConnected && (state == RUNNING || state == WARMUP)) {
    if (millis() - lastBLEHeartbeat > BLE_HEARTBEAT_TIMEOUT_MS) {
        // No heartbeat received for 5 seconds - safe shutdown
        triggerBLESafetyShutdown("BLE TIMEOUT", "No heartbeat from app");
    }
}

// Safety Check 2: Disconnect grace period expired
if (!deviceConnected && wasHeatingOnDisconnect && bleDisconnectTime > 0) {
    if (millis() - bleDisconnectTime > BLE_DISCONNECT_GRACE_MS) {
        // 60 seconds since disconnect - safe shutdown
        triggerBLESafetyShutdown("BLE DISCONNECTED", "Reconnect timeout expired");
        wasHeatingOnDisconnect = false;  // Prevent repeated triggers
    }
}
```

**File: plastic-melter.ino**
Add helper function for safe shutdown (add before `setup()`):
```cpp
// Forward declarations for BLE command handling (defined later)
void handleBLECommand(const std::string& jsonString);
void sendBLEAck(int cmdId, bool success, const char* message);
void sendBLETelemetry();
void sendBLEConnectionInfo();

// BLE Safety shutdown - graceful, allows recovery after power cycle
void triggerBLESafetyShutdown(const char* title, const char* reason) {
    heaterWrite(false);
    state = ERROR;

    display.clearDisplay();
    display.setCursor(0, 0);
    display.println(title);
    display.println(reason);
    display.println("");
    display.println("Power cycle to reset");
    display.display();

    // Keep advertising so user can reconnect and see status
    // (but heater stays off until power cycle)
}
```

**Testing:**
1. **Heartbeat timeout test:**
   - Connect iOS app (or nRF Connect)
   - Start sending `{"id":1,"cmd":"heartbeat"}` every 2 seconds
   - Stop sending heartbeat
   - Verify ERROR state after 5 seconds
   - Verify heater disabled, display shows "BLE TIMEOUT"

2. **Disconnect grace period test:**
   - Connect and start heating
   - Disconnect BLE (turn off Bluetooth on phone)
   - Verify heating continues for up to 60 seconds
   - If not reconnected within 60s, verify safe shutdown
   - Verify display shows "BLE DISCONNECTED"

3. **Reconnection within grace period:**
   - Connect and start heating
   - Disconnect BLE
   - Reconnect within 60 seconds
   - Verify heating resumes normally (no shutdown)

---

## Priority 2: Enable Command Reception

### TASK 2: Enable RX Characteristic

**Why:** ESP32 must receive commands from iOS app (currently RX is commented out)

**File: plastic-melter.ino**

**Step 2.1:** Add BLE2902 include and enable TX notifications descriptor:
```cpp
// Add to includes at top of file:
#include <BLE2902.h>

// In setup(), after creating pTxCharacteristic, uncomment/add:
pTxCharacteristic->addDescriptor(new BLE2902());
```

**Note on BLE2902:** This descriptor (Client Characteristic Configuration Descriptor) allows the iOS app to enable/disable notifications. Some BLE stacks require it; iOS CoreBluetooth works without it but having it is best practice.

**Step 2.2:** Uncomment RX characteristic creation in `setup()`:
```cpp
BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID_RX,
    BLECharacteristic::PROPERTY_WRITE
);
pRxCharacteristic->setCallbacks(new MyRxCallbacks());
```

**Step 2.3:** Implement MyRxCallbacks class (add after `MyServerCallbacks` class):
```cpp
class MyRxCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
        std::string rxValue = pCharacteristic->getValue();

        if (rxValue.length() > 0) {
            // Reset heartbeat timestamp on ANY received command
            lastBLEHeartbeat = millis();

            // Handle the command
            handleBLECommand(rxValue);
        }
    }
};
```

**Testing:**
1. Use nRF Connect app to write to RX characteristic
2. Send simple test string: "test"
3. Verify ESP32 receives the data (add Serial.println for debugging)
4. Verify no crashes or hangs

---

### TASK 3: Implement Command Handler with JSON Parsing

**Why:** iOS app sends commands as JSON (see BLE-PROTOCOL-SPEC.md)

**Dependencies:**
Add ArduinoJson library to project:
- Via Arduino IDE: Tools → Manage Libraries → Search "ArduinoJson" → Install version 6.x
- Via PlatformIO: Add to `platformio.ini`: `lib_deps = bblanchon/ArduinoJson@^6.21.0`

**File: plastic-melter.ino**

Add ArduinoJson include at top (around line 4):
```cpp
#include <ArduinoJson.h>
```

Implement `handleBLECommand()` function (add before `setup()`, around line 85):
```cpp
void handleBLECommand(const std::string& jsonString) {
    // Parse JSON command
    StaticJsonDocument<256> cmdDoc;
    DeserializationError error = deserializeJson(cmdDoc, jsonString.c_str());

    if (error) {
        // Malformed JSON - send error response
        sendBLEAck(0, false, "Invalid JSON format");
        return;
    }

    // Extract command fields
    int cmdId = cmdDoc["id"] | 0;
    const char* cmd = cmdDoc["cmd"] | "";

    // Route to command handlers
    if (strcmp(cmd, "heartbeat") == 0) {
        handleHeartbeat(cmdId);
    }
    else if (strcmp(cmd, "emergency_stop") == 0) {
        handleEmergencyStop(cmdId);
    }
    else if (strcmp(cmd, "set_target_temp") == 0) {
        float value = cmdDoc["value"] | 0.0f;
        handleSetTargetTemp(cmdId, value);
    }
    else if (strcmp(cmd, "set_max_temp_safe") == 0) {
        float value = cmdDoc["value"] | 0.0f;
        handleSetMaxTempSafe(cmdId, value);
    }
    else if (strcmp(cmd, "set_pid_kp") == 0) {
        double value = cmdDoc["value"] | 0.0;
        handleSetPidKp(cmdId, value);
    }
    else if (strcmp(cmd, "set_pid_ki") == 0) {
        double value = cmdDoc["value"] | 0.0;
        handleSetPidKi(cmdId, value);
    }
    else if (strcmp(cmd, "set_pid_kd") == 0) {
        double value = cmdDoc["value"] | 0.0;
        handleSetPidKd(cmdId, value);
    }
    else if (strcmp(cmd, "reset_timeout") == 0) {
        handleResetTimeout(cmdId);
    }
    else {
        sendBLEAck(cmdId, false, "Unknown command");
    }
}
```

Add helper function for sending acknowledgments:
```cpp
void sendBLEAck(int cmdId, bool success, const char* message) {
    if (!deviceConnected) return;

    StaticJsonDocument<256> ackDoc;
    ackDoc["type"] = "ack";
    ackDoc["timestamp"] = millis();

    JsonObject data = ackDoc.createNestedObject("data");
    data["cmd_id"] = cmdId;
    data["status"] = success ? "ok" : "error";
    data["message"] = message;

    String jsonString;
    serializeJson(ackDoc, jsonString);

    pTxCharacteristic->setValue(jsonString.c_str());
    pTxCharacteristic->notify();
}
```

**Testing:**
1. Send JSON command via nRF Connect: `{"id":1,"cmd":"heartbeat"}`
2. Verify acknowledgment received: `{"type":"ack","data":{"cmd_id":1,"status":"ok",...}}`
3. Send invalid JSON: `{bad json`
4. Verify error response received
5. Test each command type

---

## Priority 3: Implement Command Handlers

### TASK 4: Create Individual Command Handlers

**File: plastic-melter.ino**

Add these handler functions (before `setup()`, around line 120):

```cpp
// Heartbeat command - just acknowledge (timestamp already updated in onWrite)
void handleHeartbeat(int cmdId) {
    sendBLEAck(cmdId, true, "Heartbeat received");
}

// Emergency stop - HIGHEST PRIORITY
void handleEmergencyStop(int cmdId) {
    heaterWrite(false);
    heating = false;
    state = ERROR;

    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("EMERGENCY STOP");
    display.println("Triggered via BLE");
    display.println("Power cycle to reset");
    display.display();

    sendBLEAck(cmdId, true, "Emergency stop executed");

    // Stop advertising
    pServer->getAdvertising()->stop();
}

// Set target temperature
void handleSetTargetTemp(int cmdId, float value) {
    // Validate range (see BLE-PROTOCOL-SPEC.md)
    if (value < 50.0f || value > 250.0f) {
        sendBLEAck(cmdId, false, "Target temp out of range (50-250C)");
        return;
    }

    // Additional check: cannot exceed max safe temp
    if (value > MAX_TEMP_SAFE_TESTING) {
        sendBLEAck(cmdId, false, "Target exceeds max safe limit");
        return;
    }

    // Apply change (modify global setpoint variable)
    setpoint = value;

    char msg[64];
    snprintf(msg, sizeof(msg), "Target temp set to %.1fC", value);
    sendBLEAck(cmdId, true, msg);
}

// Set max safe temperature
void handleSetMaxTempSafe(int cmdId, float value) {
    // Validate range
    if (value < 50.0f || value > 100.0f) {
        sendBLEAck(cmdId, false, "Max safe temp out of range (50-100C)");
        return;
    }

    // Note: MAX_TEMP_SAFE_TESTING is const, so we need a runtime variable
    // This requires creating a new global variable or modifying config.h
    // For now, document that this needs architecture decision

    sendBLEAck(cmdId, false, "Not implemented - requires runtime config");
}

// Set PID Kp
void handleSetPidKp(int cmdId, double value) {
    if (value < 0.1 || value > 10.0) {
        sendBLEAck(cmdId, false, "PID Kp out of range (0.1-10.0)");
        return;
    }

    myPID.SetTunings(value, myPID.GetKi(), myPID.GetKd());

    char msg[64];
    snprintf(msg, sizeof(msg), "PID Kp set to %.2f", value);
    sendBLEAck(cmdId, true, msg);
}

// Set PID Ki
void handleSetPidKi(int cmdId, double value) {
    if (value < 0.1 || value > 10.0) {
        sendBLEAck(cmdId, false, "PID Ki out of range (0.1-10.0)");
        return;
    }

    myPID.SetTunings(myPID.GetKp(), value, myPID.GetKd());

    char msg[64];
    snprintf(msg, sizeof(msg), "PID Ki set to %.2f", value);
    sendBLEAck(cmdId, true, msg);
}

// Set PID Kd
void handleSetPidKd(int cmdId, double value) {
    if (value < 0.1 || value > 5.0) {
        sendBLEAck(cmdId, false, "PID Kd out of range (0.1-5.0)");
        return;
    }

    myPID.SetTunings(myPID.GetKp(), myPID.GetKi(), value);

    char msg[64];
    snprintf(msg, sizeof(msg), "PID Kd set to %.2f", value);
    sendBLEAck(cmdId, true, msg);
}

// Reset timeout
void handleResetTimeout(int cmdId) {
    if (state != RUNNING) {
        sendBLEAck(cmdId, false, "Can only reset timeout in RUNNING state");
        return;
    }

    runStart = millis();  // Reset the runtime counter
    sendBLEAck(cmdId, true, "Timeout reset");
}
```

**Important Note on MAX_TEMP_SAFE_TESTING:**
Currently `MAX_TEMP_SAFE_TESTING` is a compile-time constant in config.h. To allow runtime changes via BLE, you need to either:
- **Option A:** Create a runtime variable `float g_maxTempSafe = MAX_TEMP_SAFE_TESTING;` and use that in heater control logic
- **Option B:** Document that max safe temp requires recompile and upload
- **Recommended:** Option A for flexibility

**Testing:**
1. Test each command individually via nRF Connect
2. Verify range validation (send out-of-range values, expect error acks)
3. Verify PID changes take effect (observe temperature control behavior)
4. Test emergency stop (verify heater off, ERROR state)
5. Test reset timeout (verify runtime counter resets)

---

## Priority 4: Convert Telemetry to JSON

### TASK 5: Replace sendBLELog with Structured JSON Telemetry

**Why:** iOS app expects JSON format (see BLE-PROTOCOL-SPEC.md telemetry format)

**File: plastic-melter.ino**

**Step 5.0:** Add global variables for ADC diagnostics (near other globals):
```cpp
// ADC diagnostic values (updated each loop, used by telemetry)
int g_rawADC = 0;
float g_voltage = 0.0f;
float g_resistance = 0.0f;
bool g_heating = false;  // Current heating state for telemetry
```

**Step 5.1:** Create new `sendBLETelemetry()` function (add before `setup()`):

```cpp
void sendBLETelemetry() {
    if (!deviceConnected) return;

    StaticJsonDocument<512> telemetryDoc;

    telemetryDoc["type"] = "telemetry";
    telemetryDoc["timestamp"] = millis();

    JsonObject data = telemetryDoc.createNestedObject("data");
    data["temp_c"] = inputTemp;
    data["heating"] = g_heating;

    // State to string
    const char* stateStr = "UNKNOWN";
    switch (state) {
        case WARMUP: stateStr = "WARMUP"; break;
        case RUNNING: stateStr = "RUNNING"; break;
        case TIMEOUT: stateStr = "TIMEOUT"; break;
        case ERROR: stateStr = "ERROR"; break;
    }
    data["state"] = stateStr;

    data["pid_output"] = (int)pidOutput;
    data["runtime_sec"] = (millis() - runStart) / 1000;
    data["adc_raw"] = g_rawADC;
    data["voltage_v"] = g_voltage;
    data["resistance_ohm"] = (int)g_resistance;

    String jsonString;
    serializeJson(telemetryDoc, jsonString);

    pTxCharacteristic->setValue(jsonString.c_str());
    pTxCharacteristic->notify();
}
```

**Step 5.2:** Update `loop()` to populate global diagnostic variables (replace local variable declarations):
```cpp
// In loop(), replace local rawADC/voltage/resistance declarations with:
inputTemp = readTemperature();

// Update global ADC diagnostics for telemetry
g_rawADC = analogRead(PIN_NTC);
g_voltage = g_rawADC * (3.3 / 4095.0);
g_resistance = (NTC_SERIES_OHMS * g_voltage) / (3.3 - g_voltage);
```

**Step 5.3:** Remove old `sendBLELog()` calls in `loop()` and add telemetry call:
```cpp
// At end of loop(), before delay():
// Remove: sendBLELog(String("Raw ADC: ") + rawADC + ...);
// Remove: sendBLELog(String("Heating: ") + heating + ...);

// Add: Update heating state and send telemetry
g_heating = heating;  // Update global for telemetry
sendBLETelemetry();
```

**Step 5.4:** Update `onConnect` callback (merge with Task 1 changes):
```cpp
void onConnect(BLEServer* pServer) {
    deviceConnected = true;
    lastBLEHeartbeat = millis();       // From Task 1
    bleDisconnectTime = 0;             // From Task 1
    wasHeatingOnDisconnect = false;    // From Task 1

    // Send connection message with current config (slight delay for stability)
    delay(100);
    sendBLEConnectionInfo();
}

void sendBLEConnectionInfo() {
    if (!deviceConnected) return;

    StaticJsonDocument<512> connDoc;
    connDoc["type"] = "connection";
    connDoc["timestamp"] = millis();

    JsonObject data = connDoc.createNestedObject("data");
    data["firmware_version"] = "1.0.0";
    data["device_id"] = "ESP32-PlasticMelter";

    JsonObject config = data.createNestedObject("config");
    config["target_temp"] = setpoint;
    config["max_temp_safe"] = MAX_TEMP_SAFE_TESTING;
    config["pid_kp"] = myPID.GetKp();
    config["pid_ki"] = myPID.GetKi();
    config["pid_kd"] = myPID.GetKd();
    config["timeout_ms"] = TIMEOUT_MS;
    config["warmup_ms"] = WARMUP_MS;

    String jsonString;
    serializeJson(connDoc, jsonString);

    pTxCharacteristic->setValue(jsonString.c_str());
    pTxCharacteristic->notify();
}
```

**Testing:**
1. Connect with nRF Connect
2. Enable notifications on TX characteristic
3. Verify JSON format received (not plain text)
4. Verify all fields present in telemetry
5. Verify connection message received on connect
6. Parse JSON on receiving end to validate structure

---

## Priority 5: Dynamic Configuration (Optional but Recommended)

### TASK 6: Create Runtime Configuration System

**Why:** Allows iOS app to change parameters without recompiling firmware

**Current Issue:** Many config values are `constexpr` in config.h (compile-time constants)

**Solution:** Create runtime configuration structure

**New File: dynamic_config.h**
```cpp
#ifndef DYNAMIC_CONFIG_H
#define DYNAMIC_CONFIG_H

#include "config.h"

struct DynamicConfig {
    // Runtime values that can be changed via BLE
    float targetTemp;
    float maxTempSafe;
    double pidKp;
    double pidKi;
    double pidKd;
    unsigned long timeoutMs;

    // Initialize with default values from config.h
    void loadDefaults() {
        targetTemp = TARGET_TEMP;
        maxTempSafe = MAX_TEMP_SAFE_TESTING;
        pidKp = PID_KP;
        pidKi = PID_KI;
        pidKd = PID_KD;
        timeoutMs = TIMEOUT_MS;
    }

    // Validate and apply a parameter change
    bool setTargetTemp(float value) {
        if (value < 50.0f || value > 250.0f) return false;
        if (value > maxTempSafe) return false;  // Cannot exceed safety cap
        targetTemp = value;
        return true;
    }

    bool setMaxTempSafe(float value) {
        if (value < 50.0f || value > 100.0f) return false;
        maxTempSafe = value;
        return true;
    }

    bool setPidKp(double value) {
        if (value < 0.1 || value > 10.0) return false;
        pidKp = value;
        return true;
    }

    bool setPidKi(double value) {
        if (value < 0.1 || value > 10.0) return false;
        pidKi = value;
        return true;
    }

    bool setPidKd(double value) {
        if (value < 0.1 || value > 5.0) return false;
        pidKd = value;
        return true;
    }

    bool setTimeout(unsigned long value) {
        if (value < 60000 || value > 600000) return false;  // 1-10 minutes
        timeoutMs = value;
        return true;
    }
};

// Global instance
extern DynamicConfig g_config;

#endif
```

**File: plastic-melter.ino**
Add at top (with other globals, around line 44):
```cpp
#include "dynamic_config.h"
DynamicConfig g_config;
```

In `setup()` (around line 100):
```cpp
// Initialize dynamic configuration
g_config.loadDefaults();
```

**Modify command handlers to use `g_config`:**
```cpp
void handleSetTargetTemp(int cmdId, float value) {
    if (g_config.setTargetTemp(value)) {
        setpoint = g_config.targetTemp;  // Apply to PID
        char msg[64];
        snprintf(msg, sizeof(msg), "Target temp set to %.1fC", value);
        sendBLEAck(cmdId, true, msg);
    } else {
        sendBLEAck(cmdId, false, "Invalid target temp");
    }
}
```

**Modify heater control logic to use `g_config.maxTempSafe`:**
```cpp
// In loop(), around line 150
if (inputTemp >= g_config.maxTempSafe) {
    heating = false;  // Safety cutoff
} else {
    heating = (pidOutput > now - windowStartTime);
}
```

**Testing:**
1. Change target temp via BLE command
2. Verify new target applied to PID controller
3. Change max safe temp via BLE
4. Verify safety cutoff uses new value
5. Change PID parameters and observe control behavior

---

## Testing Strategy

### Phase 1: BLE Communication (No Heating)
**Goal:** Verify bidirectional BLE works without enabling heater

**Safety:** Keep heater disabled (`heaterWrite(false)` hardcoded)

**Tests:**
1. ✅ Connect with nRF Connect app
2. ✅ Verify TX telemetry received (JSON format)
3. ✅ Send RX commands (heartbeat, set_target_temp, etc.)
4. ✅ Verify acknowledgments received
5. ✅ Verify command parsing works (check Serial output)
6. ✅ Test heartbeat timeout (stop sending, verify ERROR state)
7. ✅ Test emergency stop command
8. ✅ Test malformed JSON handling (should not crash)

### Phase 2: Command Integration (Still No Heating)
**Goal:** Verify commands actually change system behavior

**Tests:**
1. ✅ Send set_target_temp, verify `setpoint` variable changes
2. ✅ Send PID commands, verify `myPID.GetKp/Ki/Kd()` values change
3. ✅ Send reset_timeout, verify `runStart` timestamp resets
4. ✅ Verify range validation (send out-of-range values)

### Phase 3: Heater Control with BLE (50°C Testing)
**Goal:** Enable heater with 50°C safety cap, test full integration

**Safety:** Keep `MAX_TEMP_SAFE_TESTING = 50.0f`

**Tests:**
1. ✅ Re-enable heater control logic
2. ✅ Monitor temperature via BLE telemetry
3. ✅ Send target temp command (e.g., 45°C)
4. ✅ Verify heating starts and reaches target
5. ✅ Test emergency stop during heating
6. ✅ Test heartbeat timeout during heating (critical!)
7. ✅ Verify 50°C safety cap works

### Phase 4: iOS App Integration
**Goal:** Test with actual iOS app (once developed)

**Tests:**
1. ✅ Connect iOS app to ESP32
2. ✅ Verify real-time temperature display updates
3. ✅ Adjust target temperature from app
4. ✅ Verify PID tuning controls work
5. ✅ Test emergency stop button
6. ✅ Background iOS app - verify heartbeat timeout triggers
7. ✅ Force-quit iOS app - verify safety shutdown
8. ✅ Walk out of BLE range - verify shutdown

---

## Code Organization Recommendations

### Current Structure (Single File)
All code is in `plastic-melter.ino` - this works but is getting large.

### Recommended Structure (Modular)
**Option A: Keep single file but organize with regions:**
```cpp
// ============== INCLUDES ==============
// ============== CONFIGURATION ==============
// ============== GLOBAL VARIABLES ==============
// ============== BLE CALLBACKS ==============
// ============== COMMAND HANDLERS ==============
// ============== HELPER FUNCTIONS ==============
// ============== SETUP ==============
// ============== MAIN LOOP ==============
```

**Option B: Split into modules (more files):**
- `plastic-melter.ino` - Main setup/loop
- `ble_server.h/cpp` - BLE server, callbacks, command handlers
- `ble_protocol.h/cpp` - JSON serialization/deserialization
- `dynamic_config.h/cpp` - Runtime configuration
- Existing: `config.h`, `adc.h/cpp`, `heater.h/cpp`, `display.h/cpp`

**Recommendation:** Start with Option A (single file with comments), move to Option B if file exceeds ~500 lines.

---

## Dependencies Summary

### Required Libraries (Add to Project)
1. **ArduinoJson** (v6.x) - JSON parsing and generation
   - Arduino IDE: Library Manager → Search "ArduinoJson"
   - PlatformIO: `lib_deps = bblanchon/ArduinoJson@^6.21.0`

### Existing Libraries (Already Used)
- Wire.h - I2C communication
- Adafruit_GFX.h - Graphics library
- Adafruit_SSD1306.h - OLED display driver
- BLEDevice.h - ESP32 BLE stack
- BLEServer.h - BLE server
- BLEUtils.h - BLE utilities
- BLE2902.h - BLE descriptor (needs to be uncommented/added)
- PID_v1.h - PID controller

**Note on PID_v1 Getter Methods:**
Task 4 uses `myPID.GetKp()`, `myPID.GetKi()`, `myPID.GetKd()`. These methods exist in PID_v1 library versions 1.2.0+. Verify your installed version supports them:
- Arduino IDE: Check Library Manager for PID by Brett Beauregard
- If getters unavailable, store PID values in separate global variables when setting them

---

## Estimated Implementation Time

| Task | Estimated Time | Priority |
|------|----------------|----------|
| Task 1: BLE Safety Mechanisms | 1-2 hours | 🔴 Critical |
| Task 2: Enable RX Characteristic | 30 minutes | 🔴 Critical |
| Task 3: Command Handler with JSON | 2-3 hours | 🔴 Critical |
| Task 4: Individual Command Handlers | 2-3 hours | 🟡 High |
| Task 5: JSON Telemetry | 1-2 hours | 🟡 High |
| Task 6: Dynamic Configuration | 2-3 hours | 🟢 Optional |
| Testing Phase 1 | 2-3 hours | 🔴 Critical |
| Testing Phase 2 | 1-2 hours | 🟡 High |
| Testing Phase 3 | 2-3 hours | 🔴 Critical |
| **TOTAL** | **14-24 hours** | |

---

## Success Criteria

The firmware modifications will be considered complete when:

✅ **BLE Bidirectional:** RX and TX both working with JSON protocol
✅ **Heartbeat Watchdog:** Heater stops within 5 seconds if no heartbeat
✅ **Command Handling:** All 8 commands implemented and tested
✅ **Range Validation:** Out-of-range values rejected with error acks
✅ **Emergency Stop:** Works reliably, heater off within 100ms
✅ **Telemetry:** JSON format matches BLE-PROTOCOL-SPEC.md exactly
✅ **Connection Message:** Sent on connect with current config
✅ **No Crashes:** Handles malformed JSON, invalid commands gracefully
✅ **50°C Testing:** Full operation tested with safety cap at 50°C
✅ **iOS Integration:** Works with actual iOS app (when developed)

---

## Implementation Order

**Recommended sequence for implementing tasks:**

1. **FIRST:** Task 1 (BLE Safety Mechanisms) - Safety critical (heartbeat + disconnect grace period)
2. **SECOND:** Task 2 (Enable RX) - Enables command reception + BLE2902 descriptor
3. **THIRD:** Task 3 (Command Handler) - Core command routing with JSON
4. **FOURTH:** Task 4 (Command Handlers) - Individual command logic
5. **FIFTH:** Task 5 (JSON Telemetry) - Complete bidirectional protocol
6. **SIXTH:** Testing Phase 1 & 2 - Validate without heating
7. **SEVENTH:** Testing Phase 3 - Enable heating with 50°C cap
8. **OPTIONAL:** Task 6 (Dynamic Config) - After basic functionality proven

**Rationale:** Safety features first, then communication infrastructure, then control features, then testing.

**Important:** Test both heartbeat timeout AND disconnect grace period before enabling heater control.

---

## Notes and Warnings

### ⚠️ Safety Warnings

1. **Test BLE Safety Mechanisms First:** Before enabling heater control with BLE commands, thoroughly test:
   - Heartbeat timeout (5 seconds while connected)
   - Disconnect grace period (60 seconds reconnection window)
   - Both should trigger safe shutdown correctly

2. **Keep 50°C Safety Cap:** Do not increase `MAX_TEMP_SAFE_TESTING` until all BLE safety mechanisms are proven reliable in multiple test sessions.

3. **Physical E-STOP:** Remember the machine has a physical emergency stop button. BLE safety is a software layer; the E-STOP is the ultimate failsafe.

4. **Emergency Stop Testing:** Verify emergency stop command works from iOS app, nRF Connect, and during active heating.

5. **BLE Disconnect Scenarios:** Test disconnect scenarios: app crash, phone backgrounded, out of BLE range, explicit disconnect. The 60-second grace period should handle brief interruptions gracefully.

### 📝 Implementation Notes

1. **JSON Library Memory:** ArduinoJson uses stack memory. `StaticJsonDocument<512>` allocates 512 bytes. ESP32 has plenty of RAM, but monitor usage if adding more complex messages.

2. **BLE MTU:** Default BLE MTU is 23 bytes (BLE 4.0). ESP32 supports MTU negotiation up to 517 bytes. If JSON messages exceed MTU, they'll be fragmented automatically by BLE stack.

3. **Command Rate Limiting:** Consider adding rate limiting if iOS app sends commands too rapidly (e.g., max 10 commands/second). Current implementation has no rate limiting.

4. **PID Tuning Access:** Exposing PID parameters via BLE is powerful but dangerous if misused. Consider adding confirmation requirement in iOS app UI.

5. **Persistence:** Current implementation doesn't persist configuration changes to EEPROM/flash. Settings reset on power cycle. Add EEPROM storage if persistence needed.

### 🔧 Debugging Tips

1. **Use Serial Output:** Add `Serial.println()` in command handlers to debug received commands:
   ```cpp
   Serial.print("Received command: ");
   Serial.println(cmd);
   ```

2. **JSON Validation:** Use https://arduinojson.org/v6/assistant/ to validate JSON schemas and estimate memory usage.

3. **nRF Connect:** Essential tool for BLE debugging. Download for iOS/Android. Can send/receive raw BLE data before iOS app is ready.

4. **BLE Sniffer:** For advanced debugging, use Nordic nRF52840 dongle with Wireshark to capture BLE packets.

---

## Related Documentation

**Before implementing, read:**
- `docs/ios-app-project/BLE-PROTOCOL-SPEC.md` - Complete protocol specification
- `docs/ios-app-project/SAFETY-CONSIDERATIONS.md` - Safety requirements
- `docs/ios-app-project/APP-REQUIREMENTS.md` - iOS app expectations

**After implementing, update:**
- `CLAUDE.md` - Document new BLE command handling architecture
- `README.md` - Update project status section

---

## Questions or Issues?

If you encounter issues during implementation:

1. **JSON Parsing Errors:** Check ArduinoJson version (requires v6.x, not v5 or v7)
2. **BLE Connection Drops:** Increase `BLE_HEARTBEAT_TIMEOUT_MS` or `BLE_DISCONNECT_GRACE_MS` temporarily for debugging
3. **Memory Issues:** Reduce `StaticJsonDocument` sizes or switch to `DynamicJsonDocument`
4. **PID Instability:** After remote PID tuning, test extensively at 50°C before increasing temperature
5. **Spurious Safety Shutdowns:** If disconnect grace period triggers too often, consider increasing `BLE_DISCONNECT_GRACE_MS` (default 60 seconds)

---

## Revision History

| Version | Date | Changes |
|---------|------|---------|
| 1.0 | 2025-01-XX | Initial firmware TODO specification |
| 1.1 | 2025-12-11 | Added BLE disconnect grace period (60s), fixed variable scope issues, added forward declarations, BLE2902 descriptor, PID getter notes |
