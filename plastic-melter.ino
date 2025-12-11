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

#define SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"  // Nordic UART Service
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// Bluetooth BLE Serial Log server
BLEServer *pServer = NULL;
BLECharacteristic *pTxCharacteristic = NULL;
bool deviceConnected = false;

// Helper to send logs over BLE (if connected)
void sendBLELog(String msg) {
  if (deviceConnected && pTxCharacteristic != NULL) {
        pTxCharacteristic->setValue((uint8_t*)msg.c_str(), msg.length());
        pTxCharacteristic->notify();
        delay(10);  // Avoid congestion
    }
}

class MyServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
        deviceConnected = true;
        sendBLELog("BLE Connected");
    };
    void onDisconnect(BLEServer* pServer) {
        deviceConnected = false;
        sendBLELog("BLE Disconnected");
        pServer->startAdvertising();  // Restart advertising
    }
};



enum SystemState { WARMUP, RUNNING, TIMEOUT, ERROR};
double setpoint = TARGET_TEMP;
double inputTemp;
double pidOutput;
PID myPID(&inputTemp, &pidOutput, &setpoint, PID_KP, PID_KI, PID_KD, DIRECT);


unsigned long runStart;
unsigned long windowStartTime;
SystemState state = WARMUP;
unsigned long warmupEnd;

void setup() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);  // verified default SDA/SCL pins
    adcInit(); // Initialize thermistor
    heaterInit(PIN_SSR);  // Initialize heater 
    if (!displayInit()) { // Initialize display
        state = ERROR;
        // can't log yet
        // sendBLELog(String("OLDED Init Failed!"))
    }

    // Bluetooth server instanciation
    // BLE init (no Classic disable)
    BLEDevice::init("ToasterMelterDebug");
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());
    BLEService *pService = pServer->createService(SERVICE_UUID);
    pTxCharacteristic = pService->createCharacteristic(
        CHARACTERISTIC_UUID_TX,
        BLECharacteristic::PROPERTY_NOTIFY
    );
    // pTxCharacteristic->addDescriptor(new BLE2902());
    // BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
    //     CHARACTERISTIC_UUID_RX,
    //     BLECharacteristic::PROPERTY_WRITE
    // );
    // pRxCharacteristic->setCallbacks(...) if you need RX, but for logs only TX needed
    pService->start();
    pServer->getAdvertising()->start();

    sendBLELog("BLE started—connect now.");
    sendBLELog(String("ESP PSRAM Size: ") + ESP.getPsramSize());

    WiFi.mode(WIFI_OFF);
    esp_wifi_stop();
    // esp_bt_controller_disable();
    // To lower clock speed, but skip for now as stability matters more.
    // No need for more unless you notice high idle current (~50-80mA normal for ESP32 + OLED).
    // setCpuFrequencyMhz(80);

    myPID.SetMode(AUTOMATIC);
    myPID.SetOutputLimits(0, WINDOW_SIZE_MS); // For relay window
    

    runStart = millis();
    windowStartTime = millis();
    warmupEnd = millis() + WARMUP_MS;
}

void loop() {
    inputTemp = readTemperature();
    // Enhanced NTC debug: Calculate and log voltage/resistance
    int rawADC = analogRead(PIN_NTC);
    float voltage = rawADC * (3.3 / 4095.0);
    float resistance = (NTC_SERIES_OHMS * voltage) / (3.3 - voltage);  // Calc resistance (divider formula; assumes pull-up to 3.3V)
    sendBLELog(String("Raw ADC: ") + rawADC + ", Voltage: " + voltage + "V, Resistance: " + resistance + " ohm, Temp: " + inputTemp + " C, State: " + state);

    unsigned long now = millis();
    unsigned long runtimeMs = now - runStart;
    if (runtimeMs > TIMEOUT_MS) {
        heaterWrite(false);
        displayError("Timeout! Reset device.");
        state = TIMEOUT;
        delay(1000);
        return;
    }

    bool heating = false;

    switch (state) {
        case WARMUP:
            heaterWrite(false);
            if (now >= warmupEnd) {
                state = RUNNING; // Transition after warmup
            }
            displayUpdate(inputTemp, runtimeMs / 1000, heating, true);
            break;
        case RUNNING:
            // NTC check only after warmup
            if (inputTemp < -10.0 || inputTemp > 300.0) {  // NTC error bounds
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
                heating = false;  // Safety cutoff at 50°C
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

    // if (temperatureCelsius > 185 && heating) heating = false;
    // if (temperatureCelsius < 165 && !heating) heating = true;

    // if (temperatureCelsius < 0 || temperatureCelsius > 250) {
    //     heaterWrite(false); /
    //     // displayUpdate(); display error "NTC Error!"
    //     displayError("Thermistor not reading properly");
    // } else if (millis() - runStart > 600000UL) {
    //     heaterWrite(false);  // 10-min safety
    //     displayError("Timeout Exceeded! Reset device.");
    //     delay(1000);
    //     return;
    // } else {
    //     heaterWrite(heating);
    // }

    // displayUpdate(temperatureCelsius, (millis() - runStart) / 1000, heating);

    // SerialBT.printf("Temp: %.1f C, Heating: %d, Time: %lu s\n", temperatureCelsius, heating, (millis() - runStart)/1000); // Logging

    sendBLELog(String("Heating: ") + heating + ", PID Output: " + pidOutput);

    delay(200);                                // keeps loop under watchdog limit
}
