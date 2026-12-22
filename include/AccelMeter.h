#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "Config.h"
#include "GpsFix.h"

// Settings of the acceleration meter (the screen keeps them in flash).
struct AccelSettings {
        enum Mode : uint8_t { Accel = 0, Brake = 1 };

        uint8_t  mode        = Accel;
        bool     imperial    = false; // speeds in mph (marks, display, braking speed)
        bool     rollout     = false; // one foot rollout (see AccelMeter)
        uint16_t brakeFrom   = 100;   // braking test: the speed to brake from (current units)
        uint16_t customFrom  = 0;     // custom speed range (current units), customTo == 0 - off
        uint16_t customTo    = 0;
        uint16_t customDistM = 0; // custom distance, meters (0 - off)
};

// One measured value: a speed range ("0-100", "100-200") or a distance ("1/4 mi").
struct AccelMark {
        std::string label;
        bool        distance = false;
        uint32_t    timeMs   = 0; // 0 - not reached
        float       trapKmh  = 0; // speed at the end of a distance (the "trap speed")
};

struct AccelResult {
        enum class End : uint8_t { Stopped, Slowed, Timeout, GpsLost, UserEnded };

        uint16_t               number   = 0;
        bool                   brake    = false;
        bool                   imperial = false;
        bool                   rollout  = false;
        End                    end      = End::Stopped;

        std::vector<AccelMark> marks; // acceleration: the speed ranges and distances

        float                  maxKmh       = 0;
        float                  peakG        = 0; // peak acceleration / deceleration (averaged over ~0.5 s)
        float                  distanceM    = 0; // driven distance (from the rollout point)
        uint32_t               durationMs   = 0; // the time to the top speed

        // braking
        float                  fromKmh      = 0; // the speed the braking started from
        uint32_t               brakeMs      = 0; // from that speed to a stop
        float                  brakeM       = 0;
        float                  avgG         = 0;

        // quality of the measurement
        uint8_t                minSats      = 99;
        float                  maxHdop      = 0;
        bool                   interpolated = false; // a missing GPS epoch was bridged
        bool                   lowQuality   = false; // few satellites / high HDOP during the run
        bool                   suspicious   = false; // physically implausible (a GPS glitch)

        // Can be compared with the other runs (best of the session)?
        bool comparable() const { return !suspicious && end != End::GpsLost; }
};

// Acceleration / braking meter on GPS data. Independent of Arduino and of the UI: feed it every GPS epoch.
//
// What makes the result as exact as the GPS allows:
//  * Time is the GPS time of the epochs (not the moment the line was read from the serial port).
//  * Speed is the Doppler speed of the receiver (not the difference of positions), the distance is its integral.
//  * The launch is found by fitting the first samples of the speed with a line and taking its zero: it is not
//    late by up to one epoch (100 ms) as a plain "speed > threshold" would be.
//  * The moments of crossing a speed or a distance are interpolated inside the epoch (speed - linearly,
//    distance - with constant acceleration).
//  * One foot rollout (optional): the timer starts when the car has moved 0.3048 m, like the lights of a drag
//    strip; distances are counted from that point.
//  * A measurement starts only with a good fix (satellites, HDOP) and a car standing still; a missing GPS epoch
//    longer than ACCEL_MAX_GAP_MS ends the run (what was measured is kept, the run is marked), nothing is guessed.
class AccelMeter {
    public:
        enum class State : uint8_t { Idle, WaitGps, WaitStop, Ready, Running, Done, Failed };
        enum class Fail : uint8_t { None, RollingStart, TooShort };

        // Takes effect from the next arm().
        void setSettings(const AccelSettings& s) { settings_ = s; }
        const AccelSettings& settings() const { return settings_; }
        const AccelSettings& runSettings() const { return run_; } // the settings of the run in progress / the last run

        // arm(): wait for the GPS, the standstill and the launch (braking: for the speed to fall through the start
        // speed). disarm(): back to Idle, a run in progress is dropped. endRun(): a run in progress ends now,
        // what was measured is kept.
        void arm();
        void disarm();
        void endRun();

        // Call for every GPS epoch. localMs - millis() at the moment of the call.
        void update(const GpsFix& fix, uint32_t localMs);

        State state() const { return state_; }
        Fail failReason() const { return fail_; }
        bool armed() const { return state_ == State::WaitGps || state_ == State::WaitStop || state_ == State::Ready; }
        bool running() const { return state_ == State::Running; }
        bool brakeMode() const { return run_.mode == AccelSettings::Brake; } // the mode of the run / armed state

        // ---- Live values ----
        bool hasSpeed() const { return haveSample_; }
        float speedKmh() const { return (float)(lastV_ * 3.6); }
        float maxKmh() const { return (float)(vmax_ * 3.6); }
        uint8_t satellites() const { return sats_; }
        float hdop() const { return (float)hdop_; }
        bool gpsGood() const { return gpsGood_; }                      // enough satellites, low HDOP
        uint32_t elapsedMs(uint32_t localMs) const;                    // time since the start (after rollout)
        float distanceM(uint32_t localMs) const;                       // distance since the start (after rollout)
        const std::vector<AccelMark>& marks() const { return marks_; } // of the run in progress / the last run

        // ---- Results ----
        const std::vector<AccelResult>& history() const { return history_; }
        const AccelResult* last() const { return history_.empty() ? nullptr : &history_.back(); }
        bool takeFinished(); // true once after a run has ended with a result
        void clearHistory();

        // The best times of the session (runs of the same kind, units and rollout as the last one).
        struct Best {
                std::string label;
                uint32_t    timeMs;
                float       trapKmh;
                uint16_t    run;
        };
        std::vector<Best> bestOfSession() const;

    private:
        struct Sample {
                int64_t t; // ms
                double  v; // m/s
        };
        struct Threshold {
                double  mps;
                int64_t t = -1; // when the speed was crossed upwards (absolute GPS time), -1 - not yet
        };
        struct Def {
                std::string label;
                bool        distance = false;
                int         from     = -1; // threshold index (-1: from the start of the timer)
                int         to       = -1;
                double      distM    = 0;
                int64_t     tCross   = -1;
                float       trap     = 0;
        };

        // time and speed
        int64_t unwrapTime(const GpsFix& fix);
        void gpsLost();

        // acceleration
        void armedAccel(int64_t t, double v, bool quality, int64_t gap);
        bool tryLaunch(int64_t t);
        void startRun(int64_t t0);
        void runStep(int64_t tc, double vc, bool first);
        void finishRun(AccelResult::End end);
        void buildMarks();
        void refreshMarks();
        void trackWindow(int64_t t, double v, bool brake);

        // braking
        void armedBrake(int64_t t, double v, bool quality, int64_t gap);
        void startBrake(int64_t tc);
        void brakeStep(int64_t tc, double vc);
        void finishBrake(int64_t tStop, double dStop);

        void noteQuality(const GpsFix& fix);
        void resetRun();

        AccelSettings            settings_;
        AccelSettings            run_; // the settings the current / last run uses
        State                    state_     = State::Idle;
        Fail                     fail_      = Fail::None;
        bool                     finished_  = false;

        // the last epoch
        int64_t                  dayOffset_ = 0, lastRaw_ = -1;
        bool                     haveSample_ = false;
        int64_t                  lastT_ = 0, prevT_ = 0;
        uint32_t                 lastLocal_ = 0;
        double                   lastV_ = 0, prevV_ = 0;
        uint8_t                  sats_    = 0;
        double                   hdop_    = 99;
        bool                     gpsGood_ = false;

        // waiting for the launch
        std::vector<Sample>      buf_; // samples since the car was last standing
        int64_t                  stillT_     = 0;
        int64_t                  standSince_ = -1;
        bool                     aboveSeen_  = false; // braking: the start speed was exceeded

        // the run
        std::vector<Threshold>   thr_;
        std::vector<Def>         defs_;
        std::vector<AccelMark>   marks_;
        int64_t                  runStartT_ = 0; // the launch (t0), braking: when the start speed was passed
        int64_t                  tRoll_     = 0; // the start of the timer (after the rollout)
        bool                     rollSet_   = false;
        double                   rollM_     = 0;
        int64_t                  tPrev_     = 0;
        double                   vPrev_ = 0, dPrev_ = 0;
        double                   vmax_ = 0, vmin_ = 0;
        int64_t                  tVmax_     = 0;
        int64_t                  tPrev2_    = 0; // the sample before the previous one (braking)
        double                   vPrev2_    = 0;
        bool                     havePrev2_ = false;
        int64_t                  stopSince_ = -1;
        std::vector<Sample>      win_; // the last ~0.5 s for the peak G
        double                   peakG_        = 0;
        uint8_t                  minSats_      = 99;
        double                   maxHdop_      = 0;
        bool                     interpolated_ = false;
        bool                     glitch_       = false; // the speed jumped between two epochs (more than 8 g)
        double                   brakeFromMps_ = 0;

        std::vector<AccelResult> history_;
        uint16_t                 runCounter_ = 0;
};
