#include "Ui.h"
#include <LilyGo_LovyanGFX.h>
#include <algorithm>
#include "SplashScreen.h"

namespace {

LilyGo_T_Embed_CC1101 display;
LGFX_Sprite sprite(&display);

constexpr uint16_t C_BG     = color::Bg;
constexpr uint16_t C_PANEL  = color::Panel;
constexpr uint16_t C_PANEL2 = color::Panel2;
constexpr uint16_t C_WHITE  = color::White;
constexpr uint16_t C_MUTED  = color::Muted;
constexpr uint16_t C_GREEN  = color::Green;
constexpr uint16_t C_RED    = color::Red;
constexpr uint16_t C_CYAN   = color::Cyan;
constexpr uint16_t C_YELLOW = color::Yellow;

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

int Ui::width() const {
    return display.width();
}

int Ui::height() const {
    return display.height();
}

static const lgfx::IFont* fontFor(Font f) {
    switch (f) {
        case Font::Medium: return &fonts::Font4;
        case Font::Big: return &fonts::Font6;
        default: return &fonts::Font2;
    }
}

// ---------------------------------------------------------------- Screen frame

void Ui::beginFrame(const FrameHeader& h) {
    const int W = display.width();

    sprite.fillScreen(C_BG);

    // Title bar (common to all screens)
    sprite.fillRect(0, 0, W, 27, C_PANEL);
    sprite.fillRect(0, 26, W, 2, C_GREEN);

    sprite.setFont(&fonts::Font2);
    sprite.setTextColor(C_WHITE);
    sprite.drawString(h.title, 9, 6);

    // GPS in the center, color indicates the state.
    sprite.setTextColor(h.gpsValid ? C_GREEN : C_RED);
    sprite.drawCentreString("GPS", W / 2, 6);

    // Screen indicator: dots between "GPS" and the battery
    if (h.pageCount > 1) {
        constexpr int AREA_L = 182, AREA_R = 228;
        if (h.pageCount <= 8) {
            const int pitch = std::min<int>(12, (AREA_R - AREA_L) / (int)h.pageCount);
            const int total = pitch * ((int)h.pageCount - 1);
            const int x0 = (AREA_L + AREA_R) / 2 - total / 2;
            for (size_t i = 0; i < h.pageCount; ++i) {
                if (i == h.page) sprite.fillCircle(x0 + (int)i * pitch, 13, 3, C_CYAN);
                else sprite.fillCircle(x0 + (int)i * pitch, 13, 2, C_MUTED);
            }
        } else {
            // too many screens for dots - show "n/N"
            char buf[12];
            snprintf(buf, sizeof(buf), "%u/%u", (unsigned)(h.page + 1), (unsigned)h.pageCount);
            sprite.setTextColor(C_MUTED);
            sprite.drawCentreString(buf, (AREA_L + AREA_R) / 2, 6);
        }
    }

    // Battery on the right
    if (h.status) drawBattery(7, h.status->batteryVoltageMv, h.status->batteryCharging);

    // sprite.setTextColor(C_MUTED);
    // sprite.drawString("GPS", W - 65, 6);
    // sprite.fillCircle(W - 10, 13, 4, h.gpsValid ? C_GREEN : C_RED);
}

void Ui::endFrame() {
    sprite.pushSprite(0, 0);
}

// ---------------------------------------------------------------- Primitives

void Ui::panel(int x, int y, int w, int h, uint16_t fill, int radius) {
    sprite.fillRoundRect(x, y, w, h, radius, fill);
}

void Ui::text(const char* str, int x, int y, uint16_t col, Font font, Align align) {
    sprite.setFont(fontFor(font));
    sprite.setTextColor(col);
    switch (align) {
        case Align::Center: sprite.drawCentreString(str, x, y); break;
        case Align::Right: sprite.drawRightString(str, x, y); break;
        default: sprite.drawString(str, x, y); break;
    }
}

void Ui::label(const char* str, int x, int y) {
    text(str, x, y, C_MUTED, Font::Small);
}

int Ui::textWidth(const char* str, Font font) {
    return sprite.textWidth(str, fontFor(font));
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
