#include <Arduino.h>
#include <SmoothThermistor.h>
#include "config.h"

#ifndef ADC_11db
  // Back-compat: some cores expose ADC_ATTEN_DB_11 instead
  // #define ADC_11db ADC_ATTEN_DB_11
  #define ADC_11db ADC_ATTEN_DB_11
#endif

#ifdef SIMULATE
static float simT = 25.0f;
#else
static SmoothThermistor ntc(
    PIN_NTC,            // analog pin
    ADC_SIZE_12_BIT,    // ESP32 uses 12-bit ADC
    NTC_R25_OHMS,       // thermistor R25
    NTC_SERIES_OHMS,    // series resistor
    NTC_BETA_K,         // beta
    NTC_T0_C,           // nominal temp
    NTC_SAMPLES         // smoothing
);
#endif

void adcInit() {
    analogReadResolution(12);               // 0..4095 on ESP32
    // analogSetPinAttenuation(PIN_NTC, ADC_11db); // ~0–3.1 V range on ESP32
    analogSetPinAttenuation(PIN_NTC, (adc_attenuation_t)3); // ~0–3.1 V range on ESP32
}

float readTemperature() {
#ifdef SIMULATE
  // simple sawtooth 25 → 190 → 25 °C
  simT += 0.6f;
  if (simT > 190.0f) simT = 25.0f;
  return simT;
#else
  return ntc.temperature();
#endif
}
