#pragma once

// IMPORTANT: these macros must be defined BEFORE including the LilyGo/XPowers libraries.
// That's why Config.h is included first in every file of the project.
#ifndef LILYGO_LGFX_USE_T_EMBED_CC1101
#define LILYGO_LGFX_USE_T_EMBED_CC1101
#endif
#ifndef XPOWERS_CHIP_BQ25896
#define XPOWERS_CHIP_BQ25896
#endif

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

// Defined at build time by scripts/git_info.py. The fallbacks are used when building without it.
#ifndef GIT_VERSION
#define GIT_VERSION "dev"
#endif
#ifndef GIT_COMMIT
#define GIT_COMMIT "unknown"
#endif
#ifndef GIT_DATE
#define GIT_DATE "unknown"
#endif

namespace cfg {

// ---------- Firmware info (About screen) ----------
constexpr const char* FW_NAME              = "SRT-Chrono";
constexpr const char* FW_VERSION           = GIT_VERSION;
constexpr const char* FW_COMMIT            = GIT_COMMIT;
constexpr const char* FW_DATE              = GIT_DATE;
constexpr const char* HW_NAME              = "T-Embed";

// ---------- Power / I2C ----------
constexpr int         PIN_I2C_SDA          = 8;
constexpr int         PIN_I2C_SCL          = 18;
constexpr int         PIN_POWER_EN         = 15; // peripheral power (CC1101, LED, etc.)

// ---------- GPS (BN-220) ----------
// RX/TX are specified from the ESP32 side: RX is the ESP input (the GPS module's TX line)
constexpr int         PIN_GPS_RX           = 44;
constexpr int         PIN_GPS_TX           = 43;
constexpr uint32_t    GPS_WORK_BAUD        = 115200;
constexpr uint8_t     GPS_RATE_HZ          = 10;
constexpr size_t      GPS_RX_BUFFER        = 4096;  // default 256-byte buffer overflows at 115200 baud / 10 Hz
constexpr uint32_t    GPS_FIX_MAX_AGE_MS   = 1000;  // older => the solution is considered stale
constexpr uint32_t    GPS_TIMEOUT_MS       = 2000;  // GPS has "gone silent" => fix is invalid.
constexpr bool        GPS_AUTOMOTIVE_MODEL = true;  // UBX-CFG-NAV5 dynModel = automotive
constexpr bool        GPS_ALWAYS_SAVE      = false; // writing config to the module's flash on every boot (wear out!)

// ---------- Input ----------
constexpr int         PIN_ENCODER_A        = 4;
constexpr int         PIN_ENCODER_B        = 5;
constexpr int         PIN_ENCODER_KEY      = 0;
constexpr int         PIN_USER_KEY         = 6;

constexpr uint32_t    USER_HOLD_MS         = 1500;
constexpr int         ENCODER_TRANSITIONS_PER_MOVE = 2;
constexpr uint32_t    MENU_TIMEOUT_MS              = 10000; // menu auto-close on inactivity (0 — off).
constexpr bool        CONFIRM_POWER_OFF            = true;  // спрашивать подтверждение для POWER OFF

// ---------- BLE ----------
constexpr const char* BLE_NAME                     = "SRT-Chrono"; // BLE name
constexpr uint32_t    BLE_TIME_REFRESH_MS          = 5000;         // re-notification of the time characteristic

// ---------- Display ----------
constexpr uint8_t     BACKLIGHT                    = 180;
constexpr uint32_t    UI_PERIOD_MS                 = 250;
constexpr uint32_t    UI_MENU_PERIOD_MS            = 100;
constexpr uint32_t    SPLASH_SCREEN_DELAY_MS       = 3000;

} // namespace cfg
