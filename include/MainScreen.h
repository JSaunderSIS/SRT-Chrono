#pragma once
#include "Screen.h"

// Main screen: speed, satellites/HDOP, GPS rate, altitude, BLE state.
class MainScreen : public Screen {
    public:
        const char* title() const override { return cfg::FW_NAME; }
        void draw(Ui& ui, const ScreenContext& ctx) override;
};
