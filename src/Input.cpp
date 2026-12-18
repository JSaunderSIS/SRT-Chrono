#include "Input.h"
#include <driver/gpio.h>

// ---------------- Button ----------------

Button::Button(int pin, uint32_t longPressMs, bool activeLow)
    : pin_(pin), longMs_(longPressMs), activeLow_(activeLow) {}

void Button::begin() {
    pinMode(pin_, activeLow_ ? INPUT_PULLUP : INPUT_PULLDOWN);
    raw_ = stable_ = (digitalRead(pin_) == (activeLow_ ? LOW : HIGH));
    // The button could have been held since boot (e.g., after wake-up):
    // we don't generate Pressed, LongPress, or ShortPress from that.
    longFired_     = stable_;
    changedAt_ = pressedAt_ = millis();
}

Button::Event Button::update(uint32_t now) {
    const bool active = (digitalRead(pin_) == (activeLow_ ? LOW : HIGH));
    if (active != raw_) {
        raw_       = active;
        changedAt_ = now;
    }

    Event ev = Event::None;

    if (raw_ != stable_ && now - changedAt_ >= DEBOUNCE_MS) {
        stable_ = raw_;
        if (stable_) {
            pressedAt_ = now;
            longFired_ = false;
            ev         = Event::Pressed;
        } else if (!longFired_) {
            ev = Event::ShortPress;
        }
    }

    if (stable_ && !longFired_ && longMs_ != 0 && now - pressedAt_ >= longMs_) {
        longFired_ = true;
        ev         = Event::LongPress;
    }
    return ev;
}

// ---------------- Encoder ----------------

namespace {
// Index: (prev << 2) | cur, state = (A << 1) | B.
// Invalid transitions (bounce) gives 0.
static const DRAM_ATTR int8_t kQuadTable[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
} // namespace

Encoder::Encoder(int pinA, int pinB) : pinA_(pinA), pinB_(pinB) {}

void Encoder::begin() {
    pinMode(pinA_, INPUT_PULLUP);
    pinMode(pinB_, INPUT_PULLUP);
    prev_ = (digitalRead(pinA_) << 1) | digitalRead(pinB_);
    attachInterruptArg(pinA_, &Encoder::isr, this, CHANGE);
    attachInterruptArg(pinB_, &Encoder::isr, this, CHANGE);
}

void IRAM_ATTR Encoder::isr(void* arg) { static_cast<Encoder*>(arg)->handle(); }

void IRAM_ATTR Encoder::handle() {
    const uint8_t cur = (gpio_get_level((gpio_num_t)pinA_) << 1) | gpio_get_level((gpio_num_t)pinB_);
    portENTER_CRITICAL_ISR(&mux_);
    const uint8_t prev = prev_;
    count_             = count_ + kQuadTable[(prev << 2) | cur];
    prev_              = cur;
    portEXIT_CRITICAL_ISR(&mux_);
}

int32_t Encoder::takeTransitions() {
    portENTER_CRITICAL(&mux_);
    const int32_t v = count_;
    count_          = 0;
    portEXIT_CRITICAL(&mux_);
    return v;
}
