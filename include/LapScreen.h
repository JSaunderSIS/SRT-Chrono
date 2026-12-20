#pragma once
#include "Menu.h"
#include "Screen.h"

class LapTimer;
class TrackStore;

// Lap timer: time of the current lap/run, its number, live delta against the last or the best lap,
// predicted lap time, last and best lap times.
//   Encoder press - menu: laps list, track selection, delta reference (last/best), reset session.
//   USER (short)  - without lines: the 1st press starts the timer and makes the start line here, the 2nd press
//                   makes the finish line (a run) or, near the start, closes a lap. With lines: pause / resume.
class LapScreen : public Screen {
public:
    LapScreen(LapTimer& timer, TrackStore& store, MenuManager& menus, Ui& ui)
        : timer_(timer), store_(store), menus_(menus), ui_(ui) {}

    const char* title() const override { return "Lap Timer"; }
    uint32_t redrawPeriodMs() const override { return cfg::LAP_UI_PERIOD_MS; }

    void onUserShort(uint32_t now) override;
    void onEncoderPress(uint32_t now) override;
    void draw(Ui& ui, const ScreenContext& ctx) override;

private:
    std::shared_ptr<Menu> makeMainMenu(size_t selected);
    std::shared_ptr<Menu> makeLapsMenu();
    std::shared_ptr<Menu> makeTrackMenu();
    void selectTrack(int index); // -1 - no track (manual laps)

    LapTimer& timer_;
    TrackStore& store_;
    MenuManager& menus_;
    Ui& ui_;
};
