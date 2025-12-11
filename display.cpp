#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"
#include "icons.h"
#include "adc.h"

static Adafruit_SSD1306 oled(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET_PIN);

// Track previous values for optimization
static float previousTemperature = -999.0f;
static uint32_t previousSeconds = 0;
static bool previousHeating = false;

bool displayInit() {
    if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
        return false;
    }

    oled.clearDisplay();
    oled.setTextSize(4);
    oled.setTextColor(SSD1306_WHITE);
    oled.display();

    return true;
}

void displayUpdate(float temperatureCelsius, uint32_t seconds, bool isHeating, bool forceRedraw) {
    if (
        !forceRedraw && 
        temperatureCelsius == previousTemperature && 
        seconds == previousSeconds && 
        isHeating == previousHeating
    ) {
        return;
    }

    oled.clearDisplay();

    if (forceRedraw) { // Warmup mode
        oled.setTextSize(2);
        oled.setCursor(0, 0);
        oled.print(F("Warmup..."));
        oled.setTextSize(1);
        oled.setCursor(0, 30);
        oled.printf("Time left -> %lus", (WARMUP_MS / 1000) - seconds);
    } else {
        unsigned int minutes;
        unsigned int remainingSeconds;

        minutes = seconds / 60;
        remainingSeconds = seconds % 60;

        // Write temperature
        oled.setCursor(4, 16);
        oled.print(temperatureCelsius, 1);
        oled.print((char)247);
        oled.print(F("C"));

        // Write time since started heating
        oled.setCursor(0, 32);
        oled.printf("%02um:%02us", minutes, remainingSeconds);

        // Show icon heating/not heating
        if (isHeating) {
            oled.drawBitmap(80, 20, heatingIcon, 24, 24, SSD1306_WHITE);
        } else {
            oled.drawBitmap(80, 20, notHeatingIcon, 24, 24, SSD1306_WHITE);
        }    
    }

    oled.display();

    previousTemperature = temperatureCelsius;
    previousSeconds = seconds;
    previousHeating = isHeating;
}

void displayError(const char* message) {
  oled.clearDisplay();

  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.print(F("ERROR"));

  oled.setTextSize(1);
  oled.setCursor(0, 20);
  oled.print(message);

  oled.setCursor(0, 35);
  oled.printf("Raw ADC: %d", analogRead(PIN_NTC));  // Debug raw

  oled.setCursor(0, 45);
  oled.printf("Temp: %.1f C", readTemperature());  // And this

  oled.display();
}


// void displayError(const char* message) {
//     oled.clearDisplay();

//     oled.setTextSize(2);
//     oled.setCursor(0, 0);
//     oled.print(F("ERROR"));

//     oled.setTextSize(1);
//     oled.setCursor(0, 20);
//     oled.setTextWrap(true); // enable wrapping
//     oled.print(message);

//     oled.display();
// }