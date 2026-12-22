#include "SpeedometerScreen.h"

namespace {

std::string fmt(const char* f, double v) {
    char b[32];
    snprintf(b, sizeof(b), f, v);
    return b;
}

const char* getSpeedTitle(double speed) {
    if (speed < 5) return "AFK";
    if (speed < 10) return "Grandpa";
    if (speed < 20) return "NPC";
    if (speed < 30) return "Scooter Boy";
    if (speed < 40) return "Delivery Guy";
    if (speed < 50) return "Fast & Curious";
    if (speed < 70) return "Road Menace";
    if (speed < 90) return "Speed Junkie";
    if (speed < 110) return "Tokyo Drifter";
    if (speed < 130) return "Need for Sleep";
    if (speed < 150) return "Rocket League";
    if (speed < 170) return "Missile Boy";
    if (speed < 190) return "NASA Intern";
    if (speed < 220) return "Top Gun";
    if (speed < 250) return "Warp Goblin";
    if (speed < 300) return "FBI Wanted";
    return "Physics.exe";
}

} // namespace

void SpeedometerScreen::draw(Ui& ui, const ScreenContext& ctx) {
    const GpsFix&   fix = ctx.fix;
    const UiStatus& st  = ctx.status;

    const int W         = ui.width();
    const int H         = ui.height();
    char      value[24];

    const int x = 7;
    const int y = Ui::CONTENT_TOP;
    const int w = W - 14;
    const int h = H - y - 5;

    ui.panel(x, y, w, h, color::Panel);

    // Top
    ui.label("VEHICLE SPEED", 15, y + 5);
    std::string gpsText = "SATS " + fmt("%.0f", fix.satellites) + " HDOP " + fmt("%.1f", fix.hdop);
    ui.text(gpsText.c_str(), W - 15, y + 5, color::Muted, Font::Small, Align::Right);

    // Speed
    snprintf(value, sizeof(value), "%.1f", fix.valid ? fix.speedKmh : 0.0);
    ui.text(value, W / 2, 63, fix.valid ? color::White : color::Muted, Font::Large, Align::Center);

    // Bottom
    ui.text(fix.valid ? getSpeedTitle(fix.speedKmh) : "NO GPS", W / 2, 145, color::Muted, Font::Small, Align::Center);
    ui.text("km/h", W - 15, 145, color::Green, Font::Small, Align::Right);
}