#pragma once
#include "Config.h"
#include "GpsFix.h"

struct UiStatus {
    bool  bleConnected          = false;
    float gpsRateHz             = 0;
    uint16_t batteryVoltageMv   = 0;
    bool batteryCharging        = false;
};

struct DialogButton {
    const char* label;
    bool        danger; // selected button is red, otherwise green
};

struct DialogView {
    const char*         title       = "";
    const char*         message     = ""; // may be empty
    const DialogButton* buttons     = nullptr;
    size_t              buttonCount = 0;
    size_t              selected    = 0;
};

// Rendering. The display library is included only in Ui.cpp.
// New screen - new drawXxx() method; new menu - Menu subclass.
class Ui {
public:
    bool begin();
    void drawMessage(const char* text);
    void drawSplash();
    void drawMain(const GpsFix& fix, const UiStatus& status);
    void drawDialog(const DialogView& view); // modal dialog with a row of buttons (up to ~3)
    void sleep(); // turn off the backlight
};
