// ============== INCLUDES ==============
#include "config.h"
#include "adc.h"
#include "heater.h"
#include "display.h"
#include <PID_v1.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_bt.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <ArduinoJson.h>

// ============== BLE CONFIGURATION ==============
#define SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"  // Nordic UART Service
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// ============== GLOBAL VARIABLES ==============
// BLE server
BLEServer *pServer = NULL;
BLECharacteristic *pTxCharacteristic = NULL;
bool deviceConnected = false;

// BLE Safety (Task 1)
unsigned long lastBLEHeartbeat = 0;      // Timestamp of last heartbeat from iOS
unsigned long bleDisconnectTime = 0;     // Timestamp when BLE disconnected (0 if connected)
bool wasHeatingOnDisconnect = false;     // Track if we were heating when disconnect occurred

// ADC diagnostic values (Task 5 - updated each loop, used by telemetry)
int g_rawADC = 0;
float g_voltage = 0.0f;
float g_resistance = 0.0f;
bool g_heating = false;  // Current heating state for telemetry

// System state
enum SystemState { WARMUP, RUNNING, TIMEOUT, ERROR };
double setpoint = TARGET_TEMP;
double inputTemp;
double pidOutput;
PID myPID(&inputTemp, &pidOutput, &setpoint, PID_KP, PID_KI, PID_KD, DIRECT);

unsigned long runStart;
unsigned long windowStartTime;
SystemState state = WARMUP;
unsigned long warmupEnd;

// ============== FORWARD DECLARATIONS ==============
void handleBLECommand(const std::string& jsonString);
void sendBLEAck(int cmdId, bool success, const char* message);
void sendBLETelemetry();
void sendBLEConnectionInfo();
void triggerBLESafetyShutdown(const char* title, const char* reason);

// Command handlers
void handleHeartbeat(int cmdId);
void handleEmergencyStop(int cmdId);
void handleSetTargetTemp(int cmdId, float value);
void handleSetMaxTempSafe(int cmdId, float value);
void handleSetPidKp(int cmdId, double value);
void handleSetPidKi(int cmdId, double value);
void handleSetPidKd(int cmdId, double value);
void handleResetTimeout(int cmdId);

// ============== BLE SAFETY SHUTDOWN ==============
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

// ============== BLE CALLBACKS ==============
class MyServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
        deviceConnected = true;
        lastBLEHeartbeat = millis();       // Initialize heartbeat timestamp
        bleDisconnectTime = 0;             // Clear disconnect timer
        wasHeatingOnDisconnect = false;

        // Send connection message with current config (slight delay for stability)
        delay(100);
        sendBLEConnectionInfo();
    }

    void onDisconnect(BLEServer* pServer) {
        deviceConnected = false;

        // Track disconnect time if we were in an active heating state
        if (state == RUNNING || state == WARMUP) {
            bleDisconnectTime = millis();
            wasHeatingOnDisconnect = true;
        }

        pServer->startAdvertising();  // Restart advertising for reconnection
    }
};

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

// ============== BLE ACKNOWLEDGMENT ==============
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

// ============== BLE TELEMETRY ==============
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
    config["pid_kp"] = PID_KP;  // Using constants since PID_v1 getters may not be available
    config["pid_ki"] = PID_KI;
    config["pid_kd"] = PID_KD;
    config["timeout_ms"] = TIMEOUT_MS;
    config["warmup_ms"] = WARMUP_MS;

    String jsonString;
    serializeJson(connDoc, jsonString);

    pTxCharacteristic->setValue(jsonString.c_str());
    pTxCharacteristic->notify();
}

// ============== COMMAND HANDLER ==============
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

// ============== INDIVIDUAL COMMAND HANDLERS ==============

// Heartbeat command - just acknowledge (timestamp already updated in onWrite)
void handleHeartbeat(int cmdId) {
    sendBLEAck(cmdId, true, "Heartbeat received");
}

// Emergency stop - HIGHEST PRIORITY
void handleEmergencyStop(int cmdId) {
    heaterWrite(false);
    g_heating = false;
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
    // Validate range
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

    // Note: MAX_TEMP_SAFE_TESTING is const, so runtime changes are not supported
    // Would require Task 6 (Dynamic Config) implementation
    sendBLEAck(cmdId, false, "Not implemented - requires runtime config");
}

// Set PID Kp
void handleSetPidKp(int cmdId, double value) {
    if (value < 0.1 || value > 10.0) {
        sendBLEAck(cmdId, false, "PID Kp out of range (0.1-10.0)");
        return;
    }

    // Note: Using SetTunings with current values for Ki and Kd
    // PID_v1 GetKp/Ki/Kd may not be available in all versions
    myPID.SetTunings(value, PID_KI, PID_KD);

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

    myPID.SetTunings(PID_KP, value, PID_KD);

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

    myPID.SetTunings(PID_KP, PID_KI, value);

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

// ============== SETUP ==============
void setup() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    adcInit();
    heaterInit(PIN_SSR);
    if (!displayInit()) {
        state = ERROR;
    }

    // BLE initialization
    BLEDevice::init("ToasterMelterDebug");
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());
    BLEService *pService = pServer->createService(SERVICE_UUID);

    // TX Characteristic (notifications to iOS app)
    pTxCharacteristic = pService->createCharacteristic(
        CHARACTERISTIC_UUID_TX,
        BLECharacteristic::PROPERTY_NOTIFY
    );
    pTxCharacteristic->addDescriptor(new BLE2902());

    // RX Characteristic (commands from iOS app)
    BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
        CHARACTERISTIC_UUID_RX,
        BLECharacteristic::PROPERTY_WRITE
    );
    pRxCharacteristic->setCallbacks(new MyRxCallbacks());

    pService->start();
    pServer->getAdvertising()->start();

    // Disable WiFi to save power
    WiFi.mode(WIFI_OFF);
    esp_wifi_stop();

    // Initialize PID
    myPID.SetMode(AUTOMATIC);
    myPID.SetOutputLimits(0, WINDOW_SIZE_MS);

    // Initialize timing
    runStart = millis();
    windowStartTime = millis();
    warmupEnd = millis() + WARMUP_MS;
}

// ============== MAIN LOOP ==============
void loop() {
    // Read temperature and update ADC diagnostics
    inputTemp = readTemperature();
    g_rawADC = analogRead(PIN_NTC);
    g_voltage = g_rawADC * (3.3 / 4095.0);
    g_resistance = (NTC_SERIES_OHMS * g_voltage) / (3.3 - g_voltage);

    unsigned long now = millis();
    unsigned long runtimeMs = now - runStart;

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

    // ============== TIMEOUT CHECK ==============
    if (runtimeMs > TIMEOUT_MS) {
        heaterWrite(false);
        displayError("Timeout! Reset device.");
        state = TIMEOUT;
        delay(1000);
        return;
    }

    // ============== STATE MACHINE ==============
    bool heating = false;

    switch (state) {
        case WARMUP:
            heaterWrite(false);
            if (now >= warmupEnd) {
                state = RUNNING;
            }
            displayUpdate(inputTemp, runtimeMs / 1000, heating, true);
            break;

        case RUNNING:
            // NTC check only after warmup
            if (inputTemp < -10.0 || inputTemp > 300.0) {
                heaterWrite(false);
                displayError("NTC Error! Check wiring.");
                state = ERROR;
                delay(1000);
                return;
            }
            myPID.Compute();
            if (now - windowStartTime > WINDOW_SIZE_MS) windowStartTime += WINDOW_SIZE_MS;

            // Safety cap: disable heating if temperature reaches test limit
            if (inputTemp >= MAX_TEMP_SAFE_TESTING) {
                heating = false;  // Safety cutoff
            } else {
                heating = (pidOutput > now - windowStartTime);  // Normal PID control
            }

            heaterWrite(heating);
            displayUpdate(inputTemp, runtimeMs / 1000, heating);
            break;

        default:
            heaterWrite(false);
            break;
    }

    // ============== BLE TELEMETRY ==============
    g_heating = heating;  // Update global for telemetry
    sendBLETelemetry();

    delay(200);  // Keeps loop under watchdog limit
}
