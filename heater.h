#pragma once
#include <Arduino.h>

void heaterInit(int pin);    // call once in setup()
void heaterWrite(bool on);   // true = SSR ON
