#include "LapTimer.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr double DEG2RAD = 0.017453292519943295;

} // namespace

// ------------------------------------------------------------------ Setup

void LapTimer::setTrack(const Track* track) {
    stage_        = Stage::None;
    pendingStart_ = false;
    paused_       = false;
    if (track) {
        track_    = *track;
        hasTrack_ = true;
        mode_     = track->hasFinish ? Mode::Sprint : Mode::Circuit;
        // the origin of the local frame is the middle of the start line
        setFrame(0.5 * (track->start[0].lat + track->start[1].lat), 0.5 * (track->start[0].lon + track->start[1].lon));
        gate0a_ = toLocal(track->start[0].lat, track->start[0].lon);
        gate0b_ = toLocal(track->start[1].lat, track->start[1].lon);
        gate1a_ = toLocal(track->finish[0].lat, track->finish[0].lon);
        gate1b_ = toLocal(track->finish[1].lat, track->finish[1].lon);
    } else {
        track_    = Track();
        hasTrack_ = false;
        mode_     = Mode::Free;
        frameSet_ = false; // the origin is the first fix
    }
    reset();
}

void LapTimer::reset() {
    running_      = false;
    lapCounter_   = 0;
    sinceVertexM_ = 0;
    cur_.clear();
    last_.clear();
    best_.clear();
    lastMs_ = bestMs_ = 0;
    bestNo_           = 0;
    laps_.clear();
    dir0_ = dir1_ = 0;
    pendingStart_ = false;
    if (stage_ != Stage::None) { // the made lines keep their direction
        dir0_ = autoSide0_;
        if (mode_ == Mode::Sprint) dir1_ = autoSide1_;
    }
    refIdx_          = 0;
    refSearchGlobal_ = false;
    deltaValid_      = false;
}

void LapTimer::setRef(Ref ref) {
    ref_             = ref;
    refIdx_          = 0;
    refSearchGlobal_ = true; // we may be in the middle of a lap - look for the matching place along the whole trace
    deltaValid_      = false;
}

void LapTimer::setFrame(double lat, double lon) {
    lat0_     = lat;
    lon0_     = lon;
    ky_       = 110540.0;
    kx_       = 111320.0 * std::cos(lat * DEG2RAD);
    frameSet_ = true;
}

LapTimer::Vec LapTimer::toLocal(double lat, double lon) const { return Vec{(lon - lon0_) * kx_, (lat - lat0_) * ky_}; }

int64_t LapTimer::unwrapTime(const GpsFix& f) {
    const int64_t raw = (((int64_t)f.hour * 60 + f.minute) * 60 + f.second) * 1000 + (int64_t)f.centisecond * 10;
    if (lastRaw_ >= 0 && raw + 12 * 3600 * 1000LL < lastRaw_) dayOffset_ += 24 * 3600 * 1000LL; // midnight
    lastRaw_ = raw;
    return raw + dayOffset_;
}

// ------------------------------------------------------------------ Epochs

void LapTimer::update(const GpsFix& fix, uint32_t localMs) {
    if (!fix.valid) return;

    const int64_t t = unwrapTime(fix);
    if (!frameSet_) {
        setFrame(fix.latitude, fix.longitude);
    }
    const Vec p = toLocal(fix.latitude, fix.longitude);

    if (havePrev_) {
        const double mx = p.x - prevPos_.x, my = p.y - prevPos_.y;
        const double ml = std::sqrt(mx * mx + my * my);
        if (ml >= 0.3) { // direction of travel (not while standing: the GPS jitter has no direction)
            stepDir_   = Vec{mx / ml, my / ml};
            haveDir_   = true;
            lastMoveT_ = t;
        }
        // The start line of a press made standing is turned along the way as soon as the car has moved away.
        if (pendingStart_) {
            const double dx = p.x - pendingAt_.x, dy = p.y - pendingAt_.y;
            const double dl = std::sqrt(dx * dx + dy * dy);
            if (dl >= cfg::AUTO_LINE_MIN_MOVE_M) {
                createStartLine(pendingAt_, Vec{dx / dl, dy / dl});
                pendingStart_ = false;
            }
        }
        const int64_t dt = t - prevT_;
        if (dt > 0 && dt <= MAX_GAP_MS) step(prevPos_, p, prevT_, t, 0.5 * (prevSpeed_ + fix.speedKmh));
    }

    haveFix_   = true;
    havePrev_  = true;
    lastT_     = t;
    lastLocal_ = localMs;
    prevT_     = t;
    prevPos_   = p;
    prevSpeed_ = fix.speedKmh;
}

bool LapTimer::crossing(const Vec& a, const Vec& b, const Vec& g0, const Vec& g1, double& tf, Vec& foot, int& side) {
    const double sx = b.x - a.x, sy = b.y - a.y;     // the step
    const double gx = g1.x - g0.x, gy = g1.y - g0.y; // the line
    const double glen = std::sqrt(gx * gx + gy * gy);
    if (glen < 0.5) return false;

    const double denom = sx * gy - sy * gx;    // cross(step, line)
    if (std::fabs(denom) < 1e-9) return false; // parallel (or no movement)

    // a + t * step = g0 + u * line
    const double qx = g0.x - a.x, qy = g0.y - a.y;
    const double t = (qx * gy - qy * gx) / denom; // along the step
    const double u = (qx * sy - qy * sx) / denom; // along the line
    if (t < 0.0 || t >= 1.0) return false;

    const double margin = cfg::GATE_MARGIN_M / glen;
    if (u < -margin || u > 1.0 + margin) return false;

    tf   = t;
    foot = Vec{a.x + sx * t, a.y + sy * t};
    side = denom > 0 ? 1 : -1;
    return true;
}

void LapTimer::step(const Vec& a, const Vec& b, int64_t ta, int64_t tb, double speedKmh) {
    const double dt                           = (double)(tb - ta) / 1000.0;
    // Distance from the speed: less noisy than from positions (and zero when standing).
    const double d                            = speedKmh < 2.0 ? 0.0 : speedKmh / 3.6 * dt;

    // ---- gate crossing ----
    enum class Hit { None, Gate0, Gate1 } hit = Hit::None;
    double tf                                 = 0;
    Vec    foot;
    int    side = 0;
    if (mode_ != Mode::Free && !paused_ && speedKmh >= cfg::GATE_MIN_SPEED_KMH) {
        double f;
        Vec    ft;
        int    sd;
        if (crossing(a, b, gate0a_, gate0b_, f, ft, sd) && (dir0_ == 0 || sd == dir0_)) {
            hit  = Hit::Gate0;
            tf   = f;
            foot = ft;
            side = sd;
        } else if (mode_ == Mode::Sprint && crossing(a, b, gate1a_, gate1b_, f, ft, sd) &&
                   (dir1_ == 0 || sd == dir1_)) {
            hit  = Hit::Gate1;
            tf   = f;
            foot = ft;
            side = sd;
        }
    }

    // ---- the part of the step that belongs to the running lap ----
    if (running_) {
        const double before = (hit == Hit::None) ? d : d * tf;
        sinceVertexM_ += before;
        if (hit == Hit::None && sinceVertexM_ >= cfg::TRACE_SPACING_M && cur_.size() < cfg::TRACE_MAX_POINTS) {
            cur_.push_back(TracePoint{(float)b.x, (float)b.y, (uint32_t)(tb - lapStartT_)});
            sinceVertexM_ = 0;
        }
    }

    if (hit != Hit::None) {
        const int64_t  tc         = ta + (int64_t)std::llround(tf * (double)(tb - ta));
        const double   remain     = d * (1.0 - tf);
        const int64_t  elapsed    = running_ ? tc - lapStartT_ : 0;
        const uint32_t minMs      = mode_ == Mode::Sprint ? cfg::SPRINT_MIN_MS : cfg::LAP_MIN_MS;
        const bool     longEnough = running_ && elapsed >= (int64_t)minMs;

        if (hit == Hit::Gate0) {
            if (mode_ == Mode::Circuit) {
                if (!running_) {
                    if (dir0_ == 0) dir0_ = side;
                    startLap(tc, foot, remain);
                } else if (longEnough) {
                    finishLap(tc, foot);
                    startLap(tc, foot, remain);
                    if (stage_ == Stage::Start)
                        stage_ = Stage::Done; // it was a circuit: the next mark must not make a finish line
                }
            } else { // Sprint: the start point (re)starts a run
                if (!running_ || longEnough) {
                    if (dir0_ == 0) dir0_ = side;
                    startLap(tc, foot, remain);
                }
            }
        } else { // Gate1 - the finish of a run
            if (longEnough) {
                if (dir1_ == 0) dir1_ = side;
                finishLap(tc, foot);
                running_    = false;
                deltaValid_ = false;
            }
        }
    }

    if (running_) updateDelta(b, (uint32_t)(tb - lapStartT_));
}

// ------------------------------------------------------------------ Laps

void LapTimer::startLap(int64_t t, const Vec& at, double remainM) {
    running_   = true;
    lapStartT_ = t;
    ++lapCounter_;
    cur_.clear();
    cur_.push_back(TracePoint{(float)at.x, (float)at.y, 0});
    sinceVertexM_    = remainM;
    refIdx_          = 0;
    refSearchGlobal_ = false;
    deltaValid_      = false;
}

void LapTimer::finishLap(int64_t t, const Vec& at) {
    const uint32_t time = (uint32_t)(t - lapStartT_);
    cur_.push_back(TracePoint{(float)at.x, (float)at.y, time});

    if (laps_.size() >= cfg::LAPS_MAX) laps_.erase(laps_.begin());
    laps_.push_back(LapRecord{lapCounter_, time});

    lastMs_ = time;
    last_   = std::move(cur_);
    cur_.clear();
    if (bestMs_ == 0 || time < bestMs_) {
        bestMs_ = time;
        bestNo_ = lapCounter_;
        best_   = last_;
    }
}

LapTimer::UserAction LapTimer::userPress(uint32_t localMs) {
    if (paused_) {
        resume();
        return UserAction::Resume;
    }
    if (!hasTrack_ && stage_ != Stage::Done) return manualLap(localMs) ? UserAction::Lap : UserAction::None;

    // The lines are complete: USER pauses them. Not in the middle of a lap or a run.
    if (running_) return UserAction::None;
    pause();
    return UserAction::Pause;
}

bool LapTimer::manualLap(uint32_t localMs) {
    if (hasTrack_ || stage_ == Stage::Done || !haveFix_) return false;

    const uint32_t since = std::min<uint32_t>(localMs - lastLocal_, 1500);
    const int64_t  tc    = lastT_ + since;

    // Where the car is right now: the last fix moved on along the direction of travel.
    Vec            pos   = prevPos_;
    if (haveDir_ && prevSpeed_ > 1.0) {
        const double d = prevSpeed_ / 3.6 * (double)since / 1000.0;
        pos            = Vec{prevPos_.x + stepDir_.x * d, prevPos_.y + stepDir_.y * d};
    }

    // Not running: the timer starts (and the first press makes the start line).
    if (!running_) {
        startLap(tc, pos, 0);
        if (stage_ == Stage::None) startLineAt(pos);
        return true;
    }
    if (tc - lapStartT_ < 1000) return false; // a double press is ignored

    // Running, but there is no start line yet (it waits for the direction): just a mark, try again from this place.
    if (stage_ == Stage::None) {
        finishLap(tc, pos);
        startLap(tc, pos, 0);
        startLineAt(pos);
        return true;
    }

    // Running with the start line only: this press decides what the track is.
    if (distanceToStartLine(pos) <= cfg::AUTO_SAME_PLACE_M) { // the same place: laps
        finishLap(tc, pos);
        startLap(tc, pos, 0);
        stage_ = Stage::Done;
        return true;
    }
    if (!directionFresh()) { // the finish line can't be turned: a plain mark, the next press decides
        finishLap(tc, pos);
        startLap(tc, pos, 0);
        return true;
    }
    createFinishLine(pos); // somewhere else: start -> finish
    finishLap(tc, pos);
    running_    = false;
    deltaValid_ = false;
    stage_      = Stage::Done;
    return true;
}

bool LapTimer::directionFresh() const { return haveDir_ && lastT_ - lastMoveT_ <= (int64_t)cfg::AUTO_DIR_FRESH_MS; }

// The start line through the place of the press, across the direction of travel. While standing without a known
// direction it is made later, when the car has moved away.
void LapTimer::startLineAt(const Vec& at) {
    if (directionFresh()) {
        createStartLine(at, stepDir_);
        pendingStart_ = false;
    } else {
        pendingStart_ = true;
        pendingAt_    = at;
    }
}

int LapTimer::sideOf(const Vec& dir, const Vec& a, const Vec& b) {
    // the same convention as crossing(): the sign of cross(step, line)
    const double gx = b.x - a.x, gy = b.y - a.y;
    return (dir.x * gy - dir.y * gx) > 0 ? 1 : -1;
}

void LapTimer::createStartLine(const Vec& at, const Vec& dir) {
    const double w = cfg::AUTO_LINE_HALF_WIDTH_M;
    const Vec    n{-dir.y, dir.x}; // across the direction of travel
    gate0a_    = Vec{at.x + n.x * w, at.y + n.y * w};
    gate0b_    = Vec{at.x - n.x * w, at.y - n.y * w};
    autoSide0_ = sideOf(dir, gate0a_, gate0b_);
    dir0_      = autoSide0_;
    stage_     = Stage::Start;
    mode_      = Mode::Circuit;
}

void LapTimer::createFinishLine(const Vec& at) {
    const double w = cfg::AUTO_LINE_HALF_WIDTH_M;
    const Vec    n{-stepDir_.y, stepDir_.x};
    gate1a_    = Vec{at.x + n.x * w, at.y + n.y * w};
    gate1b_    = Vec{at.x - n.x * w, at.y - n.y * w};
    autoSide1_ = sideOf(stepDir_, gate1a_, gate1b_);
    dir1_      = autoSide1_;
    mode_      = Mode::Sprint;
}

double LapTimer::distanceToStartLine(const Vec& p) const {
    const double gx = gate0b_.x - gate0a_.x, gy = gate0b_.y - gate0a_.y;
    const double gg = gx * gx + gy * gy;
    double       u  = gg > 1e-9 ? ((p.x - gate0a_.x) * gx + (p.y - gate0a_.y) * gy) / gg : 0.0;
    u               = std::min(1.0, std::max(0.0, u));
    const double qx = gate0a_.x + u * gx - p.x, qy = gate0a_.y + u * gy - p.y;
    return std::sqrt(qx * qx + qy * qy);
}

void LapTimer::clearAutoLine() {
    if (stage_ == Stage::None && !pendingStart_) return;
    stage_        = Stage::None;
    pendingStart_ = false;
    paused_       = false;
    mode_         = Mode::Free;
    reset();
}

void LapTimer::pause() {
    if (!hasTrack_ && stage_ == Stage::None) return; // nothing to switch off
    if (running_) { // the lap in progress is dropped: it can't be finished while the lines are off
        running_ = false;
        if (lapCounter_ > 0) --lapCounter_;
        cur_.clear();
        deltaValid_ = false;
    }
    paused_ = true;
}

void LapTimer::resume() { paused_ = false; }

uint32_t LapTimer::currentMs(uint32_t localMs) const {
    if (!running_) return 0;
    const int64_t now =
        lastT_ + (int64_t)(uint32_t)(localMs - lastLocal_); // GPS time of the last epoch + time since it
    return now > lapStartT_ ? (uint32_t)(now - lapStartT_) : 0;
}

// ------------------------------------------------------------------ Delta

const LapTimer::Trace* LapTimer::refTrace() const {
    const Trace& t = (ref_ == Ref::Best) ? best_ : last_;
    return t.size() >= 2 ? &t : nullptr;
}

void LapTimer::updateDelta(const Vec& p, uint32_t elapsedMs) {
    const Trace* ref = refTrace();
    if (!ref) {
        deltaValid_ = false;
        return;
    }
    const Trace& R    = *ref;
    const size_t segs = R.size() - 1;

    size_t       from, to;
    if (refSearchGlobal_) {
        from = 0;
        to   = segs;
    } else {
        constexpr size_t BACK = 3, AHEAD = 60; // the position moves along the reference: search near the last match
        from = refIdx_ > BACK ? refIdx_ - BACK : 0;
        to   = std::min(segs, refIdx_ + AHEAD);
    }

    // Near the start line both the beginning and the end of the reference lap are close to the car (the finish line
    // is the start line). Only places that the reference passed at a similar moment of the lap are candidates:
    // that rules out the far end and keeps the search from sticking to it.
    const double toleranceMs = std::max(10000.0, 0.5 * (double)R.back().t);

    double       bestCost = 1e18, bestDist2 = 0, bestT = 0;
    size_t       bestI = refIdx_;
    for (size_t i = from; i < to && i < segs; ++i) {
        const double ax = R[i].x, ay = R[i].y;
        const double bx = R[i + 1].x, by = R[i + 1].y;
        const double sx = bx - ax, sy = by - ay;
        const double ss = sx * sx + sy * sy;
        double       u  = ss > 1e-9 ? ((p.x - ax) * sx + (p.y - ay) * sy) / ss : 0.0;
        u               = std::min(1.0, std::max(0.0, u));
        const double qx = ax + u * sx, qy = ay + u * sy;
        const double d2   = (p.x - qx) * (p.x - qx) + (p.y - qy) * (p.y - qy);
        const double refT = R[i].t + u * ((double)R[i + 1].t - (double)R[i].t);
        if (std::fabs(refT - (double)elapsedMs) > toleranceMs) continue;

        // On a global search also prefer a place that was passed at a similar moment of the lap.
        double cost = d2;
        if (refSearchGlobal_) {
            const double dtS = (refT - (double)elapsedMs) / 1000.0;
            cost += dtS * dtS * 100.0; // 1 s of mismatch ~ 10 m
        }
        if (cost < bestCost) {
            bestCost  = cost;
            bestDist2 = d2;
            bestT     = refT;
            bestI     = i;
        }
    }

    constexpr double MAX_OFF_M = 60.0; // farther from the reference line - no meaningful comparison
    if (bestCost >= 1e17 || bestDist2 > MAX_OFF_M * MAX_OFF_M) {
        deltaValid_ = false;
        return;
    }

    refIdx_            = bestI;
    refSearchGlobal_   = false;
    deltaMs_           = (int32_t)std::lround((double)elapsedMs - bestT);
    const int64_t pred = (int64_t)R.back().t + deltaMs_;
    predMs_            = pred > 0 ? (uint32_t)pred : 0;
    deltaValid_        = true;
}

bool LapTimer::delta(int32_t& ms) const {
    if (!running_ || !deltaValid_) return false;
    ms = deltaMs_;
    return true;
}

bool LapTimer::predicted(uint32_t& ms) const {
    if (!running_ || !deltaValid_) return false;
    ms = predMs_;
    return true;
}
