#pragma once
#include <stdint.h>

bool displayInit();                            // returns false if init fails
void displayUpdate(float temperatureCelsius, uint32_t seconds, bool isHeating);   // show temperature and run-time
