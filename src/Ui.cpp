#include "Ui.h"
#include <LilyGo_LovyanGFX.h>
#include "SplashScreen.h"

namespace {

LilyGo_T_Embed_CC1101 display;
LGFX_Sprite sprite(&display);

constexpr uint16_t C_BG     = 0x0861;
constexpr uint16_t C_PANEL  = 0x10A3;
constexpr uint16_t C_PANEL2 = 0x1945;
constexpr uint16_t C_WHITE  = 0xFFFF;
constexpr uint16_t C_MUTED  = 0x8D13;
constexpr uint16_t C_GREEN  = 0x3F6D;
constexpr uint16_t C_RED    = 0xF986;
constexpr uint16_t C_CYAN   = 0x5DFF;
constexpr uint16_t C_YELLOW = 0xFFE0;

void drawLabel(const char* text, int x, int y) {
    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_MUTED);
    sprite.drawString(text, x, y);
}

void drawValue(const char* text, int x, int y, uint16_t color) {
    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(color);
    sprite.drawString(text, x, y);
}

void drawBattery(int y, uint16_t voltageMv, bool charging) {
    // Voltage-based level estimation
    const int level = constrain(map(voltageMv, 3300, 4200, 0, 100), 0, 100);

    const uint16_t color = voltageMv <= 3600 ? C_RED :
                           voltageMv <= 3850 ? C_YELLOW :
                                               C_GREEN;

    sprite.setFont(&fonts::Font2);

    // voltage rext
    char text[10];

    if (voltageMv > 0) {
        snprintf(text, sizeof(text), "%.2fV", voltageMv / 1000.0f);
    } else {
        snprintf(text, sizeof(text), "--.--V");
    }

    const int textWidth = sprite.textWidth(text);

    // battery on the right
    const int bx = display.width() - 9 - 24;

    sprite.setTextColor(C_WHITE);
    sprite.drawString(text, bx - textWidth - 6, y);

    sprite.drawRoundRect(bx, y, 22, 16, 2, color); // enclosure
    
    sprite.fillRect(bx + 22, y + 5, 2, 6, color); // contact

    if (charging) { // lightning if charging
        sprite.fillTriangle(
            bx + 12, y + 2,
            bx + 7, y + 9,
            bx + 11, y + 9,
            C_YELLOW
        );
        sprite.fillTriangle(
            bx + 11, y + 8,
            bx + 15, y + 8,
            bx + 9, y + 14,
            C_YELLOW
        );
    } else if (voltageMv > 0) { // fill
        const int fillWidth = (18 * level) / 100;
        if (fillWidth > 0) {
            sprite.fillRect(
                bx + 2, y + 2,
                fillWidth, 12,
                color
            );
        }
    }
}

}  // namespace

bool Ui::begin() {
    display.begin(3);
    display.setBrightness(cfg::BACKLIGHT);
    sprite.setColorDepth(16);
    if (!sprite.createSprite(display.width(), display.height())) {
        Serial.println("ERROR: Sprite allocation failed!");
        return false;
    }
    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_WHITE);
    return true;
}

void Ui::drawMessage(const char* text) {
    sprite.fillScreen(TFT_BLACK);
    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_WHITE);
    sprite.drawString(text, 10, 10);
    sprite.pushSprite(0, 0);
}

void Ui::drawSplash() {
    sprite.fillScreen(TFT_BLACK);

    sprite.setSwapBytes(true);

    // calculating center for universality
    const int x = (display.width() - SplashScreen_width) / 2;
    const int y = (display.height() - SplashScreen_height) / 2;

    sprite.pushImage(x, y, SplashScreen_width, SplashScreen_height, SplashScreen);

    sprite.pushSprite(0, 0);
}

void Ui::sleep() {
    display.setBrightness(0);
}

void Ui::drawMain(const GpsFix& fix, const UiStatus& st) {
    const int W = display.width();
    const int H = display.height();
    char value[24];

    sprite.fillScreen(C_BG);

    // Title
    sprite.fillRect(0, 0, W, 27, C_PANEL);
    sprite.fillRect(0, 26, W, 2, C_GREEN);

    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_WHITE);
    sprite.drawString("SRT-Chrono", 9, 6);

    // GPS in the center, color indicates the state.
    sprite.setTextColor(fix.valid ? C_GREEN : C_RED);
    sprite.drawCentreString("GPS", W / 2, 6);

    // Battery on the right
    drawBattery(7, st.batteryVoltageMv, st.batteryCharging);
    
    // sprite.setTextColor(C_MUTED);
    // sprite.drawString("GPS", W - 65, 6);
    // sprite.fillCircle(W - 10, 13, 4, fix.valid ? C_GREEN : C_RED);

    // Speed
    sprite.fillRoundRect(7, 35, 185, 87, 8, C_PANEL);
    drawLabel("VEHICLE SPEED", 17, 43);

    snprintf(value, sizeof(value), "%.1f", fix.valid ? fix.speedKmh : 0.0);
    sprite.setFont(&fonts::Font6);
    sprite.setTextColor(fix.valid ? C_WHITE : C_MUTED);
    sprite.drawString(value, 15, 63);

    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_GREEN);
    sprite.drawString("km/h", 145, 104);

    // Satellites / HDOP
    sprite.fillRoundRect(199, 35, W - 206, 87, 8, C_PANEL);
    drawLabel("SATELLITES", 208, 43);

    snprintf(value, sizeof(value), "%u", (unsigned)fix.satellites);
    sprite.setFont(&fonts::Font6);
    sprite.setTextColor(C_CYAN);
    sprite.drawString(value, 208, 63);

    drawLabel("HDOP", 208, 104);
    snprintf(value, sizeof(value), "%.1f", fix.hdopValid ? fix.hdop : 0.0);
    drawValue(value, 258, 104, C_WHITE);

    // Bottom panels
    const int bottomY = 129;
    const int bottomH = H - bottomY - 5;
    sprite.fillRoundRect(7,   bottomY, 98,      bottomH, 5, C_PANEL2);
    sprite.fillRoundRect(111, bottomY, 98,      bottomH, 5, C_PANEL2);
    sprite.fillRoundRect(215, bottomY, W - 222, bottomH, 5, C_PANEL2);

    drawLabel("GPS RATE", 13, bottomY + 3);
    snprintf(value, sizeof(value), "%.1f Hz", st.gpsRateHz);
    drawValue(value, 13, bottomY + 17,
              st.gpsRateHz >= cfg::GPS_RATE_HZ - 0.5f ? C_GREEN : C_YELLOW);

    drawLabel("ALTITUDE", 117, bottomY + 3);
    snprintf(value, sizeof(value), "%.0f m", fix.altitude);
    drawValue(value, 117, bottomY + 17, C_WHITE);

    drawLabel("BLE", 221, bottomY + 3);
    drawValue(st.bleConnected ? "ONLINE" : "WAIT", 221, bottomY + 17,
              st.bleConnected ? C_GREEN : C_RED);

    sprite.pushSprite(0, 0);
}

void Ui::drawDialog(const DialogView& v) {
    const int W = display.width();
    const int H = display.height();

    const int boxW = 230;
    const int boxH = 120;
    const int x = (W - boxW) / 2;
    const int y = (H - boxH) / 2;

    sprite.fillRect(0, 0, W, H, C_BG);
    sprite.fillRoundRect(x, y, boxW, boxH, 8, C_PANEL);
    sprite.drawRoundRect(x, y, boxW, boxH, 8, C_CYAN);

    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_WHITE);
    sprite.drawCentreString(v.title, W / 2, y + 8);

    int buttonsY = y + 34;
    if (v.message && v.message[0]) {
        sprite.drawCentreString(v.message, W / 2, y + 30);
        buttonsY = y + 52;
    }

    const int n = (int)v.buttonCount;
    if (n > 0) {
        const int margin = 12;
        const int gap = 8;
        const int bw = (boxW - 2 * margin - gap * (n - 1)) / n;

        for (int i = 0; i < n; ++i) {
            const int bx = x + margin + i * (bw + gap);
            const bool selected = ((size_t)i == v.selected);
            const uint16_t color = selected ? (v.buttons[i].danger ? C_RED : C_GREEN) : C_MUTED;

            sprite.fillRoundRect(bx, buttonsY, bw, 26, 5, color);
            sprite.setTextColor(C_WHITE);
            sprite.drawCentreString(v.buttons[i].label, bx + bw / 2, buttonsY + 5);
        }
    }

    sprite.setTextColor(C_MUTED);
    sprite.drawCentreString("Rotate: select   Press: OK", W / 2, y + 84);
    sprite.drawCentreString("USER: cancel", W / 2, y + 101);

    sprite.pushSprite(0, 0);
}
