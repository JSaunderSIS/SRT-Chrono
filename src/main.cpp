#include <Arduino.h>
#include "Config.h"
#include "GpsReceiver.h"
#include "Input.h"
#include "Menu.h"
#include "Menus.h"
#include "PowerManager.h"
#include "RaceChronoBle.h"
#include "Ui.h"
#include <esp_sleep.h>
#include <esp_system.h>

static PowerManager  power;
static Ui            ui;
static GpsReceiver   gps(Serial1, cfg::PIN_GPS_RX, cfg::PIN_GPS_TX);
static RaceChronoBle ble;
static MenuManager   menus;

static Button  userKey(cfg::PIN_USER_KEY, cfg::USER_HOLD_MS);
static Button  centerKey(cfg::PIN_ENCODER_KEY);
static Encoder encoder(cfg::PIN_ENCODER_A, cfg::PIN_ENCODER_B);

static void shutdownDevice(bool powerOff) {
    Serial.println(powerOff ? "Entering POWER OFF mode" : "Entering SLEEP mode");

    ble.stop();
    gps.stop();
    ui.sleep();

    if (powerOff) power.powerOff();
    else power.deepSleep();
}

static void resetStats() {
    gps.resetStats();
    ble.resetStats();
}

static void handleInput(uint32_t now) {
    // always read the encoder so transitions don't accumulate; the closed menu ignores them
    menus.rotate(encoder.takeTransitions(), now);

    switch (userKey.update(now)) {
        case Button::Event::LongPress:
            if (!menus.isOpen()) {
                menus.open(makePowerMenu(shutdownDevice));
                Serial.println("Power menu opened");
            }
            break;
        case Button::Event::ShortPress:
            if (menus.isOpen()) menus.back(now);
            else                resetStats();
            break;
        default:
            break;
    }

    if (centerKey.update(now) == Button::Event::Pressed) {
        menus.select(now);   // does nothing when the menu is closed.
    }
}

void setup() {
    Serial.begin(115200);

    if (!ui.begin()) {
        while (true) delay(1000);
    }

    ui.drawSplash(); // SplashScreen

    power.begin();

    userKey.begin();
    centerKey.begin();
    encoder.begin();

    if (!gps.begin()) {
        ui.drawMessage("GPS not found!");
        delay(1500);
    }

    gps.onEpoch([](const GpsFix& fix) { ble.publish(fix); });
    ble.begin(cfg::BLE_NAME);

    Serial.println("System ready");

    while (millis() < cfg::SPLASH_SCREEN_DELAY_MS);
}

void loop() {
    const uint32_t now = millis();

    gps.update();
    handleInput(now);
    menus.update(now);

    static uint32_t lastDraw = 0;
    const uint32_t period = menus.isOpen() ? cfg::UI_MENU_PERIOD_MS : cfg::UI_PERIOD_MS;

    if (now - lastDraw >= period) {
        lastDraw = now;
        if (menus.isOpen()) {
            menus.draw(ui);
        } else {
            UiStatus st;
            BatteryStatus battery;
            if (power.getBatteryStatus(battery)) {
                st.batteryVoltageMv = battery.voltageMv;
                st.batteryCharging = battery.charging;
            } else {
                st.batteryVoltageMv = 0;
                st.batteryCharging = false;
            }
            st.bleConnected = ble.connected();
            st.gpsRateHz    = gps.rateHz();
            ui.drawMain(gps.fix(), st);
        }
    }

    // temp stats
    static uint32_t lastStats = 0;
    if (now - lastStats >= 1000) {
        lastStats = now;
        Serial.printf("GPS valid=%lu invalid=%lu rate=%.1fHz | BLE sent=%lu failed=%lu connected=%d\n",
                      (unsigned long)gps.validCount(), (unsigned long)gps.invalidCount(),
                      gps.rateHz(),
                      (unsigned long)ble.sentCount(), (unsigned long)ble.failedCount(),
                      (int)ble.connected());
    }

    delay(1);
}
