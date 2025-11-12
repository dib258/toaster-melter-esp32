#include "heater.h"
#include "config.h"

static int s_heaterPin = PIN_SSR;

void heaterInit(int pin) {
  s_heaterPin = pin;
  pinMode(s_heaterPin, OUTPUT);
  digitalWrite(s_heaterPin, LOW);
}

void heaterWrite(bool on) {
  digitalWrite(s_heaterPin, on ? HIGH : LOW);
}
