#include "AboutScreen.h"

namespace {

void drawRow(Ui& ui, int px, int pw, int y, const char* key, const char* value) {
    ui.label(key, px + 12, y);
    ui.text(value, px + pw - 12, y, color::White, Font::Small, Align::Right);
}

} // namespace

void AboutScreen::draw(Ui& ui, const ScreenContext&) {
    const int W = ui.width();
    const int H = ui.height();
    char      value[32];

    const int x = 7;
    const int y = Ui::CONTENT_TOP;
    const int w = W - 14;
    const int h = H - y - 5;

    ui.panel(x, y, w, h, color::Panel);

    ui.text(cfg::FW_NAME, x + 12, y + 6, color::White, Font::Medium);
    ui.label("https://github.com/JSaunderSIS/SRT-Chrono", x + 12, y + 32);

    int           row   = y + 52;
    constexpr int PITCH = 15;

    drawRow(ui, x, w, row, "Version", cfg::FW_VERSION);
    row += PITCH;

    drawRow(ui, x, w, row, "Commit", cfg::FW_COMMIT);
    row += PITCH;

    drawRow(ui, x, w, row, "Date", cfg::FW_DATE);
    row += PITCH;

    drawRow(ui, x, w, row, "Board", cfg::HW_NAME);
    row += PITCH;

    snprintf(value, sizeof(value), "%u Hz @ %lu", (unsigned)cfg::GPS_RATE_HZ, (unsigned long)cfg::GPS_WORK_BAUD);
    drawRow(ui, x, w, row, "GNSS", value);
}
