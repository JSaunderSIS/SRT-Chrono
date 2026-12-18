#include "MainScreen.h"

void MainScreen::draw(Ui& ui, const ScreenContext& ctx) {
    const GpsFix&   fix = ctx.fix;
    const UiStatus& st  = ctx.status;

    const int       W   = ui.width();
    const int       H   = ui.height();
    char            value[24];

    // Speed
    ui.panel(7, 35, 185, 87, color::Panel);
    ui.label("VEHICLE SPEED", 17, 43);

    snprintf(value, sizeof(value), "%.1f", fix.valid ? fix.speedKmh : 0.0);
    ui.text(value, 15, 63, fix.valid ? color::White : color::Muted, Font::Big);
    ui.text("km/h", 145, 104, color::Green);

    // Satellites / HDOP
    ui.panel(199, 35, W - 206, 87, color::Panel);
    ui.label("SATELLITES", 208, 43);

    snprintf(value, sizeof(value), "%u", (unsigned)fix.satellites);
    ui.text(value, 208, 63, color::Cyan, Font::Big);

    ui.label("HDOP", 208, 104);
    snprintf(value, sizeof(value), "%.1f", fix.hdopValid ? fix.hdop : 0.0);
    ui.text(value, 258, 104, color::White);

    // Bottom panels
    const int bottomY = 129;
    const int bottomH = H - bottomY - 5;
    ui.panel(7, bottomY, 98, bottomH, color::Panel2, 5);
    ui.panel(111, bottomY, 98, bottomH, color::Panel2, 5);
    ui.panel(215, bottomY, W - 222, bottomH, color::Panel2, 5);

    ui.label("GPS RATE", 13, bottomY + 3);
    snprintf(value, sizeof(value), "%.1f Hz", st.gpsRateHz);
    ui.text(value, 13, bottomY + 17, st.gpsRateHz >= cfg::GPS_RATE_HZ - 0.5f ? color::Green : color::Yellow);

    ui.label("ALTITUDE", 117, bottomY + 3);
    snprintf(value, sizeof(value), "%.0f m", fix.altitude);
    ui.text(value, 117, bottomY + 17, color::White);

    ui.label("BLE", 221, bottomY + 3);
    ui.text(st.bleConnected ? "ONLINE" : "WAIT", 221, bottomY + 17, st.bleConnected ? color::Green : color::Red);
}
