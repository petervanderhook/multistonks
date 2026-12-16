#pragma once
#include <cstdint>

namespace stonks {
// Wall time only. The host clock and daily settlement never consult this timer.
class BarVisit {
    using Time = std::uint64_t;
    Time askAt = 0;
    Time lastStep = 0;
    Time nextSceneStep = 0;
    bool waiting = false;
    bool leaving = false;
    bool extended = false;
public:
    enum class Phase { Playing, Offer, Bartender, Leaving };
    void Start(Time now) {
        *this = {};
        lastStep = now;
        askAt = now + 10'000;
    }
    bool HoldAlarm(Time now, bool pending) const {
        return leaving || pending || waiting || now >= askAt;
    }
    Phase Step(Time now, int command, bool pending) {
        if (command == 2) leaving = true;
        if (leaving) return Phase::Leaving;
        // Returning to the same bar from the native bartender menu counts
        // as staying, even when she asked before the fallback prompt.
        if ((waiting && command == 1) || command == 3) {
            lastStep = now;
            askAt = now + 15'000;
            extended = command == 1;
            nextSceneStep = now;
            waiting = false;
        }
        if (pending) {
            // Finish the current queue before asking about an extension.
            askAt += now - lastStep;
            lastStep = now;
            return Phase::Offer;
        }
        lastStep = now;
        if (now >= askAt) waiting = true;
        return waiting ? Phase::Bartender : Phase::Playing;
    }
    Time Seconds(Time now) const {
        return now < askAt ? (askAt - now + 999) / 1000 : 0;
    }
    // The game's frame counter drives encounters, then forces a checkout.
    // Pace the remaining encounters over the round without skipping frames.
    // Only a new round may rewind the counter, past the arrival dialogue.
    bool SceneStep(Time now, int& frame) {
        constexpr int lastFrame = 540;
        if (extended) {
            extended = false;
            if (frame > 90) frame = 90;
        }
        if (now < nextSceneStep || now >= askAt || frame >= lastFrame) return false;
        nextSceneStep = now + (askAt - now) / (lastFrame - frame);
        return true;
    }
};
}
