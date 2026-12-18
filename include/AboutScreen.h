#pragma once
#include "Screen.h"

// Firmware and device info. Buttons are not handled.
class AboutScreen : public Screen {
    public:
        const char* title() const override { return "About"; }
        void draw(Ui& ui, const ScreenContext& ctx) override;
};
