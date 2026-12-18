#include "StatsScreen.h"
#include "GpsReceiver.h"
#include "RaceChronoBle.h"

namespace {

void formatDuration(char* buf, size_t size, uint32_t ms) {
    const uint32_t s = ms / 1000;
    snprintf(buf, size, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60),
             (unsigned long)(s % 60));
}

// A "key - value" row inside a panel
void drawRow(Ui& ui, int px, int pw, int y, const char* key, const char* value, uint16_t valueColor) {
    ui.label(key, px + 9, y);
    ui.text(value, px + pw - 9, y, valueColor, Font::Small, Align::Right);
}

} // namespace

void StatsScreen::onUserShort(uint32_t) {
    gps_.resetStats();
    ble_.resetStats();
    Serial.println("Statistics reset");
}

void StatsScreen::draw(Ui& ui, const ScreenContext& ctx) {
    const int     W = ui.width();
    char          value[24];

    const int     panelY = Ui::CONTENT_TOP;
    const int     panelH = 108;
    const int     panelW = 150;
    const int     leftX  = 7;
    const int     rightX = W - 7 - panelW;
    constexpr int ROW0   = 24;
    constexpr int PITCH  = 16;

    // GPS
    ui.panel(leftX, panelY, panelW, panelH, color::Panel);
    ui.text("GPS", leftX + 9, panelY + 5, color::Cyan);

    const uint32_t valid   = gps_.validCount();
    const uint32_t invalid = gps_.invalidCount();
    const uint32_t total   = valid + invalid;
    int            y       = panelY + ROW0;

    snprintf(value, sizeof(value), "%lu", (unsigned long)valid);
    drawRow(ui, leftX, panelW, y, "Valid", value, color::White);
    y += PITCH;

    snprintf(value, sizeof(value), "%lu", (unsigned long)invalid);
    drawRow(ui, leftX, panelW, y, "Lost", value, color::White);
    y += PITCH;

    if (total > 0) {
        const float ratio = 100.0f * (float)valid / (float)total;
        snprintf(value, sizeof(value), "%.1f %%", ratio);
        drawRow(ui, leftX, panelW, y, "Fix", value,
                ratio >= 95.0f   ? color::Green
                : ratio >= 80.0f ? color::Yellow
                                 : color::Red);
    } else {
        drawRow(ui, leftX, panelW, y, "Fix", "--", color::Muted);
    }
    y += PITCH;

    snprintf(value, sizeof(value), "%.1f Hz", ctx.status.gpsRateHz);
    drawRow(ui, leftX, panelW, y, "Rate", value,
            ctx.status.gpsRateHz >= cfg::GPS_RATE_HZ - 0.5f ? color::Green : color::Yellow);
    y += PITCH;

    snprintf(value, sizeof(value), "%.1f km/h", gps_.maxSpeedKmh());
    drawRow(ui, leftX, panelW, y, "Max", value, color::White);

    // BLE / System
    ui.panel(rightX, panelY, panelW, panelH, color::Panel);
    ui.text("BLE / SYSTEM", rightX + 9, panelY + 5, color::Cyan);

    y = panelY + ROW0;
    drawRow(ui, rightX, panelW, y, "BLE", ctx.status.bleConnected ? "ONLINE" : "WAIT",
            ctx.status.bleConnected ? color::Green : color::Red);
    y += PITCH;

    snprintf(value, sizeof(value), "%lu", (unsigned long)ble_.sentCount());
    drawRow(ui, rightX, panelW, y, "Sent", value, color::White);
    y += PITCH;

    snprintf(value, sizeof(value), "%lu", (unsigned long)ble_.failedCount());
    drawRow(ui, rightX, panelW, y, "Failed", value, ble_.failedCount() > 0 ? color::Yellow : color::White);
    y += PITCH;

    if (ctx.status.bleConnected) {
        formatDuration(value, sizeof(value), ble_.connectedForMs());
        drawRow(ui, rightX, panelW, y, "Linked", value, color::Green);
    } else {
        drawRow(ui, rightX, panelW, y, "Linked", "--", color::Muted);
    }
    y += PITCH;

    formatDuration(value, sizeof(value), ctx.now);
    drawRow(ui, rightX, panelW, y, "Uptime", value, color::White);

    // Hint
    ui.text("USER: reset counters", W / 2, panelY + panelH + 6, color::Muted, Font::Small, Align::Center);
}
