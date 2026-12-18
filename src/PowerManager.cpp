#include "PowerManager.h"
#include <Wire.h>
#include <XPowersLib.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

namespace {
XPowersPPM ppm;
}

bool PowerManager::begin() {
    // After deep sleep, pin hold could have remained enabled
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis((gpio_num_t)cfg::PIN_POWER_EN);

    pinMode(cfg::PIN_POWER_EN, OUTPUT);
    digitalWrite(cfg::PIN_POWER_EN, HIGH);

    Wire.begin(cfg::PIN_I2C_SDA, cfg::PIN_I2C_SCL);
    pmu_ = ppm.init(Wire, cfg::PIN_I2C_SDA, cfg::PIN_I2C_SCL, BQ25896_SLAVE_ADDRESS);

    if (!pmu_) {
        Serial.println("ERROR: BQ25896 not found!");
        return false;
    }

    ppm.setSysPowerDownVoltage(3300);             // BQ25896 configuration
    ppm.setInputCurrentLimit(500);                // USB input current limit
    ppm.disableCurrentLimitPin();                 // Disable hardware ILIM pin
    ppm.setChargeTargetVoltage(4208);             // Battery charge voltage
    ppm.setPrechargeCurr(64);                     // Precharge current
    ppm.setChargerConstantCurr(512);              // Charge current: 512 mA
    ppm.enableMeasure(PowersBQ25896::CONTINUOUS); // Enable continuous ADC measurements
    ppm.disableOTG();                             // Disable OTG mode
    ppm.enableCharge();                           // Enable charging

    return true;
}

bool PowerManager::getBatteryStatus(BatteryStatus& status) {
    status = {};

    if (!pmu_) {
        return false;
    }

    status.voltageMv = ppm.getBattVoltage();
    status.charging  = ppm.isCharging();
    // status.usbConnected = ppm.isVbusIn();

    if (status.voltageMv == 0) {
        return false;
    }

    return true;
}

void PowerManager::deepSleep() {
    // Wait until USER button is released
    pinMode(cfg::PIN_USER_KEY, INPUT_PULLUP);

    const uint32_t t0 = millis();
    while (digitalRead(cfg::PIN_USER_KEY) == LOW && millis() - t0 < 3000) delay(10);

    // Turn off the peripherals and hold the level in deep sleep
    // (without hold, the pin "floats" in sleep and the rail may turn on)
    digitalWrite(cfg::PIN_POWER_EN, LOW);
    gpio_hold_en((gpio_num_t)cfg::PIN_POWER_EN);
    gpio_deep_sleep_hold_en();

    // First enable the wake-up source, then configure the RTC pull
    esp_sleep_enable_ext1_wakeup(1ULL << cfg::PIN_USER_KEY, ESP_EXT1_WAKEUP_ANY_LOW);
    rtc_gpio_pulldown_dis((gpio_num_t)cfg::PIN_USER_KEY);
    rtc_gpio_pullup_en((gpio_num_t)cfg::PIN_USER_KEY);

    Serial.flush();
    delay(50);
    esp_deep_sleep_start();
}

void PowerManager::powerOff() {
    if (!pmu_) {
        Serial.println("PMIC unavailable, falling back to deep sleep");
        deepSleep();
    }

    Serial.println("Powering off...");
    Serial.flush();
    ppm.shutdown(); // BATFET off; on USB power the system will keep running
    delay(100);
    deepSleep();
}
