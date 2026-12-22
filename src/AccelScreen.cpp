#include "AccelScreen.h"
#include <algorithm>
#include <vector>
#include "AccelSettingsStore.h"
#include "Menus.h"

namespace {

constexpr double KMH_PER_MPH = 1.609344;

double toUnits(double kmh, bool imperial) { return imperial ? kmh / KMH_PER_MPH : kmh; }

const char* speedUnit(bool imperial) { return imperial ? "mph" : "km/h"; }

// 5.56 (hundredths, rounded) - for the final times
std::string seconds(uint32_t ms) {
    const uint32_t c = (ms + 5) / 10;
    char           b[16];
    snprintf(b, sizeof(b), "%u.%02u", (unsigned)(c / 100), (unsigned)(c % 100));
    return b;
}

// 5.56 (hundredths, truncated) - for the running timer, so that it never shows more than has passed
std::string liveSeconds(uint32_t ms) {
    char b[16];
    if (ms >= 100000)
        snprintf(b, sizeof(b), "%.1f", ms / 1000.0);
    else
        snprintf(b, sizeof(b), "%u.%02u", (unsigned)(ms / 1000), (unsigned)((ms / 10) % 100));
    return b;
}

std::string fmt(const char* f, double v) {
    char b[32];
    snprintf(b, sizeof(b), f, v);
    return b;
}

const AccelMark* findMark(const std::vector<AccelMark>& marks, const std::string& label) {
    for (const auto& m : marks) {
        if (m.label == label) return &m;
    }
    return nullptr;
}

// The marks shown on the screen (the rest is in the results list).
const char* const SPEED_ROWS_METRIC[]   = {"0-60", "0-100", "0-200", "100-200"};
const char* const SPEED_ROWS_IMPERIAL[] = {"0-60", "0-100", "0-130", "60-130"};
const char* const DIST_ROWS_METRIC[]    = {"100 m", "1/8 mi", "1/4 mi", "1 km"};
const char* const DIST_ROWS_IMPERIAL[]  = {"60 ft", "1/8 mi", "1/4 mi", "1/2 mi"};

// The mark whose time is the headline of a finished run.
const char* const HEADLINE_METRIC[]   = {"0-100", "0-60", "0-200", "1/4 mi"};
const char* const HEADLINE_IMPERIAL[] = {"0-60", "0-100", "0-130", "1/4 mi"};

const AccelMark* headline(const AccelResult& r) {
    const char* const* list = r.imperial ? HEADLINE_IMPERIAL : HEADLINE_METRIC;
    for (int i = 0; i < 4; ++i) {
        const AccelMark* m = findMark(r.marks, list[i]);
        if (m && m->timeMs) return m;
    }
    return nullptr;
}

void drawRow(Ui& ui, int px, int pw, int y, const char* label, const std::string& value, uint16_t color) {
    ui.label(label, px + 8, y);
    ui.text(value.c_str(), px + pw - 8, y, color, Font::Small, Align::Right);
}

struct StateView {
        const char* text;
        uint16_t    color;
};

StateView describe(const AccelMeter& m, bool gpsFix) {
    using S = AccelMeter::State;
    if (!gpsFix && m.state() != S::Running && m.state() != S::Done) return {"NO GPS FIX", color::Red};
    switch (m.state()) {
        case S::Idle:
            return {"USER = ARM", color::Muted};
        case S::WaitGps:
            return {"WAIT GPS", color::Yellow};
        case S::WaitStop:
            return {"STOP THE CAR", color::Yellow};
        case S::Ready:
            return {m.brakeMode() ? "GO, THEN BRAKE" : "READY - GO!", color::Green};
        case S::Running:
            return {"RUNNING", color::Cyan};
        case S::Done: {
            const AccelResult* r = m.last();
            if (r && r->suspicious) return {"CHECK GPS", color::Red};
            if (r && r->end == AccelResult::End::GpsLost) return {"GPS LOST", color::Yellow};
            return {"DONE", color::Green};
        }
        case S::Failed:
            return {m.failReason() == AccelMeter::Fail::RollingStart ? "ROLLING START" : "TOO SHORT", color::Red};
    }
    return {"", color::Muted};
}

} // namespace

AccelScreen::AccelScreen(AccelMeter& meter, MenuManager& menus) : meter_(meter), menus_(menus) {
    meter_.setSettings(loadAccelSettings());
}

void AccelScreen::apply(const AccelSettings& s) {
    meter_.disarm(); // a measurement made with the old settings is dropped
    meter_.setSettings(s);
    saveAccelSettings(s);
}

// ------------------------------------------------------------------ Buttons

void AccelScreen::onEnter(uint32_t) {
    meter_.takeFinished(); // a run that ended elsewhere does not pop up its result now
}

void AccelScreen::onUserShort(uint32_t) {
    switch (meter_.state()) {
        case AccelMeter::State::Idle:
        case AccelMeter::State::Done:
        case AccelMeter::State::Failed:
            meter_.arm();
            break;
        case AccelMeter::State::Running:
            meter_.endRun();
            break; // the result is kept
        default:
            meter_.disarm();
            break;
    }
}

void AccelScreen::onEncoderPress(uint32_t) { menus_.open(makeMainMenu(0)); }

// ------------------------------------------------------------------ Screen

void AccelScreen::draw(Ui& ui, const ScreenContext& ctx) {
    // a run has just ended: show its statistics
    if (meter_.takeFinished() && !menus_.isOpen() && meter_.last()) menus_.open(makeResultMenu(*meter_.last()));

    using S                      = AccelMeter::State;
    const S              state   = meter_.state();
    const AccelSettings& cfgNow  = state == S::Idle ? meter_.settings() : meter_.runSettings();
    const bool           brake   = cfgNow.mode == AccelSettings::Brake;
    const bool           imp     = cfgNow.imperial;
    const uint32_t       now     = millis();
    const AccelResult*   last    = meter_.last();
    const bool           showRes = state == S::Done && last;
    const int            W       = ui.width();

    // ---------------- Speedometer ----------------
    // The label row: the unit on the left; the top speed of the run (not for braking) or, while waiting, the GPS
    // quality (satellites, HDOP) on the right.
    ui.panel(7, 35, 150, 64, color::Panel);
    std::string maxText, gpsText;
    if (!brake && (state == S::Running || showRes)) {
        maxText = "MAX " + fmt("%.0f", toUnits(showRes ? last->maxKmh : meter_.maxKmh(), imp));
    } else if (meter_.hasSpeed()) {
        gpsText = "S" + fmt("%.0f", meter_.satellites()) + " H" + fmt("%.1f", meter_.hdop());
    }
    ui.label((std::string("SPD ") + speedUnit(imp)).c_str(), 15, 38);
    ui.text(maxText.empty() ? gpsText.c_str() : maxText.c_str(), 150, 38,
            maxText.empty() && !meter_.gpsGood() ? color::Yellow : color::Muted, Font::Small, Align::Right);
    const std::string speed = meter_.hasSpeed() ? fmt("%.0f", toUnits(meter_.speedKmh(), imp)) : std::string("--");
    ui.text(speed.c_str(), 15, 56, color::White, Font::Big);

    // ---------------- Time of the run ----------------
    // The label row: the state on the left, the distance of the run in progress on the right.
    ui.panel(163, 35, 150, 64, color::Panel);
    const StateView sv        = describe(meter_, ctx.fix.valid);
    std::string     stateText = sv.text;
    uint32_t        shownMs   = 0;
    bool            haveTime  = false;
    if (state == S::Running) {
        shownMs  = meter_.elapsedMs(now);
        haveTime = true;
    } else if (showRes) {
        if (last->brake) {
            shownMs  = last->brakeMs;
            haveTime = true;
        } else if (const AccelMark* h = headline(*last)) {
            shownMs   = h->timeMs;
            haveTime  = true;
            stateText = stateText + " " + h->label;
        }
    }
    const std::string distText = state == S::Running ? fmt("%.0f", meter_.distanceM(now)) + " m" : std::string();
    ui.text(stateText.c_str(), 171, 38, sv.color);
    ui.text(distText.c_str(), W - 15, 38, color::Muted, Font::Small, Align::Right);

    const std::string big =
        haveTime ? (state == S::Running ? liveSeconds(shownMs) : seconds(shownMs)) : std::string("0.00");
    ui.text(big.c_str(), 171, 56, haveTime ? color::White : color::Muted, Font::Big);

    // ---------------- Marks ----------------
    ui.panel(7, 104, 150, 61, color::Panel);
    ui.panel(163, 104, 150, 61, color::Panel);
    constexpr int Y0 = 107, PITCH = 14;

    if (!brake) {
        const char* const* speedRows = imp ? SPEED_ROWS_IMPERIAL : SPEED_ROWS_METRIC;
        const char* const* distRows  = imp ? DIST_ROWS_IMPERIAL : DIST_ROWS_METRIC;
        for (int i = 0; i < 4; ++i) {
            const int y         = Y0 + i * PITCH;

            const AccelMark* ms = findMark(meter_.marks(), speedRows[i]);
            if (ms && ms->timeMs)
                drawRow(ui, 7, 150, y, speedRows[i], seconds(ms->timeMs), color::White);
            else
                drawRow(ui, 7, 150, y, speedRows[i], "--", color::Muted);

            const AccelMark* md = findMark(meter_.marks(), distRows[i]);
            if (md && md->timeMs) {
                drawRow(ui, 163, 150, y, distRows[i],
                        seconds(md->timeMs) + "/" + fmt("%.0f", toUnits(md->trapKmh, imp)), color::White);
            } else {
                drawRow(ui, 163, 150, y, distRows[i], "--", color::Muted);
            }
        }
    } else {
        // braking: the last result on the left, the previous runs on the right
        const bool have = showRes && last->brake;
        drawRow(ui, 7, 150, Y0, "TIME", have ? seconds(last->brakeMs) + " s" : "--",
                have ? color::White : color::Muted);
        drawRow(ui, 7, 150, Y0 + PITCH, "DIST", have ? fmt("%.1f", last->brakeM) + " m" : "--",
                have ? color::White : color::Muted);
        drawRow(ui, 7, 150, Y0 + 2 * PITCH, "AVG G", have ? fmt("%.2f", last->avgG) : "--",
                have ? color::White : color::Muted);
        drawRow(ui, 7, 150, Y0 + 3 * PITCH, "PEAK G", have ? fmt("%.2f", last->peakG) : "--",
                have ? color::White : color::Muted);

        drawRow(ui, 163, 150, Y0, "FROM", fmt("%.0f", (double)cfgNow.brakeFrom) + " " + speedUnit(imp), color::Cyan);
        int         row  = 1;
        const auto& hist = meter_.history();
        for (size_t i = hist.size(); i-- > 0 && row < 4;) {
            if (!hist[i].brake) continue;
            char l[12];
            snprintf(l, sizeof(l), "#%u", (unsigned)hist[i].number);
            drawRow(ui, 163, 150, Y0 + row * PITCH, l, fmt("%.1f", hist[i].brakeM) + " m",
                    hist[i].comparable() ? color::White : color::Muted);
            ++row;
        }
    }
}

// ------------------------------------------------------------------ Menus

std::shared_ptr<Menu> AccelScreen::makeMainMenu(size_t selected) {
    std::vector<PickItem> items;

    if (meter_.running()) { // the settings can't change under a run
        if (!meter_.brakeMode()) {
            items.push_back({"End run, keep result", "",
                             [this](MenuManager& m) {
                                 meter_.endRun();
                                 m.closeAll();
                             },
                             false});
        }
        items.push_back({"Discard run", "",
                         [this](MenuManager& m) {
                             meter_.disarm();
                             m.closeAll();
                         },
                         false});
        items.push_back({"Close", "", nullptr, false});
        return std::make_shared<PickerMenu>("ACCELERATION", std::move(items), 0);
    }

    const AccelSettings s     = meter_.settings();
    const bool          brake = s.mode == AccelSettings::Brake;
    const bool          imp   = s.imperial;

    // A toggle changes the settings and rebuilds the menu in place, the selection stays on the changed item.
    auto edit = [this](size_t at, std::function<void(AccelSettings&)> change) {
        return [this, at, change](MenuManager& m) {
            AccelSettings n = meter_.settings();
            change(n);
            apply(n);
            m.close();
            m.open(makeMainMenu(at));
        };
    };

    items.push_back({meter_.armed() ? "Disarm" : "Arm", meter_.armed() ? "waiting" : "",
                     [this](MenuManager& m) {
                         if (meter_.armed())
                             meter_.disarm();
                         else
                             meter_.arm();
                         m.closeAll();
                     },
                     meter_.armed()});

    items.push_back({"Mode", brake ? "Braking" : "Acceleration",
                     edit(items.size(),
                          [](AccelSettings& n) {
                              n.mode = n.mode == AccelSettings::Brake ? AccelSettings::Accel : AccelSettings::Brake;
                          }),
                     false});

    items.push_back({"Units", imp ? "mph" : "km/h",
                     edit(items.size(),
                          [](AccelSettings& n) {
                              n.imperial  = !n.imperial;
                              n.brakeFrom = n.imperial ? 60 : 100;
                          }),
                     false});

    if (!brake) {
        items.push_back({"Rollout", s.rollout ? "1 ft" : "off",
                         edit(items.size(), [](AccelSettings& n) { n.rollout = !n.rollout; }), false});

        const size_t rangeAt   = items.size();
        char         range[24] = "off";
        if (s.customTo > s.customFrom)
            snprintf(range, sizeof(range), "%u-%u", (unsigned)s.customFrom, (unsigned)s.customTo);
        items.push_back(
            {"Custom range", range, [this, rangeAt](MenuManager& m) { m.open(makeRangeMenu(rangeAt)); }, false});

        const size_t distAt   = items.size();
        char         dist[24] = "off";
        if (s.customDistM > 0) snprintf(dist, sizeof(dist), "%u m", (unsigned)s.customDistM);
        items.push_back({"Custom distance", dist,
                         [this, s, distAt](MenuManager& m) {
                             m.open(makeValuePicker("CUSTOM DISTANCE",
                                                    {0, 30, 50, 100, 150, 200, 300, 500, 800, 1200, 2000},
                                                    s.customDistM, " m", "off", distAt,
                                                    [](AccelSettings& n, uint16_t v) { n.customDistM = v; }));
                         },
                         false});
    } else {
        const size_t brakeAt = items.size();
        char         from[24];
        snprintf(from, sizeof(from), "%u %s", (unsigned)s.brakeFrom, speedUnit(imp));
        items.push_back({"Brake from", from,
                         [this, s, brakeAt](MenuManager& m) {
                             m.open(makeValuePicker("BRAKE FROM", {60, 100, 130, 160, 200}, s.brakeFrom,
                                                    s.imperial ? " mph" : " km/h", nullptr, brakeAt,
                                                    [](AccelSettings& n, uint16_t v) { n.brakeFrom = v; }));
                         },
                         false});
    }

    if (!meter_.history().empty()) {
        items.push_back({"Results", std::to_string(meter_.history().size()),
                         [this](MenuManager& m) { m.open(makeResultsMenu()); }, false});
    }
    items.push_back({"Close", "", nullptr, false});

    return std::make_shared<PickerMenu>("ACCELERATION", std::move(items), selected);
}

std::shared_ptr<Menu> AccelScreen::makeValuePicker(const char* title, const std::vector<uint16_t>& values,
                                                   uint16_t current, const char* suffix, const char* zeroLabel,
                                                   size_t mainAt, std::function<void(AccelSettings&, uint16_t)> set) {
    std::vector<PickItem> items;
    size_t                selected = 0;
    for (size_t i = 0; i < values.size(); ++i) {
        const uint16_t v = values[i];
        char           label[24];
        if (v == 0 && zeroLabel)
            snprintf(label, sizeof(label), "%s", zeroLabel);
        else
            snprintf(label, sizeof(label), "%u%s", (unsigned)v, suffix);
        if (v == current) selected = i;
        items.push_back({label, "",
                         [this, v, mainAt, set](MenuManager& m) {
                             AccelSettings n = meter_.settings();
                             set(n, v);
                             apply(n);
                             m.closeAll();
                             m.open(makeMainMenu(mainAt));
                         },
                         v == current});
    }
    return std::make_shared<PickerMenu>(title, std::move(items), selected);
}

std::shared_ptr<Menu> AccelScreen::makeRangeMenu(size_t mainAt) {
    const AccelSettings s  = meter_.settings();
    const bool          on = s.customTo > s.customFrom;

    std::vector<uint16_t> froms, tos;
    for (uint16_t v = 0; v <= 290; v += 10) froms.push_back(v);
    for (uint16_t v = 10; v <= 300; v += 10) tos.push_back(v);

    std::vector<PickItem> items;
    char                  f[24], t[24];
    snprintf(f, sizeof(f), "%u %s", (unsigned)s.customFrom, speedUnit(s.imperial));
    snprintf(t, sizeof(t), "%u %s", (unsigned)(on ? s.customTo : 0), speedUnit(s.imperial));
    items.push_back({"From", f,
                     [this, s, froms, mainAt](MenuManager& m) {
                         m.open(makeValuePicker("RANGE FROM", froms, s.customFrom, s.imperial ? " mph" : " km/h",
                                                nullptr, mainAt, [](AccelSettings& n, uint16_t v) {
                                                    n.customFrom = v;
                                                    if (n.customTo <= v) n.customTo = v + 10;
                                                }));
                     },
                     false});
    items.push_back({"To", on ? t : "off",
                     [this, s, tos, mainAt](MenuManager& m) {
                         m.open(makeValuePicker("RANGE TO", tos, s.customTo, s.imperial ? " mph" : " km/h", nullptr,
                                                mainAt, [](AccelSettings& n, uint16_t v) {
                                                    n.customTo = v;
                                                    if (n.customFrom >= v) n.customFrom = 0;
                                                }));
                     },
                     false});
    items.push_back({"Off", "",
                     [this, mainAt](MenuManager& m) {
                         AccelSettings n = meter_.settings();
                         n.customFrom = n.customTo = 0;
                         apply(n);
                         m.closeAll();
                         m.open(makeMainMenu(mainAt));
                     },
                     !on});
    return std::make_shared<PickerMenu>("CUSTOM RANGE", std::move(items), 0);
}

std::shared_ptr<Menu> AccelScreen::makeResultsMenu() {
    std::vector<PickItem> items;

    if (const AccelResult* r = meter_.last()) {
        const AccelResult copy = *r;
        items.push_back({"Last run", "#" + std::to_string(r->number),
                         [this, copy](MenuManager& m) { m.open(makeResultMenu(copy)); }, false});
    }
    if (!meter_.history().empty() && !meter_.history().back().brake) {
        items.push_back({"Best of session", "", [this](MenuManager& m) { m.open(makeBestMenu()); }, false});
    }
    items.push_back({"History", std::to_string(meter_.history().size()),
                     [this](MenuManager& m) { m.open(makeHistoryMenu()); }, false});
    items.push_back({"Clear history", "",
                     [this](MenuManager& m) {
                         m.open(makeConfirmMenu("CLEAR HISTORY", "Delete all results?", [this] {
                             meter_.clearHistory();
                             menus_.closeAll();
                         }));
                     },
                     false});
    return std::make_shared<PickerMenu>("RESULTS", std::move(items), 0);
}

std::shared_ptr<Menu> AccelScreen::makeBestMenu() {
    std::vector<PickItem> items;
    for (const auto& b : meter_.bestOfSession()) {
        items.push_back({b.label, seconds(b.timeMs) + " s  #" + std::to_string(b.run), nullptr, false});
    }
    if (items.empty()) items.push_back({"No runs yet", "", nullptr, false});
    return std::make_shared<PickerMenu>("BEST OF SESSION", std::move(items), 0);
}

std::shared_ptr<Menu> AccelScreen::makeHistoryMenu() {
    std::vector<PickItem> items;
    const auto&           hist = meter_.history();
    for (size_t i = hist.size(); i-- > 0;) { // newest first
        const AccelResult& r = hist[i];
        std::string        value;
        if (r.brake) {
            value = fmt("%.1f", r.brakeM) + " m";
        } else if (const AccelMark* h = headline(r)) {
            value = h->label + "  " + seconds(h->timeMs);
        } else {
            value = "no marks";
        }
        const uint16_t number = r.number;
        items.push_back({std::string(r.brake ? "Brake " : "Run ") + std::to_string(r.number), value,
                         [this, number](MenuManager& m) {
                             for (const auto& x : meter_.history()) {
                                 if (x.number == number) {
                                     m.open(makeResultMenu(x));
                                     break;
                                 }
                             }
                         },
                         !r.comparable()});
    }
    if (items.empty()) items.push_back({"No runs yet", "", nullptr, false});
    return std::make_shared<PickerMenu>("HISTORY", std::move(items), 0);
}

// All values of one run (the statistics shown after a run).
std::shared_ptr<Menu> AccelScreen::makeResultMenu(const AccelResult& r) {
    std::vector<PickItem> items;
    auto                  add = [&items](const std::string& label, const std::string& value, bool marked = false) {
        items.push_back({label, value, nullptr, marked});
    };
    const bool  imp  = r.imperial;
    const char* unit = speedUnit(imp);

    if (!r.brake) {
        // The best marks are highlighted only when there are other comparable runs to be better than.
        size_t comparable = 0;
        for (const auto& h : meter_.history()) {
            if (!h.brake && h.imperial == r.imperial && h.rollout == r.rollout && h.comparable()) ++comparable;
        }
        const auto best = comparable >= 2 ? meter_.bestOfSession() : std::vector<AccelMeter::Best>();
        bool       any  = false;
        for (const auto& m : r.marks) {
            if (!m.timeMs) continue;
            any           = true;
            std::string v = seconds(m.timeMs) + " s";
            if (m.distance) v += "  " + fmt("%.0f", toUnits(m.trapKmh, imp)) + " " + unit; // the trap speed
            bool isBest = false;
            for (const auto& b : best) isBest = isBest || (b.label == m.label && b.run == r.number);
            add(m.label, v, isBest);
        }
        if (!any) add("No marks reached", "");
        add("Max speed", fmt("%.0f", toUnits(r.maxKmh, imp)) + " " + unit);
        add("Peak G", fmt("%.2f", r.peakG) + " g");
        add("Distance", fmt("%.0f", r.distanceM) + " m");
        add("Time to top speed", seconds(r.durationMs) + " s");
        if (r.rollout) add("Rollout", "1 ft");
    } else {
        add("Brake from", fmt("%.0f", toUnits(r.fromKmh, imp)) + " " + unit);
        add("Time to stop", seconds(r.brakeMs) + " s");
        add("Distance", fmt("%.1f", r.brakeM) + " m");
        add("Average decel", fmt("%.2f", r.avgG) + " g");
        add("Peak decel", fmt("%.2f", r.peakG) + " g");
    }

    add("GPS", "sats " + fmt("%.0f", (double)r.minSats) + ", HDOP " + fmt("%.1f", r.maxHdop));
    if (r.end == AccelResult::End::GpsLost) add("Warning", "GPS lost: partial result", true);
    if (r.suspicious) add("Warning", "implausible: check GPS", true);
    if (r.lowQuality) add("Warning", "weak GPS during the run", true);
    if (r.interpolated) add("Note", "a GPS epoch was bridged");

    char title[24];
    snprintf(title, sizeof(title), "%s %u", r.brake ? "BRAKE" : "RUN", (unsigned)r.number);
    return std::make_shared<PickerMenu>(title, std::move(items), 0);
}
