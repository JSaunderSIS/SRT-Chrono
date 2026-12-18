#pragma once
#include "Screen.h"

class GpsReceiver;
class RaceChronoBle;

class StatsScreen : public Screen {
    public:
        StatsScreen(GpsReceiver& gps, RaceChronoBle& ble) : gps_(gps), ble_(ble) {}

        const char* title() const override { return "Statistics"; }
        void onUserShort(uint32_t now) override;
        void draw(Ui& ui, const ScreenContext& ctx) override;

    private:
        GpsReceiver&   gps_;
        RaceChronoBle& ble_;
};
