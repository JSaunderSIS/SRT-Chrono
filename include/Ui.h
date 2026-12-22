#pragma once
#include "Config.h"

// Palette (RGB565).
namespace color {
constexpr uint16_t Bg     = 0x0861;
constexpr uint16_t Panel  = 0x10A3;
constexpr uint16_t Panel2 = 0x1945;
constexpr uint16_t White  = 0xFFFF;
constexpr uint16_t Muted  = 0x8D13;
constexpr uint16_t Green  = 0x3F6D;
constexpr uint16_t Red    = 0xF986;
constexpr uint16_t Cyan   = 0x5DFF;
constexpr uint16_t Yellow = 0xFFE0;
} // namespace color

// Font sizes. Big contains only digits and the characters
enum class Font : uint8_t { Small, Medium, Big, Large };
enum class Align : uint8_t { Left, Center, Right };

struct UiStatus {
        bool     bleConnected     = false;
        float    gpsRateHz        = 0;
        uint16_t batteryVoltageMv = 0;
        bool     batteryCharging  = false;
};

// Data for the title bar. It is drawn the same way on top of every screen
struct FrameHeader {
        const char*     title     = "";
        bool            gpsValid  = false;
        const UiStatus* status    = nullptr;
        size_t          page      = 0; // current screen index
        size_t          pageCount = 1; // total number of screens (the indicator is drawn when > 1)
};

struct DialogButton {
        const char* label;
        bool        danger; // selected button is red, otherwise green
};

struct DialogView {
        const char*         title       = "";
        const char*         message     = ""; // may be empty
        const DialogButton* buttons     = nullptr;
        size_t              buttonCount = 0;
        size_t              selected    = 0;
};

// A row of a scrollable list (see Ui::drawList).
struct ListRow {
        const char* label;
        const char* value;  // right-aligned, may be empty
        bool        marked; // highlighted (current choice, best lap...)
};

struct ListView {
        const char*    title    = "";
        const ListRow* rows     = nullptr;
        size_t         count    = 0;
        size_t         selected = 0;
};

// Rendering. The display library is included only in Ui.cpp.
// A screen is drawn between beginFrame() and endFrame(): beginFrame() clears the frame and draws the
// title bar, then the screen draws its own area (y >= CONTENT_TOP) with panel()/text()/label(),
// and endFrame() pushes the frame to the display. ScreenManager does this - a screen only implements draw().
// New screen - Screen subclass; new menu - Menu subclass.
class Ui {
    public:
        // Top of the content area below the title bar.
        static constexpr int CONTENT_TOP = 35;

        bool begin();
        int width() const;
        int height() const;

        void drawMessage(const char* text);
        void drawSplash();
        void drawDialog(const DialogView& view); // modal dialog with a row of buttons (up to ~3)
        void drawList(const ListView& view);     // modal scrollable list (menus with many items)
        void sleep();                            // turn off the backlight

        // The display shares the SPI bus (SCK/MOSI) with the SD card. Around SD access: releaseBus(), SD work,
        // initBus().
        void releaseBus();
        void initBus();

        // Screen frame
        void beginFrame(const FrameHeader& header);
        void endFrame();

        // Primitives for screens
        void panel(int x, int y, int w, int h, uint16_t fill = color::Panel, int radius = 8);
        void text(const char* str, int x, int y, uint16_t col = color::White, Font font = Font::Small,
                  Align align = Align::Left);
        void label(const char* str, int x, int y); // muted caption (Small, Muted)
        int textWidth(const char* str, Font font = Font::Small);
};
