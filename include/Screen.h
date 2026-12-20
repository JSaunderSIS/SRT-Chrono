#pragma once
#include <memory>
#include <vector>
#include "Config.h"
#include "GpsFix.h"
#include "Ui.h"

// Data available to a screen when drawing.
struct ScreenContext {
        const GpsFix&   fix;
        const UiStatus& status;
        uint32_t        now;
};

// Base class of a screen. Derive from it, override the handlers you need and add an instance
// to ScreenManager (see setup() in main.cpp).
//
// Encoder rotation switches screens and is not passed to the screen.
// Holding USER opens the power menu on any screen - it is also handled globally.
// The other buttons are handled by each screen on its own; by default they do nothing.
// Button handlers are not called while a menu is open on top of the screen.
class Screen {
    public:
        virtual ~Screen()                 = default;

        // Name shown in the title bar.
        virtual const char* title() const = 0;

        virtual void onEnter(uint32_t now) {}        // the screen became active
        virtual void onLeave(uint32_t now) {}        // the screen is no longer active
        virtual void onUserShort(uint32_t now) {}    // USER short press
        virtual void onEncoderPress(uint32_t now) {} // encoder press

        // How often the screen is redrawn. A timer screen wants it more often than the others.
        virtual uint32_t redrawPeriodMs() const { return cfg::UI_PERIOD_MS; }

        // Draws the content area (y >= Ui::CONTENT_TOP). The title bar and presenting the frame are up to
        // ScreenManager.
        virtual void draw(Ui& ui, const ScreenContext& ctx) = 0;
};

// List of screens with cyclic switching (the first one follows the last one).
class ScreenManager {
    public:
        using ScreenPtr = std::shared_ptr<Screen>;

        // Order of adding = order of switching.
        void add(ScreenPtr screen);

        // Activates the first screen. Call once after add().
        void start(uint32_t now);

        // Input. transitions - raw encoder transitions (signed).
        void rotate(int32_t transitions, uint32_t now);
        void userShort(uint32_t now);
        void encoderPress(uint32_t now);

        // Drop accumulated rotation (while a menu is open the encoder turns the menu).
        void discardRotation() { acc_ = 0; }

        // true if the screen must be redrawn right away (screen changed or a button was pressed).
        // The flag is cleared on read.
        bool takeRedraw();

        void draw(Ui& ui, const ScreenContext& ctx);

        // Redraw period of the active screen.
        uint32_t redrawPeriodMs() const {
            return screens_.empty() ? cfg::UI_PERIOD_MS : screens_[current_]->redrawPeriodMs();
        }

        size_t count() const { return screens_.size(); }
        size_t index() const { return current_; }

    private:
        void switchTo(size_t index, uint32_t now);

        std::vector<ScreenPtr> screens_;
        size_t                 current_ = 0;
        int32_t                acc_     = 0;
        bool                   dirty_   = true;
};
