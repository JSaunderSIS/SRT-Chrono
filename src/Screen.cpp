#include "Screen.h"

void ScreenManager::add(ScreenPtr screen) {
    if (screen) screens_.push_back(std::move(screen));
}

void ScreenManager::start(uint32_t now) {
    if (screens_.empty()) return;
    current_ = 0;
    acc_     = 0;
    dirty_   = true;
    screens_[current_]->onEnter(now);
}

void ScreenManager::switchTo(size_t index, uint32_t now) {
    if (index == current_ || index >= screens_.size()) return;

    // Keep ownership during the calls - a handler must not pull the screen out from under itself
    ScreenPtr leaving = screens_[current_];
    leaving->onLeave(now);

    current_ = index;
    screens_[current_]->onEnter(now);
    dirty_ = true;
}

void ScreenManager::rotate(int32_t transitions, uint32_t now) {
    if (screens_.size() < 2) {
        acc_ = 0;
        return;
    }
    if (transitions == 0) return;

    acc_ += transitions;

    constexpr int32_t N     = cfg::ENCODER_TRANSITIONS_PER_MOVE;
    int32_t           steps = 0;
    while (acc_ >= N) {
        acc_ -= N;
        ++steps;
    }
    while (acc_ <= -N) {
        acc_ += N;
        --steps;
    }
    if (steps == 0) return;

    const int32_t n    = (int32_t)screens_.size();
    int32_t       next = ((int32_t)current_ + steps) % n;
    if (next < 0) next += n;
    switchTo((size_t)next, now);
}

void ScreenManager::userShort(uint32_t now) {
    if (screens_.empty()) return;
    ScreenPtr s = screens_[current_];
    s->onUserShort(now);
    dirty_ = true; // a press usually changes the picture - don't wait for the redraw period
}

void ScreenManager::encoderPress(uint32_t now) {
    if (screens_.empty()) return;
    ScreenPtr s = screens_[current_];
    s->onEncoderPress(now);
    dirty_ = true;
}

bool ScreenManager::takeRedraw() {
    const bool d = dirty_;
    dirty_       = false;
    return d;
}

void ScreenManager::draw(Ui& ui, const ScreenContext& ctx) {
    if (screens_.empty()) return;
    Screen&     s = *screens_[current_];

    FrameHeader header;
    header.title     = s.title();
    header.gpsValid  = ctx.fix.valid;
    header.status    = &ctx.status;
    header.page      = current_;
    header.pageCount = screens_.size();

    ui.beginFrame(header);
    s.draw(ui, ctx);
    ui.endFrame();
}
