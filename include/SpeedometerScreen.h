#pragma once
#include "Screen.h"

// Speedometer Screen
class SpeedometerScreen : public Screen {
    public:
        const char* title() const override { return "Speedometer"; }
        void draw(Ui& ui, const ScreenContext& ctx) override;
};
