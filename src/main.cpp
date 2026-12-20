#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include "AboutScreen.h"
#include "Config.h"
#include "GpsReceiver.h"
#include "Input.h"
#include "LapScreen.h"
#include "LapTimer.h"
#include "MainScreen.h"
#include "Menu.h"
#include "Menus.h"
#include "PowerManager.h"
#include "RaceChronoBle.h"
#include "Screen.h"
#include "StatsScreen.h"
#include "TrackStore.h"
#include "Ui.h"

static PowerManager  power;
static Ui            ui;
static GpsReceiver   gps(Serial1, cfg::PIN_GPS_RX, cfg::PIN_GPS_TX);
static RaceChronoBle ble;
static MenuManager   menus;      // modal menus - drawn on top of the screens
static ScreenManager screens;    // main screens - switched with the encoder
static LapTimer      lapTimer;   // lap timing, fed with every GPS epoch (works on any screen)
static TrackStore    trackStore; // track files from the SD card

static Button        userKey(cfg::PIN_USER_KEY, cfg::USER_HOLD_MS);
static Button        centerKey(cfg::PIN_ENCODER_KEY);
static Encoder       encoder(cfg::PIN_ENCODER_A, cfg::PIN_ENCODER_B);

static void shutdownDevice(bool powerOff) {
    Serial.println(powerOff ? "Entering POWER OFF mode" : "Entering SLEEP mode");

    ble.stop();
    gps.stop();
    ui.sleep();

    if (powerOff)
        power.powerOff();
    else
        power.deepSleep();
}

static void handleInput(uint32_t now) {
    // Always read the encoder so transitions don't accumulate
    // A menu is open - it turns the menu, otherwise it switches screens
    const int32_t turns = encoder.takeTransitions();
    if (menus.isOpen()) {
        menus.rotate(turns, now);
        screens.discardRotation();
    } else {
        screens.rotate(turns, now);
    }

    switch (userKey.update(now)) {
        case Button::Event::LongPress:
            // Holding USER opens the power menu on any screen
            if (!menus.isOpen()) {
                menus.open(makePowerMenu(shutdownDevice));
                Serial.println("Power menu opened");
            }
            break;
        case Button::Event::ShortPress:
            if (menus.isOpen())
                menus.back(now);
            else
                screens.userShort(now);
            break;
        default:
            break;
    }

    if (centerKey.update(now) == Button::Event::Pressed) {
        if (menus.isOpen())
            menus.select(now);
        else
            screens.encoderPress(now);
    }
}

static UiStatus makeStatus() {
    UiStatus      st;
    BatteryStatus battery;
    if (power.getBatteryStatus(battery)) {
        st.batteryVoltageMv = battery.voltageMv;
        st.batteryCharging  = battery.charging;
    }
    st.bleConnected = ble.connected();
    st.gpsRateHz    = gps.rateHz();
    return st;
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

    gps.onEpoch([](const GpsFix& fix) {
        ble.publish(fix);
        lapTimer.update(fix, millis());
    });
    ble.begin(cfg::BLE_NAME);

    // Read the tracks from the SD card (the splash screen is still on the display) and restore the last used one.
    trackStore.scan(ui);
    const int savedTrack = trackStore.find(trackStore.savedSelection());
    if (savedTrack >= 0) lapTimer.setTrack(&trackStore.tracks()[savedTrack]);

    // Screens are switched in the order they were added. New screen - new Screen subclass.
    screens.add(std::make_shared<MainScreen>());
    screens.add(std::make_shared<LapScreen>(lapTimer, trackStore, menus, ui));
    screens.add(std::make_shared<StatsScreen>(gps, ble));
    screens.add(std::make_shared<AboutScreen>());
    screens.start(millis());

    Serial.println("System ready");

    while (millis() < cfg::SPLASH_SCREEN_DELAY_MS);
}

void loop() {
    const uint32_t now = millis();

    gps.update();
    handleInput(now);
    menus.update(now);

    static uint32_t lastDraw = 0;
    const bool      menuOpen = menus.isOpen();
    const uint32_t  period   = menuOpen ? cfg::UI_MENU_PERIOD_MS : screens.redrawPeriodMs();
    // After a screen change or a button press redraw right away, don't wait for the period.
    const bool      urgent   = !menuOpen && screens.takeRedraw();

    if (urgent || now - lastDraw >= period) {
        lastDraw = now;
        if (menuOpen) {
            menus.draw(ui);
        } else {
            const UiStatus st = makeStatus();
            screens.draw(ui, ScreenContext{gps.fix(), st, now});
        }
    }

    // temp stats
    // static uint32_t lastStats = 0;
    // if (now - lastStats >= 1000) {
    //     lastStats = now;
    //     Serial.printf("GPS valid=%lu invalid=%lu rate=%.1fHz | BLE sent=%lu failed=%lu connected=%d\n",
    //                   (unsigned long)gps.validCount(), (unsigned long)gps.invalidCount(),
    //                   gps.rateHz(),
    //                   (unsigned long)ble.sentCount(), (unsigned long)ble.failedCount(),
    //                   (int)ble.connected());
    // }

    delay(1);
}
