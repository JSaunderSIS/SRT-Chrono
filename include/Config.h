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
constexpr const char* FW_NAME    = "SRT-Chrono";
constexpr const char* FW_VERSION = GIT_VERSION;
constexpr const char* FW_COMMIT  = GIT_COMMIT;
constexpr const char* FW_DATE    = GIT_DATE;
constexpr const char* HW_NAME    = "T-Embed";

// ---------- Power / I2C ----------
constexpr int PIN_I2C_SDA  = 8;
constexpr int PIN_I2C_SCL  = 18;
constexpr int PIN_POWER_EN = 15; // peripheral power (CC1101, LED, etc.)

// ---------- GPS (BN-220) ----------
// RX/TX are specified from the ESP32 side: RX is the ESP input (the GPS module's TX line)
constexpr int      PIN_GPS_RX           = 44;
constexpr int      PIN_GPS_TX           = 43;
constexpr uint32_t GPS_WORK_BAUD        = 115200;
constexpr uint8_t  GPS_RATE_HZ          = 10;
constexpr size_t   GPS_RX_BUFFER        = 4096;  // default 256-byte buffer overflows at 115200 baud / 10 Hz
constexpr uint32_t GPS_FIX_MAX_AGE_MS   = 1000;  // older => the solution is considered stale
constexpr uint32_t GPS_TIMEOUT_MS       = 2000;  // GPS has "gone silent" => fix is invalid.
constexpr bool     GPS_AUTOMOTIVE_MODEL = true;  // UBX-CFG-NAV5 dynModel = automotive
constexpr bool     GPS_ALWAYS_SAVE      = false; // writing config to the module's flash on every boot (wear out!)

// ---------- Input ----------
constexpr int PIN_ENCODER_A                     = 4;
constexpr int PIN_ENCODER_B                     = 5;
constexpr int PIN_ENCODER_KEY                   = 0;
constexpr int PIN_USER_KEY                      = 6;

constexpr uint32_t USER_HOLD_MS                 = 1500;
constexpr int      ENCODER_TRANSITIONS_PER_MOVE = 2;
constexpr uint32_t MENU_TIMEOUT_MS              = 10000; // menu auto-close on inactivity (0 — off).
constexpr bool     CONFIRM_POWER_OFF            = true;  // спрашивать подтверждение для POWER OFF

// ---------- BLE ----------
constexpr const char* BLE_NAME            = "SRT-Chrono"; // BLE name
constexpr uint32_t    BLE_TIME_REFRESH_MS = 5000;         // re-notification of the time characteristic

// ---------- Display ----------
constexpr uint8_t  BACKLIGHT              = 180;
constexpr uint32_t UI_PERIOD_MS           = 250;
constexpr uint32_t UI_MENU_PERIOD_MS      = 100;
constexpr uint32_t SPLASH_SCREEN_DELAY_MS = 3000;

// ---------- SD card (tracks) ----------
// The card shares the SPI bus (SCK/MOSI) with the display. Chip selects: SD = 13, CC1101 = 12.
constexpr int         PIN_SPI_SCK          = 11;
constexpr int         PIN_SPI_MISO         = 10;
constexpr int         PIN_SPI_MOSI         = 9;
constexpr int         PIN_SD_CS            = 13;
constexpr int         PIN_CC1101_CS        = 12;
constexpr const char* TRACKS_DIR           = "/SRT_Tracks"; // *.srtt track files live here
constexpr const char* TRACK_EXT            = ".srtt";
constexpr size_t      TRACKS_MAX           = 64;  // how many track files are read
constexpr size_t      TRACK_FILE_MAX_BYTES = 512; // larger files are skipped

// ---------- Lap timer ----------
constexpr double   GATE_MARGIN_M = 5.0;  // a line is also crossed this far beyond its edges (GPS error, wide cars)
constexpr uint32_t SPRINT_MIN_MS = 2000; // shortest run of a start->finish track (laps use LAP_MIN_MS)
constexpr double   AUTO_LINE_HALF_WIDTH_M = 15.0; // lines made by manual presses extend this far to both sides
// the 2nd press this close to the start line = a lap, farther = a finish line
constexpr double   AUTO_SAME_PLACE_M = 25.0;
// a start line made while standing is turned along the way after this much movement
constexpr double   AUTO_LINE_MIN_MOVE_M = 3.0;
constexpr uint32_t AUTO_DIR_FRESH_MS    = 3000; // the direction of travel older than this is not used to make a line
constexpr double   GATE_MIN_SPEED_KMH   = 8.0;  // slower crossings are ignored (GPS jitter while standing)
constexpr uint32_t LAP_MIN_MS       = 10000; // shorter laps are not counted (a gate can't be crossed again that soon)
constexpr float    TRACE_SPACING_M  = 8.0f; // a lap is recorded as a polyline with a vertex every N meters (live delta)
constexpr size_t   TRACE_MAX_POINTS = 3000; // ~24 km per lap at 8 m
constexpr size_t   LAPS_MAX         = 200;  // laps kept in the session list
constexpr uint32_t LAP_UI_PERIOD_MS = 100;  // lap timer screen refresh period

// ---------- Acceleration meter ----------
constexpr double   ACCEL_STAND_KMH       = 1.0;  // below this speed the car is standing
constexpr uint32_t ACCEL_STAND_HOLD_MS   = 1500; // standing this long = ready to launch
constexpr double   ACCEL_FIT_MIN_KMH     = 0.8;  // the launch fit uses samples above this speed
constexpr double   ACCEL_LAUNCH_KMH      = 3.0;  // a launch is recognized at this speed
constexpr double   ACCEL_MIN_LAUNCH_MPS2 = 0.8;  // weaker acceleration is creeping, not a launch
constexpr double   ACCEL_ROLLING_KMH     = 15.0; // this fast without a launch = rolling start
constexpr uint32_t ACCEL_MAX_GAP_MS      = 250;  // a longer gap between GPS epochs ends the run
constexpr double   ACCEL_END_DROP_KMH    = 15.0; // a run ends when the speed falls this far below its max
constexpr uint32_t ACCEL_RUN_TIMEOUT_MS  = 180000;
constexpr uint8_t  ACCEL_MIN_SATS        = 6;      // satellites needed to start a measurement
constexpr double   ACCEL_MAX_HDOP        = 2.5;    // HDOP needed to start a measurement
constexpr double   ROLLOUT_M             = 0.3048; // one foot
constexpr size_t   ACCEL_HISTORY_MAX     = 10;     // runs kept for the session statistics

} // namespace cfg
