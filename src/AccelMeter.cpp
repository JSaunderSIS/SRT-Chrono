#include "AccelMeter.h"
#include <stdio.h>
#include <algorithm>
#include <cmath>

namespace {

constexpr double G0            = 9.80665;
constexpr double MILE_M        = 1609.344;
constexpr double KMH_PER_MPH   = 1.609344;
constexpr double SPEED_MARKS[] = {30, 60, 100, 130, 160, 200, 250, 300}; // "0-N", in the current units

struct DistanceMark {
        const char* label;
        double      meters;
};
constexpr DistanceMark DISTANCES[] = {
    {"60 ft", 60 * 0.3048}, {"100 m", 100.0}, {"1/8 mi", MILE_M / 8}, {"1/4 mi", MILE_M / 4},
    {"1/2 mi", MILE_M / 2}, {"1 km", 1000.0}, {"1 mi", MILE_M},
};

// Time (s) at which a body with the speed v0 and the acceleration a has covered dist meters.
double solveTau(double v0, double a, double dist) {
    if (dist <= 0) return 0;
    if (std::fabs(a) < 1e-6) return v0 > 1e-6 ? dist / v0 : 0;
    double disc = v0 * v0 + 2.0 * a * dist;
    if (disc < 0) disc = 0;
    return (-v0 + std::sqrt(disc)) / a;
}

} // namespace

// ------------------------------------------------------------------ Control

void AccelMeter::arm() {
    if (state_ == State::Running) return;

    run_ = settings_;
    resetRun();
    state_        = State::WaitGps;
    fail_         = Fail::None;
    brakeFromMps_ = run_.brakeFrom * (run_.imperial ? KMH_PER_MPH : 1.0) / 3.6;
    if (run_.mode == AccelSettings::Accel) buildMarks();
    refreshMarks();
}

void AccelMeter::disarm() {
    if (state_ == State::Idle) return;
    state_ = State::Idle; // also forgets a finished run on the screen (its result stays in the history)
    fail_  = Fail::None;
    resetRun();
    marks_.clear();
    defs_.clear();
}

void AccelMeter::endRun() {
    if (state_ != State::Running) return;
    if (run_.mode == AccelSettings::Accel)
        finishRun(AccelResult::End::UserEnded);
    else
        disarm(); // a braking test that is not finished has no result
}

bool AccelMeter::takeFinished() {
    const bool f = finished_;
    finished_    = false;
    return f;
}

void AccelMeter::clearHistory() {
    history_.clear();
    runCounter_ = 0;
    finished_   = false;
}

void AccelMeter::resetRun() {
    buf_.clear();
    win_.clear();
    thr_.clear();
    standSince_   = -1;
    stopSince_    = -1;
    aboveSeen_    = false;
    rollSet_      = false;
    rollM_        = 0;
    vPrev_        = 0;
    dPrev_        = 0;
    vmax_         = 0;
    vmin_         = 0;
    tVmax_        = 0;
    peakG_        = 0;
    minSats_      = 99;
    maxHdop_      = 0;
    interpolated_ = false;
    glitch_       = false;
}

// ------------------------------------------------------------------ Epochs

int64_t AccelMeter::unwrapTime(const GpsFix& f) {
    const int64_t raw = (((int64_t)f.hour * 60 + f.minute) * 60 + f.second) * 1000 + (int64_t)f.centisecond * 10;
    if (lastRaw_ >= 0 && raw + 12 * 3600 * 1000LL < lastRaw_) dayOffset_ += 24 * 3600 * 1000LL; // midnight
    lastRaw_ = raw;
    return raw + dayOffset_;
}

void AccelMeter::update(const GpsFix& fix, uint32_t localMs) {
    if (!fix.valid) {
        gpsGood_ = false;
        gpsLost();
        return;
    }

    const int64_t t = unwrapTime(fix);
    if (haveSample_ && t <= lastT_) return; // the same epoch twice

    const double  v       = std::max(0.0, fix.speedKmh) / 3.6;
    const bool    quality = fix.satellites >= cfg::ACCEL_MIN_SATS && fix.hdopValid && fix.hdop <= cfg::ACCEL_MAX_HDOP;
    const int64_t gap     = haveSample_ ? t - lastT_ : 0;

    prevT_                = lastT_;
    prevV_                = lastV_;
    lastT_                = t;
    lastV_                = v;
    lastLocal_            = localMs;
    haveSample_           = true;
    sats_                 = fix.satellites;
    hdop_                 = fix.hdopValid ? fix.hdop : 99;
    gpsGood_              = quality;

    switch (state_) {
        case State::WaitGps:
        case State::WaitStop:
        case State::Ready:
            if (run_.mode == AccelSettings::Brake)
                armedBrake(t, v, quality, gap);
            else
                armedAccel(t, v, quality, gap);
            break;
        case State::Running:
            minSats_ = std::min<uint8_t>(minSats_, fix.satellites);
            maxHdop_ = std::max(maxHdop_, hdop_);
            if (run_.mode == AccelSettings::Brake)
                brakeStep(t, v);
            else
                runStep(t, v, false);
            break;
        default:
            break;
    }
}

void AccelMeter::gpsLost() {
    if (state_ == State::Running) {
        if (run_.mode == AccelSettings::Accel)
            finishRun(AccelResult::End::GpsLost);
        else { // a braking test can't be finished without the GPS: wait for it again
            state_ = State::WaitGps;
            resetRun();
        }
    } else if (armed()) {
        state_ = State::WaitGps;
        buf_.clear();
        standSince_ = -1;
        aboveSeen_  = false;
    }
}

// ------------------------------------------------------------------ Acceleration: waiting for the launch

void AccelMeter::armedAccel(int64_t t, double v, bool quality, int64_t gap) {
    if (!quality || gap > (int64_t)cfg::ACCEL_MAX_GAP_MS) {
        state_ = State::WaitGps;
        buf_.clear();
        standSince_ = -1;
        return;
    }
    if (state_ == State::WaitGps) state_ = State::WaitStop;

    const double kmh = v * 3.6;

    // 1. the car must stand still for a while
    if (state_ == State::WaitStop) {
        if (kmh < cfg::ACCEL_STAND_KMH) {
            if (standSince_ < 0) standSince_ = t;
            if (t - standSince_ >= (int64_t)cfg::ACCEL_STAND_HOLD_MS) {
                state_ = State::Ready;
                buf_.clear();
                stillT_ = t;
            }
        } else {
            standSince_ = -1;
        }
        return;
    }

    // 2. Ready: the samples since the car was last standing are the launch
    if (kmh < cfg::ACCEL_FIT_MIN_KMH) {
        buf_.clear();
        stillT_ = t;
        return;
    }
    buf_.push_back({t, v});
    if (buf_.size() > 40) buf_.erase(buf_.begin()); // creeping for a long time: not a launch

    if (kmh >= cfg::ACCEL_LAUNCH_KMH && tryLaunch(t)) return;

    if (kmh >= cfg::ACCEL_ROLLING_KMH) { // moving fast, but not launched: the start must be made from a standstill
        state_ = State::Failed;
        fail_  = Fail::RollingStart;
        buf_.clear();
    }
}

// The launch: a straight line through the first samples of the speed. Its zero is the moment the car started.
bool AccelMeter::tryLaunch(int64_t) {
    if (buf_.size() < 4) return false;

    const size_t n  = std::min<size_t>(buf_.size(), 8);
    double       st = 0, sv = 0, stt = 0, stv = 0;
    for (size_t i = 0; i < n; ++i) {
        const double x = (double)(buf_[i].t - buf_[0].t) / 1000.0;
        const double y = buf_[i].v;
        st += x;
        sv += y;
        stt += x * x;
        stv += x * y;
    }
    const double den = n * stt - st * st;
    if (den < 1e-9) return false;

    const double a = (n * stv - st * sv) / den; // m/s^2
    if (a < cfg::ACCEL_MIN_LAUNCH_MPS2) return false;

    const double b  = (sv - a * st) / n; // speed at the first sample's time minus its own offset
    int64_t      t0 = buf_[0].t + (int64_t)std::llround(-b / a * 1000.0);
    // Sanity limits only: the car may already have been creeping (below the speed threshold) at the last "still"
    // sample, so that sample is not a hard lower bound; and it certainly moved by the first sample above the threshold.
    t0              = std::max(t0, stillT_ - 300);
    t0              = std::min(t0, buf_.front().t);
    startRun(t0);
    return true;
}

// ------------------------------------------------------------------ Acceleration: the run

void AccelMeter::startRun(int64_t t0) {
    state_ = State::Running;

    for (auto& th : thr_) th.t = -1;
    for (auto& d : defs_) {
        d.tCross = -1;
        d.trap   = 0;
    }

    runStartT_ = t0;
    tPrev_     = t0;
    vPrev_     = 0;
    dPrev_     = 0;
    vmax_      = 0;
    tVmax_     = t0;
    peakG_     = 0;
    win_.clear(); // the peak G is taken from the measured samples only (t0 is an estimate)
    stopSince_                        = -1;
    minSats_                          = sats_;
    maxHdop_                          = hdop_;
    interpolated_                     = false;
    glitch_                           = false;

    rollM_                            = run_.rollout ? cfg::ROLLOUT_M : 0.0;
    rollSet_                          = rollM_ <= 0;
    tRoll_                            = t0;

    // replay the samples that were collected while the launch was being recognized
    const std::vector<Sample> samples = buf_;
    buf_.clear();
    for (size_t i = 0; i < samples.size() && state_ == State::Running; ++i) runStep(samples[i].t, samples[i].v, i == 0);
}

void AccelMeter::runStep(int64_t tc, double vc, bool first) {
    const int64_t dtMs = tc - tPrev_;
    if (dtMs <= 0) return;
    if (!first && dtMs > (int64_t)cfg::ACCEL_MAX_GAP_MS) { // no guessing across a GPS gap
        finishRun(AccelResult::End::GpsLost);
        return;
    }
    if (!first && dtMs > 150) interpolated_ = true; // one epoch was missing and has been bridged

    const double dt   = (double)dtMs / 1000.0;
    const double a    = (vc - vPrev_) / dt;
    const double dNew = dPrev_ + 0.5 * (vPrev_ + vc) * dt;
    if (!first && std::fabs(a) > 8.0 * G0) glitch_ = true; // an impossible jump of the speed: a GPS glitch

    // the rollout point: the timer starts here
    if (!rollSet_ && dNew >= rollM_) {
        tRoll_   = tPrev_ + (int64_t)std::llround(solveTau(vPrev_, a, rollM_ - dPrev_) * 1000.0);
        rollSet_ = true;
    }

    // speeds crossed upwards in this step
    for (auto& th : thr_) {
        if (th.t < 0 && vPrev_ < th.mps && vc >= th.mps) {
            th.t = tPrev_ + (int64_t)std::llround((th.mps - vPrev_) / (vc - vPrev_) * (double)dtMs);
        }
    }
    // distances passed in this step
    for (auto& d : defs_) {
        if (!d.distance || d.tCross >= 0) continue;
        const double target = d.distM + rollM_;
        if (dPrev_ < target && dNew >= target) {
            const double tau = std::min(dt, solveTau(vPrev_, a, target - dPrev_));
            d.tCross         = tPrev_ + (int64_t)std::llround(tau * 1000.0);
            d.trap           = (float)((vPrev_ + a * tau) * 3.6);
        }
    }

    if (vc > vmax_) {
        vmax_  = vc;
        tVmax_ = tc;
    }
    trackWindow(tc, vc, false);

    vPrev_ = vc;
    tPrev_ = tc;
    dPrev_ = dNew;
    refreshMarks();

    // the end of the run
    const double kmh = vc * 3.6;
    if (vmax_ * 3.6 > 20.0 && kmh < vmax_ * 3.6 - cfg::ACCEL_END_DROP_KMH) {
        finishRun(AccelResult::End::Slowed);
    } else if (kmh < cfg::ACCEL_STAND_KMH && dPrev_ > 5.0) {
        if (stopSince_ < 0) stopSince_ = tc;
        if (tc - stopSince_ >= 1500) finishRun(AccelResult::End::Stopped);
    } else {
        stopSince_ = -1;
    }
    if (state_ == State::Running && tc - runStartT_ > (int64_t)cfg::ACCEL_RUN_TIMEOUT_MS) {
        finishRun(AccelResult::End::Timeout);
    }
}

// Acceleration (or deceleration) averaged over the last ~0.5 s: the peak G, as the instruments show it.
void AccelMeter::trackWindow(int64_t t, double v, bool brake) {
    win_.push_back({t, v});
    while (win_.size() > 1 && t - win_.front().t > 600) win_.erase(win_.begin());

    const int64_t span = t - win_.front().t;
    if (span >= 400) {
        double g = brake ? win_.front().v - v : v - win_.front().v;
        g        = g / ((double)span / 1000.0) / G0;
        peakG_   = std::max(peakG_, g);
    }
}

void AccelMeter::finishRun(AccelResult::End end) {
    if (!rollSet_) { // not even the rollout was driven
        state_ = State::Failed;
        fail_  = Fail::TooShort;
        return;
    }
    refreshMarks();

    AccelResult r;
    r.number       = ++runCounter_;
    r.imperial     = run_.imperial;
    r.rollout      = run_.rollout;
    r.end          = end;
    r.marks        = marks_;
    r.maxKmh       = (float)(vmax_ * 3.6);
    r.peakG        = (float)peakG_;
    r.distanceM    = (float)std::max(0.0, dPrev_ - rollM_);
    r.durationMs   = (uint32_t)std::max<int64_t>(0, tVmax_ - tRoll_); // the time to the top speed
    r.minSats      = minSats_;
    r.maxHdop      = (float)maxHdop_;
    r.interpolated = interpolated_;
    r.lowQuality   = minSats_ < 5 || maxHdop_ > 3.5;
    r.suspicious   = peakG_ > 4.5 || glitch_;

    history_.push_back(r);
    if (history_.size() > cfg::ACCEL_HISTORY_MAX) history_.erase(history_.begin());
    state_    = State::Done;
    finished_ = true;
}

// ------------------------------------------------------------------ Marks

void AccelMeter::buildMarks() {
    thr_.clear();
    defs_.clear();
    marks_.clear();

    const double unit           = run_.imperial ? KMH_PER_MPH : 1.0; // current units -> km/h

    auto         thresholdIndex = [this](double kmh) {
        const double mps = kmh / 3.6;
        for (size_t i = 0; i < thr_.size(); ++i) {
            if (std::fabs(thr_[i].mps - mps) < 1e-9) return (int)i;
        }
        thr_.push_back({mps, -1});
        return (int)thr_.size() - 1;
    };
    auto addSpeed = [&](unsigned from, unsigned to) {
        char label[16];
        snprintf(label, sizeof(label), "%u-%u", from, to);
        for (const auto& d : defs_) {
            if (d.label == label) return;
        }
        Def d;
        d.label = label;
        d.from  = from > 0 ? thresholdIndex(from * unit) : -1;
        d.to    = thresholdIndex(to * unit);
        defs_.push_back(d);
    };

    for (double s : SPEED_MARKS) addSpeed(0, (unsigned)s);
    if (run_.imperial)
        addSpeed(60, 130);
    else
        addSpeed(100, 200);
    if (run_.customTo > run_.customFrom) addSpeed(run_.customFrom, run_.customTo);

    for (const auto& dm : DISTANCES) {
        Def d;
        d.label    = dm.label;
        d.distance = true;
        d.distM    = dm.meters;
        defs_.push_back(d);
    }
    if (run_.customDistM > 0) {
        bool same = false;
        for (const auto& d : defs_) same = same || (d.distance && std::fabs(d.distM - run_.customDistM) < 0.5);
        if (!same) {
            char label[16];
            snprintf(label, sizeof(label), "%u m", (unsigned)run_.customDistM);
            Def d;
            d.label    = label;
            d.distance = true;
            d.distM    = run_.customDistM;
            defs_.push_back(d);
        }
    }

    for (const auto& d : defs_) {
        AccelMark m;
        m.label    = d.label;
        m.distance = d.distance;
        marks_.push_back(m);
    }
}

// The times of the marks from the crossing moments found so far.
void AccelMeter::refreshMarks() {
    if (marks_.size() != defs_.size()) {
        marks_.clear();
        for (const auto& d : defs_) {
            AccelMark m;
            m.label    = d.label;
            m.distance = d.distance;
            marks_.push_back(m);
        }
    }
    for (size_t i = 0; i < defs_.size(); ++i) {
        const Def& d = defs_[i];
        AccelMark& m = marks_[i];
        m.timeMs     = 0;
        m.trapKmh    = 0;
        if (d.distance) {
            if (d.tCross >= 0 && rollSet_) {
                m.timeMs  = (uint32_t)std::max<int64_t>(1, d.tCross - tRoll_);
                m.trapKmh = d.trap;
            }
        } else {
            const int64_t tTo   = thr_[d.to].t;
            const int64_t tFrom = d.from < 0 ? (rollSet_ ? tRoll_ : -1) : thr_[d.from].t;
            if (tTo >= 0 && tFrom >= 0 && tTo > tFrom) m.timeMs = (uint32_t)std::max<int64_t>(1, tTo - tFrom);
        }
    }
}

// ------------------------------------------------------------------ Braking

void AccelMeter::armedBrake(int64_t t, double v, bool quality, int64_t gap) {
    if (!quality || gap > (int64_t)cfg::ACCEL_MAX_GAP_MS) {
        state_     = State::WaitGps;
        aboveSeen_ = false;
        return;
    }
    if (state_ == State::WaitGps) state_ = State::Ready; // no standstill needed: the car has to be fast

    if (v * 3.6 >= brakeFromMps_ * 3.6 + 5.0) aboveSeen_ = true;

    // the start speed is passed downwards: the braking test starts at that moment
    if (aboveSeen_ && prevV_ >= brakeFromMps_ && v < brakeFromMps_) {
        const double f = (prevV_ - brakeFromMps_) / (prevV_ - v);
        startBrake(prevT_ + (int64_t)std::llround(f * (double)(t - prevT_)));
        brakeStep(t, v);
    }
}

void AccelMeter::startBrake(int64_t tc) {
    resetRun();
    state_     = State::Running;
    runStartT_ = tc;
    tPrev_     = tc;
    vPrev_     = brakeFromMps_;
    dPrev_     = 0;
    vmax_      = brakeFromMps_;
    vmin_      = brakeFromMps_;
    havePrev2_ = false;
    win_.push_back({tc, brakeFromMps_});
    minSats_ = sats_;
    maxHdop_ = hdop_;
}

void AccelMeter::brakeStep(int64_t tc, double vc) {
    const int64_t dtMs = tc - tPrev_;
    if (dtMs <= 0) return;
    if (dtMs > (int64_t)cfg::ACCEL_MAX_GAP_MS) { // no guessing across a GPS gap
        state_ = State::WaitGps;
        resetRun();
        return;
    }
    if (dtMs > 150) interpolated_ = true;

    const double dt   = (double)dtMs / 1000.0;
    const double dNew = dPrev_ + 0.5 * (vPrev_ + vc) * dt;
    if (std::fabs(vc - vPrev_) / dt > 8.0 * G0) glitch_ = true;
    trackWindow(tc, vc, true);
    vmin_ = std::min(vmin_, vc);

    // accelerating again, or braking for too long: this was not a braking test, look for the next one
    if (vc > vmin_ + 8.0 / 3.6 || tc - runStartT_ > 60000) {
        state_          = State::Ready;
        const bool fast = vc * 3.6 >= brakeFromMps_ * 3.6 + 5.0;
        resetRun();
        aboveSeen_ = fast;
        return;
    }

    if (vc * 3.6 < cfg::ACCEL_STAND_KMH) {
        // Stopped. The moment the speed reached zero is found from the deceleration measured while the car was still
        // clearly moving (the last two moving samples), not from this sample: the car may have stopped up to one
        // epoch ago, and a speed that is clamped at zero says nothing about how fast it was braking.
        int64_t      tStop;
        double       dStop;
        const double decelBefore = havePrev2_ ? (vPrev2_ - vPrev_) / ((double)(tPrev_ - tPrev2_) / 1000.0) : 0.0;
        if (decelBefore > 0.5 && tPrev_ + (int64_t)std::llround(vPrev_ / decelBefore * 1000.0) <= tc) {
            tStop = tPrev_ + (int64_t)std::llround(vPrev_ / decelBefore * 1000.0);
            dStop = dPrev_ + vPrev_ * vPrev_ / (2.0 * decelBefore);
        } else { // it is still moving a little: finish from the current deceleration
            const double decel = (vPrev_ - vc) / dt;
            const double tail  = decel > 0.1 ? vc / decel : 0.0;
            tStop              = tc + (int64_t)std::llround(tail * 1000.0);
            dStop              = dNew + 0.5 * vc * tail;
        }
        finishBrake(tStop, dStop);
        return;
    }

    tPrev2_    = tPrev_;
    vPrev2_    = vPrev_;
    havePrev2_ = true;
    vPrev_     = vc;
    tPrev_     = tc;
    dPrev_     = dNew;
}

void AccelMeter::finishBrake(int64_t tStop, double dStop) {
    AccelResult r;
    r.number       = ++runCounter_;
    r.brake        = true;
    r.imperial     = run_.imperial;
    r.rollout      = false;
    r.end          = AccelResult::End::Stopped;
    r.fromKmh      = (float)(brakeFromMps_ * 3.6);
    r.maxKmh       = r.fromKmh;
    r.brakeMs      = (uint32_t)std::max<int64_t>(1, tStop - runStartT_);
    r.brakeM       = (float)dStop;
    r.distanceM    = r.brakeM;
    r.avgG         = (float)(brakeFromMps_ / ((double)r.brakeMs / 1000.0) / G0);
    r.peakG        = (float)peakG_;
    r.minSats      = minSats_;
    r.maxHdop      = (float)maxHdop_;
    r.interpolated = interpolated_;
    r.lowQuality   = minSats_ < 5 || maxHdop_ > 3.5;
    r.suspicious   = glitch_ || peakG_ > 3.0 || r.avgG > 2.0; // road tyres don't stop a car harder than that

    history_.push_back(r);
    if (history_.size() > cfg::ACCEL_HISTORY_MAX) history_.erase(history_.begin());
    state_    = State::Done;
    finished_ = true;
}

// ------------------------------------------------------------------ Live values and statistics

uint32_t AccelMeter::elapsedMs(uint32_t localMs) const {
    if (state_ == State::Running) {
        const int64_t now  = lastT_ + (int64_t)(uint32_t)(localMs - lastLocal_);
        const int64_t base = run_.mode == AccelSettings::Brake ? runStartT_ : (rollSet_ ? tRoll_ : now);
        return (uint32_t)std::max<int64_t>(0, now - base);
    }
    if (state_ == State::Done && !history_.empty()) {
        const AccelResult& r = history_.back();
        return r.brake ? r.brakeMs : r.durationMs;
    }
    return 0;
}

float AccelMeter::distanceM(uint32_t localMs) const {
    if (state_ == State::Running) {
        const double extra =
            std::min(0.5, (double)(lastT_ + (int64_t)(uint32_t)(localMs - lastLocal_) - tPrev_) / 1000.0);
        const double d = dPrev_ + vPrev_ * std::max(0.0, extra);
        return (float)std::max(0.0, d - rollM_);
    }
    if (state_ == State::Done && !history_.empty()) return history_.back().distanceM;
    return 0;
}

std::vector<AccelMeter::Best> AccelMeter::bestOfSession() const {
    std::vector<Best> out;
    if (history_.empty() || history_.back().brake) return out;

    const AccelResult& ref = history_.back();
    for (const auto& r : history_) {
        if (r.brake || r.imperial != ref.imperial || r.rollout != ref.rollout || !r.comparable()) continue;
        for (const auto& m : r.marks) {
            if (m.timeMs == 0) continue;
            auto it = std::find_if(out.begin(), out.end(), [&m](const Best& b) { return b.label == m.label; });
            if (it == out.end())
                out.push_back({m.label, m.timeMs, m.trapKmh, r.number});
            else if (m.timeMs < it->timeMs)
                *it = Best{m.label, m.timeMs, m.trapKmh, r.number};
        }
    }
    return out;
}
