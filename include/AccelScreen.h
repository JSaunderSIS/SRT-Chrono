#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "AccelMeter.h"
#include "Menu.h"
#include "Screen.h"

// Acceleration / braking meter: speedometer, the time of the run in real time, the marks (0-60, 0-100, 100-200,
// 60 ft ... 1/4 mile with the trap speed) and, after the run, the statistics.
//   USER (short)  - arm / disarm; ends a run in progress (the result is kept).
//   Encoder press - menu: settings (mode, units, rollout, braking speed, custom range / distance) and results.
// The measurement itself (AccelMeter) is fed with every GPS epoch and works whatever screen is shown.
class AccelScreen : public Screen {
    public:
        AccelScreen(AccelMeter& meter, MenuManager& menus);

        const char* title() const override { return "Acceleration"; }
        uint32_t redrawPeriodMs() const override { return cfg::LAP_UI_PERIOD_MS; }

        void onEnter(uint32_t now) override;
        void onUserShort(uint32_t now) override;
        void onEncoderPress(uint32_t now) override;
        void draw(Ui& ui, const ScreenContext& ctx) override;

    private:
        std::shared_ptr<Menu> makeMainMenu(size_t selected);
        std::shared_ptr<Menu> makeResultsMenu();
        std::shared_ptr<Menu> makeResultMenu(const AccelResult& r);
        std::shared_ptr<Menu> makeBestMenu();
        std::shared_ptr<Menu> makeHistoryMenu();
        std::shared_ptr<Menu> makeRangeMenu(size_t mainAt);
        // A list of values for one setting. After the choice the main menu is rebuilt with the selection on mainAt.
        std::shared_ptr<Menu> makeValuePicker(const char* title, const std::vector<uint16_t>& values, uint16_t current,
                                              const char* suffix, const char* zeroLabel, size_t mainAt,
                                              std::function<void(AccelSettings&, uint16_t)> set);
        void apply(const AccelSettings& s); // takes the settings into use and saves them

        AccelMeter&  meter_;
        MenuManager& menus_;
};
