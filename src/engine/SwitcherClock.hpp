// Which input a switcher shows, which comes next, when it moves on, and which one a click holds.
// The one place that decides it: the engine steps it, and the node on the canvas (and the web
// player) shows its SwitcherState.
#pragma once

#include "engine/BeatGrid.hpp"
#include "engine/EngineClock.hpp"
#include "model/Graph.hpp"

#include <random>
#include <vector>

namespace gv::engine {

/// A switcher of the live scene, as it's running: all that anything showing it needs.
struct SwitcherState
{
    int passing{-1};             //!< The input showing now.
    int next{-1};                //!< The input coming next, or -1.
    double secondsToNext{-1.0};  //!< Counting seconds: time until it moves on.
    double beatsToNext{-1.0};    //!< Counting beats/bars: beats until it moves on.
    bool waitingForClock{false}; //!< Counting beats/bars, but the MIDI clock isn't running.
    int held{-1}; //!< The input a click holds, or -1. Not `passing` yet while it's on its way.

    int fadingOut{-1}; //!< During a fade: the input it fades from, mixed with `passing`. Else -1.
    double mix{1.0};   //!< How much of the picture is `passing`; the rest is `fadingOut`.

    /// How much of the picture is input `input`: 0 to 1.
    auto ShareOf(int input) const -> double
    {
        if (input == passing)
            return mix;

        return input == fadingOut ? 1.0 - mix : 0.0;
    }
};

/// The longest fade that fits `params`' interval, in seconds, or in beats when it counts beats or bars.
auto LongestFade(const model::SwitcherParams& params) -> double;

/// Times one switcher: the input passing now, the one coming next, and when it moves on.
///
/// Inputs are the switcher's input numbers, which never change when other inputs are wired or unwired.
/// - Order: the next wired input after the current one, around; shuffled, any other one, never the same
///   twice in a row.
/// - Seconds count from the last change, so an edited interval applies straight away. Times are engine clock
///   seconds (EngineClock::Seconds), so a stepped clock changes on exactly the same frames every time.
/// - Beats and bars follow the MIDI clock: they anchor to its bar lines when it starts or jumps (Start, a
///   new song position), hold while it's stopped, and change only on bar lines.
/// - A change waits for the next input to be ready (a preset still preparing). On the beat grid, one that
///   misses its bar line waits for the next bar line rather than changing mid-bar.
/// - Held (a click on an input): it goes to that input as soon as it's ready, on the beat or not, and
///   stays there until it's resumed or the input is unwired. It then counts a whole interval.
/// Pure: no GL, no threads. The engine runs one per switcher of the live scene.
class SwitcherClock
{
public:
    enum class Step
    {
        Stay,   //!< Nothing to do.
        Switch, //!< Moved on: Current() is the new input.
        MissedBarLine, //!< Due, but the next input wasn't ready in time: now waiting for the next bar line.
    };

    /// Starts over on `input`: the scene was entered, or its input was unwired.
    void Start(int input, double now);

    /// Starts over on `input`, still holding the input it held: the picture on screen was replaced.
    void Restart(int input, double now);

    /// A click on `input`: holds it, or resumes if it's the one already held.
    void ToggleHold(int input);

    /// Carries on from the input showing now, with a whole interval. Nothing changes unless held.
    void Resume();

    /// The input passing now (-1 before Start).
    auto Current() const -> int
    {
        return m_current;
    }

    /// The input planned to come next, or -1.
    auto Next() const -> int
    {
        return m_next;
    }

    /// The input a click holds, or -1.
    auto Held() const -> int
    {
        return m_held;
    }

    /// Plans the next input among `inputs` (the ones it may switch to, ascending), keeping the one already
    /// planned while it's still among them: the held one while it isn't showing. Returns it, or -1 if there's
    /// none. A held input that's no longer among them is let go.
    auto PlanNext(const model::SwitcherParams& params, const std::vector<int>& inputs, std::mt19937& random) -> int;

    /// Once per frame, after PlanNext. `nextReady`: the planned input can be shown now.
    auto Tick(const model::SwitcherParams& params, bool nextReady, double now, const ClockInput& clock) -> Step;

    /// Between two inputs: both are in the picture.
    auto IsFading() const -> bool
    {
        return m_fadingOut >= 0;
    }

    /// During a fade: the input it fades from. Else -1.
    auto FadingOut() const -> int
    {
        return m_fadingOut;
    }

    /// Moves a fade on to `now`. Tick does it too; again at the same time changes nothing.
    void AdvanceFade(const model::SwitcherParams& params, double now, const ClockInput& clock);

    /// How much of the picture the input it's fading to is, eased; 1 when it isn't fading.
    auto FadeMix() const -> double;

    /// What it's doing at `now`, for whoever shows it.
    auto StateAt(double now, const model::SwitcherParams& params, const ClockInput& clock) const
        -> SwitcherState;

    /// Counting seconds: the time left until the next change (0 when due).
    auto SecondsToNext(const model::SwitcherParams& params, double now) const -> double;

    /// Counting beats or bars: the beats left until the next change, or -1 until the clock has run.
    auto BeatsToNext() const -> double;

private:
    /// Another of `inputs` than the one showing: at random, or the next one up, around. -1: none.
    auto PickNext(bool shuffle, const std::vector<int>& inputs, std::mt19937& random) const -> int;
    auto TickSeconds(const model::SwitcherParams& params,
                     bool nextReady,
                     double now,
                     const ClockInput& clock) -> Step;
    auto TickBeats(const model::SwitcherParams& params,
                   bool nextReady,
                   double now,
                   const ClockInput& clock) -> Step;
    /// Finds the pulse to change at when the clock starts or jumps, else keeps it.
    void AnchorToClock(const ClockInput& clock, long long intervalPulses);
    /// A fade that isn't about to end: the next change waits for it.
    auto IsMidFade() const -> bool;
    /// Shows the next input from `now`, fading to it if fades take any time (`fadeSeconds`).
    void MoveOn(double now, double fadeSeconds);

    int m_current{-1};
    int m_next{-1};
    int m_held{-1};
    bool m_startsInterval{false}; //!< The next Tick starts a whole interval.
    int m_fadingOut{-1};
    double m_fadeDone{1.0}; //!< How far into the fade, 0 to 1, before easing.
    double m_lastTick{0.0};
    double m_lastChange{0.0};
    long long m_switchPulse{-1}; //!< Beats/bars: the pulse to change at; -1 until anchored.
    long long m_lastPulse{-1};
    bool m_songGrid{false};      //!< Anchored on Ableton's song position (else pulses since the clock appeared).
};

} // namespace gv::engine
