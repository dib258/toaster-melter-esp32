#include "config.h"
#include "adc.h"
#include "heater.h"
#include "display.h"

uint32_t runStart;

void setup() {
  WiFi.mode(WIFI_OFF);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);  // verified default SDA/SCL pins
  heaterInit(PIN_SSR);  // Initialize heater 
  adcInit(); // Initialize thermistor
  displayInit(); // Initialize display
  
  runStart = millis();
}

void loop() {
  float temperatureCelsius = readTemperature();
  static bool heating = false;

  if (temperatureCelsius > 185 && heating) heating = false;
  if (temperatureCelsius < 165 && !heating) heating = true;

  if (temperatureCelsius < 0 || temperatureCelsius > 250) {
      heaterWrite(false); /
      // displayUpdate(); display error "NTC Error!"
  } else if (millis() - runStart > 600000UL) {
      heaterWrite(false);  // 10-min safety
  } else {
      heaterWrite(heating);
  }

  displayUpdate(temperatureCelsius, (millis() - runStart) / 1000, heating);

  Serial.printf("Temp: %.1f C, Heating: %d, Time: %lu s\n", temperatureCelsius, heating, (millis() - runStart)/1000); // Logging

  delay(200);                                // keeps loop under watchdog limit
}
