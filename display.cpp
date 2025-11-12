#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"
#include "icons.h"

static Adafruit_SSD1306 oled(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET_PIN);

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

void displayUpdate(float temperatureCelsius, uint32_t seconds, bool isHeating) {
    uint32_t minutes;
    uint32_t remainingSeconds;

    minutes = seconds / 60;
    remainingSeconds = seconds % 60;

    oled.clearDisplay();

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
    

    oled.display();
}