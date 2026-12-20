#include "LapScreen.h"
#include "LapTimer.h"
#include "Menus.h"
#include "TrackStore.h"

namespace {

// m:ss.cc (decimals = 2) or m:ss.mmm (decimals = 3)
void formatTime(char* buf, size_t size, uint32_t ms, int decimals) {
    const unsigned minutes = ms / 60000;
    const unsigned seconds = (ms / 1000) % 60;
    if (decimals == 2)
        snprintf(buf, size, "%u:%02u.%02u", minutes, seconds, (unsigned)((ms / 10) % 100));
    else
        snprintf(buf, size, "%u:%02u.%03u", minutes, seconds, (unsigned)(ms % 1000));
}

// Cuts the text with ".." so that it is not wider than maxW pixels (small font).
std::string fitText(Ui& ui, const std::string& text, int maxW) {
    if (ui.textWidth(text.c_str()) <= maxW) return text;
    std::string s = text;
    while (s.size() > 1) {
        s.pop_back();
        if (ui.textWidth((s + "..").c_str()) <= maxW) return s + "..";
    }
    return s;
}

// +1.234 / -0.056 (seconds)
void formatDelta(char* buf, size_t size, int32_t ms) {
    uint32_t a = ms < 0 ? (uint32_t)(-(int64_t)ms) : (uint32_t)ms;
    if (a > 99999) a = 99999;
    snprintf(buf, size, "%c%u.%03u", ms < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000));
}

} // namespace

// ------------------------------------------------------------------ Buttons

void LapScreen::onUserShort(uint32_t) {
    switch (timer_.userPress(millis())) {
        case LapTimer::UserAction::Lap:
            Serial.println("Manual mark");
            break;
        case LapTimer::UserAction::Pause:
            Serial.println("Timing paused");
            break;
        case LapTimer::UserAction::Resume:
            Serial.println("Timing resumed");
            break;
        default:
            break;
    }
}

void LapScreen::onEncoderPress(uint32_t) { menus_.open(makeMainMenu(0)); }

// ------------------------------------------------------------------ Screen

void LapScreen::draw(Ui& ui, const ScreenContext& ctx) {
    const int      W        = ui.width();
    const uint32_t localNow = millis();
    char           buf[32];

    const bool     sprint = timer_.mode() == LapTimer::Mode::Sprint;
    const bool     manual = timer_.mode() == LapTimer::Mode::Free;

    // ---------------- Current lap ----------------
    ui.panel(7, 35, W - 14, 72, color::Panel);

    const char* state;
    uint16_t    stateColor = color::Muted;
    if (!ctx.fix.valid) {
        state      = "NO GPS FIX";
        stateColor = color::Red;
    } else if (timer_.paused()) {
        state      = "PAUSED";
        stateColor = color::Yellow;
    } else if (timer_.running()) {
        snprintf(buf, sizeof(buf), "%s %u", sprint ? "RUN" : "LAP", (unsigned)timer_.lapNumber());
        state = buf;
    } else {
        state = manual ? "USER: START" : "READY";
    }
    ui.text(state, 15, 41, stateColor);

    // Track name on the right (it must not run into the state on the left)
    const int    nameMaxW = W - 30 - ui.textWidth(state) - 12;
    const Track* track    = timer_.track();
    std::string  label    = "NO TRACK";
    if (timer_.autoLine()) label = timer_.awaitingFinish() ? "USER: FINISH" : "MANUAL LINES";
    const std::string name = fitText(ui, track ? track->name : label, nameMaxW);
    ui.text(name.c_str(), W - 15, 41, color::Muted, Font::Small, Align::Right);

    const bool running = timer_.running();
    formatTime(buf, sizeof(buf), timer_.currentMs(localNow), 2);
    ui.text(buf, 15, 58, running ? color::White : color::Muted, Font::Big);

    // ---------------- Delta ----------------
    ui.panel(7, 113, 150, 52, color::Panel);
    ui.label(timer_.ref() == LapTimer::Ref::Best ? "DELTA vs BEST" : "DELTA vs LAST", 15, 118);

    int32_t delta = 0;
    if (timer_.delta(delta)) {
        formatDelta(buf, sizeof(buf), delta);
        ui.text(buf, 15, 134, delta < 0 ? color::Green : (delta > 0 ? color::Red : color::White), Font::Medium);
    } else {
        ui.text("--.---", 15, 134, color::Muted, Font::Medium);
    }

    // ---------------- Last / best / predicted ----------------
    ui.panel(163, 113, W - 170, 52, color::Panel);
    const int xl = 172, xr = W - 16;

    ui.label("LAST", xl, 118);
    if (timer_.lastMs()) {
        formatTime(buf, sizeof(buf), timer_.lastMs(), 3);
        ui.text(buf, xr, 118, color::White, Font::Small, Align::Right);
    } else {
        ui.text("-:--.---", xr, 118, color::Muted, Font::Small, Align::Right);
    }

    ui.label("BEST", xl, 133);
    if (timer_.bestMs()) {
        formatTime(buf, sizeof(buf), timer_.bestMs(), 3);
        ui.text(buf, xr, 133, color::Green, Font::Small, Align::Right);
    } else {
        ui.text("-:--.---", xr, 133, color::Muted, Font::Small, Align::Right);
    }

    ui.label("PRED", xl, 148);
    uint32_t predicted = 0;
    if (timer_.predicted(predicted)) {
        formatTime(buf, sizeof(buf), predicted, 3);
        ui.text(buf, xr, 148, color::Cyan, Font::Small, Align::Right);
    } else {
        ui.text("-:--.---", xr, 148, color::Muted, Font::Small, Align::Right);
    }
}

// ------------------------------------------------------------------ Menus

std::shared_ptr<Menu> LapScreen::makeMainMenu(size_t selected) {
    std::vector<PickItem> items;
    char                  buf[32];

    // 0: laps list
    snprintf(buf, sizeof(buf), "%u", (unsigned)timer_.laps().size());
    items.push_back({timer_.mode() == LapTimer::Mode::Sprint ? "Runs" : "Laps", buf,
                     [this](MenuManager& m) { m.open(makeLapsMenu()); }, false});

    // 1: track selection
    const Track* track = timer_.track();
    items.push_back({"Track", track ? track->name : (timer_.autoLine() ? "manual lines" : "none"),
                     [this](MenuManager& m) { m.open(makeTrackMenu()); }, false});

    // 2: delta reference (toggle; the menu is rebuilt in place)
    const bool best = timer_.ref() == LapTimer::Ref::Best;
    items.push_back({"Delta vs", best ? "BEST" : "LAST",
                     [this](MenuManager& m) {
                         timer_.setRef(timer_.ref() == LapTimer::Ref::Best ? LapTimer::Ref::Last : LapTimer::Ref::Best);
                         m.close();
                         m.open(makeMainMenu(2));
                     },
                     false});

    // 3: reset
    items.push_back({"Reset session", "",
                     [this](MenuManager& m) {
                         m.open(makeConfirmMenu("RESET SESSION", "Clear all laps?", [this] {
                             timer_.reset();
                             menus_.closeAll();
                         }));
                     },
                     false});

    // Pause: the lines are switched off (e.g. to drive back to the start of a sprint). A lap in progress is dropped.
    if (timer_.track() || timer_.autoLine()) {
        const bool paused = timer_.paused();
        items.push_back({paused ? "Resume timing" : "Pause timing", (!paused && timer_.running()) ? "drops lap" : "",
                         [this](MenuManager& m) {
                             if (timer_.paused())
                                 timer_.resume();
                             else
                                 timer_.pause();
                             m.closeAll();
                         },
                         paused});
    }

    // The lines made by the presses can be replaced: forget them, the next presses make new ones.
    if (timer_.autoLine()) {
        items.push_back({"Forget lines", "",
                         [this](MenuManager& m) {
                             timer_.clearAutoLine();
                             m.closeAll();
                         },
                         false});
    }

    // close
    items.push_back({"Close", "", nullptr, false});

    return std::make_shared<PickerMenu>("LAP TIMER", std::move(items), selected);
}

std::shared_ptr<Menu> LapScreen::makeLapsMenu() {
    std::vector<PickItem> items;
    const auto&           laps = timer_.laps();
    const char*           word = timer_.mode() == LapTimer::Mode::Sprint ? "Run" : "Lap";

    // newest first
    for (size_t i = laps.size(); i-- > 0;) {
        char label[24], value[24];
        snprintf(label, sizeof(label), "%s %u", word, (unsigned)laps[i].number);
        formatTime(value, sizeof(value), laps[i].timeMs, 3);
        items.push_back({label, value, nullptr, laps[i].number == timer_.bestLap()});
    }
    if (items.empty()) items.push_back({"No laps yet", "", nullptr, false});

    char title[48] = "LAPS";
    if (timer_.bestMs()) {
        char best[24];
        formatTime(best, sizeof(best), timer_.bestMs(), 3);
        snprintf(title, sizeof(title), "BEST %s", best);
    }
    return std::make_shared<PickerMenu>(title, std::move(items), 0);
}

std::shared_ptr<Menu> LapScreen::makeTrackMenu() {
    std::vector<PickItem> items;
    const Track*          current  = timer_.track();
    size_t                selected = 0;

    items.push_back({"None (manual laps)", "",
                     [this](MenuManager& m) {
                         selectTrack(-1);
                         m.closeAll();
                     },
                     current == nullptr});

    const auto& tracks = store_.tracks();
    for (size_t i = 0; i < tracks.size(); ++i) {
        const bool isCurrent = current && current->file == tracks[i].file;
        if (isCurrent) selected = items.size();
        items.push_back({tracks[i].name, tracks[i].hasFinish ? "A>B" : "LAPS",
                         [this, i](MenuManager& m) {
                             selectTrack((int)i);
                             m.closeAll();
                         },
                         isCurrent});
    }

    items.push_back({"Rescan SD card", tracks.empty() ? store_.statusText() : "",
                     [this](MenuManager& m) {
                         ui_.drawMessage("Reading SD card...");
                         store_.scan(ui_);
                         m.close();
                         m.open(makeTrackMenu());
                     },
                     false});

    return std::make_shared<PickerMenu>("TRACK", std::move(items), selected);
}

void LapScreen::selectTrack(int index) {
    if (index < 0) {
        timer_.setTrack(nullptr);
        store_.saveSelection("");
        return;
    }
    const auto& tracks = store_.tracks();
    if (index >= (int)tracks.size()) return;

    const Track& t       = tracks[index];
    const Track* current = timer_.track();
    if (current && current->file == t.file) return; // the same track - keep the session

    timer_.setTrack(&t);
    store_.saveSelection(t.file);
}
