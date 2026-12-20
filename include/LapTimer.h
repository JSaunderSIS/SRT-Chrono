#pragma once
#include <vector>
#include "Config.h"
#include "GpsFix.h"
#include "Track.h"

struct LapRecord {
        uint16_t number;
        uint32_t timeMs;
};

// Lap / run timing from GPS epochs. Independent of Arduino and of the UI: feed it every GPS epoch.
//
//  Free      - no track file: laps are marked manually with userPress(). The marks also make the lines:
//              1st press  - starts the timer and makes the START line through this place (across the direction of
//              travel); 2nd press  - near the start line: a lap, the line is the start/finish line (Circuit);
//                           farther away: makes the FINISH line there and stops the timer (Sprint).
//              After that the lines time everything by themselves (the lines are not saved).
//  Circuit   - the track has a start line: every crossing of it ends a lap and starts the next one.
//  Sprint    - the track has start and finish lines: a run starts at the start line and ends at the finish line,
//              then the timer waits for the next start.
//  Pause     - with lines (a track file or made ones) the lines can be switched off, e.g. to drive back to the start of
//              a sprint without triggering it.
//
// A line (gate) is crossed when the segment between two consecutive GPS positions intersects it (the line is
// extended by GATE_MARGIN_M beyond its edges). The crossing moment is interpolated along that segment, so the
// lap time is much more precise than the 10 Hz rate. The direction of the first crossing is remembered:
// crossings in the opposite direction are ignored.
//
// Live delta: every lap is recorded as a polyline (vertex every TRACE_SPACING_M, with time since the lap start).
// The current position is matched to the reference lap (last or best) and the elapsed times are compared.
class LapTimer {
    public:
        enum class Mode : uint8_t { Free, Circuit, Sprint };
        enum class Ref : uint8_t { Last, Best };

        // nullptr - free mode. Resets the session.
        void setTrack(const Track* track);
        const Track* track() const { return hasTrack_ ? &track_ : nullptr; }
        Mode mode() const { return mode_; }

        // Clears laps, bests and traces (the track and the delta reference stay).
        void reset();

        // Call for every GPS epoch. localMs - millis() at the moment of the call.
        void update(const GpsFix& fix, uint32_t localMs);

        // The USER button. Without lines (or while only the start line exists) it is a manual mark that makes the
        // lines, see above. When the lines are complete (a track file / made by the marks): pause / resume. A press
        // can't pause a lap or a run in progress (it would be lost by accident): None.
        enum class UserAction : uint8_t { None, Lap, Pause, Resume };
        UserAction userPress(uint32_t localMs);

        // The manual mark itself (no track file; false when ignored: double press, or the lines are complete).
        bool manualLap(uint32_t localMs);

        // The lines made by the marks. awaitingFinish(): only the start line exists, the next mark decides lap /
        // finish.
        bool autoLine() const { return stage_ != Stage::None; }
        bool awaitingFinish() const { return stage_ == Stage::Start; }
        void clearAutoLine(); // forget the lines (back to manual laps)

        // Pause switches the lines off (a lap or run in progress is dropped). Only with lines.
        bool paused() const { return paused_; }
        void pause();
        void resume();

        void setRef(Ref ref);
        Ref ref() const { return ref_; }

        // ---- State ----
        bool running() const { return running_; }
        bool hasFix() const { return haveFix_; }
        uint16_t lapNumber() const {
            return running_ ? lapCounter_ : lapCounter_ + 1;
        } // lap in progress / the next one
        uint32_t currentMs(uint32_t localMs) const; // time of the lap in progress (0 when waiting)
        bool delta(int32_t& ms) const;              // current time minus the reference time at this position
        bool predicted(uint32_t& ms) const;         // reference lap time + delta
        uint32_t lastMs() const { return lastMs_; } // 0 - none yet
        uint32_t bestMs() const { return bestMs_; }
        uint16_t bestLap() const { return bestNo_; }
        const std::vector<LapRecord>& laps() const { return laps_; }
        uint16_t lapsDone() const { return lapCounter_ - (running_ ? 1 : 0); }

    private:
        struct Vec {
                double x = 0, y = 0;
        };
        struct TracePoint {
                float    x, y;
                uint32_t t; // ms since the lap start
        };
        using Trace                         = std::vector<TracePoint>;

        static constexpr int64_t MAX_GAP_MS = 1500;

        void setFrame(double lat, double lon);
        Vec toLocal(double lat, double lon) const;
        int64_t unwrapTime(const GpsFix& fix);

        void step(const Vec& a, const Vec& b, int64_t ta, int64_t tb, double speedKmh);
        // Intersection of the step a->b with the line g0-g1. tf - position along the step (0..1), foot - the point,
        // side - on which side of the line the step goes (+1/-1: the direction of crossing).
        static bool crossing(const Vec& a, const Vec& b, const Vec& g0, const Vec& g1, double& tf, Vec& foot,
                             int& side);

        enum class Stage : uint8_t { None, Start, Done }; // lines made by the marks: none / start only / complete
        bool directionFresh() const;
        void startLineAt(const Vec& at);
        void createStartLine(const Vec& at, const Vec& dir);
        void createFinishLine(const Vec& at);
        double distanceToStartLine(const Vec& p) const;
        static int sideOf(const Vec& dir, const Vec& a, const Vec& b);
        void startLap(int64_t t, const Vec& at, double remainM);
        void finishLap(int64_t t, const Vec& at);
        void updateDelta(const Vec& p, uint32_t elapsedMs);
        const Trace* refTrace() const;

        // track
        Track    track_;
        bool     hasTrack_ = false;
        Mode     mode_     = Mode::Free;
        Ref      ref_      = Ref::Best;

        // local frame (meters) with the origin at the start point (the first fix in free mode)
        bool     frameSet_ = false;
        double   lat0_ = 0, lon0_ = 0, kx_ = 1, ky_ = 1;
        Vec      gate0a_, gate0b_;     // start line edges
        Vec      gate1a_, gate1b_;     // finish line edges
        int      dir0_ = 0, dir1_ = 0; // direction of the first crossing of each line (+1/-1, 0 - not known yet)

        // time and position of the last epochs
        int64_t  dayOffset_ = 0, lastRaw_ = -1;
        bool     haveFix_ = false, havePrev_ = false;
        int64_t  lastT_ = 0, prevT_ = 0;
        uint32_t lastLocal_ = 0;
        Vec      prevPos_;
        double   prevSpeed_ = 0;
        Vec      stepDir_; // unit vector of the last movement
        bool     haveDir_   = false;
        int64_t  lastMoveT_ = 0; // when the car last moved (GPS time)
        Stage    stage_     = Stage::None;
        int      autoSide0_ = 0, autoSide1_ = 0; // directions of crossing of the made lines
        bool    pendingStart_ = false; // the start line waits for the direction of travel (the press was made standing)
        Vec     pendingAt_;
        bool    paused_                      = false;

        // laps
        bool    running_                     = false;
        int64_t lapStartT_                   = 0;
        uint16_t               lapCounter_   = 0;
        double                 sinceVertexM_ = 0;
        Trace                  cur_, last_, best_;
        uint32_t               lastMs_ = 0, bestMs_ = 0;
        uint16_t               bestNo_ = 0;
        std::vector<LapRecord> laps_;

        // delta
        size_t                 refIdx_          = 0;
        bool                   refSearchGlobal_ = false;
        bool                   deltaValid_      = false;
        int32_t                deltaMs_         = 0;
        uint32_t               predMs_          = 0;
};
