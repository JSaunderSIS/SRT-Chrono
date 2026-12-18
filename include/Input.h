#pragma once
#include "Config.h"

// Debounced button. Events:
//  Pressed     - press (after debounce)
//  ShortPress  - release before the long-press fires
//  LongPress   - hold >= longPressMs (once per press)
class Button {
    public:
        enum class Event : uint8_t {
            None,
            Pressed,    // press (after debounce)
            ShortPress, // release before the long-press fires
            LongPress   // hold >= longPressMs (once per press)
        };

        // longPressMs = 0 - long-press disabled.
        Button(int pin, uint32_t longPressMs = 0, bool activeLow = true);

        void begin();
        Event update(uint32_t now);
        bool isDown() const { return stable_; }

    private:
        static constexpr uint32_t DEBOUNCE_MS = 20;

        int                       pin_;
        uint32_t                  longMs_;
        bool                      activeLow_;
        bool                      raw_       = false;
        bool                      stable_    = false;
        bool                      longFired_ = false;
        uint32_t                  changedAt_ = 0;
        uint32_t                  pressedAt_ = 0;
};

// Quadrature encoder using interrupts (doesn't lose steps while the UI is drawing a frame)
class Encoder {
    public:
        Encoder(int pinA, int pinB);

        void begin();
        // Returns the accumulated state transitions (signed) and resets the counter
        int32_t takeTransitions();

    private:
        static void isr(void* arg);
        void handle();

        int              pinA_;
        int              pinB_;
        volatile uint8_t prev_  = 0;
        volatile int32_t count_ = 0;
        portMUX_TYPE     mux_   = portMUX_INITIALIZER_UNLOCKED;
};
