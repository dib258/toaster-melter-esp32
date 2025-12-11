#pragma once
#include <stdint.h>

bool displayInit();                            // returns false if init fails
void displayUpdate(float temperatureCelsius, uint32_t seconds, bool isHeating, bool forceRedraw = false);   // show temperature and run-time
void displayError(const char* message); // show error on the display
