// A switcher's timing: its order, its intervals in seconds or on the MIDI clock's bar lines, and the
// input a click holds (see SwitcherClock.hpp).

#include "engine/SwitcherClock.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace gv::engine {

namespace {

auto CountsSeconds(const model::SwitcherParams& params) -> bool
{
    return params.unit == model::IntervalUnit::Seconds;
}

/// The interval on the MIDI clock.
auto IntervalPulses(const model::SwitcherParams& params) -> long long
{
    const bool countsBars = params.unit == model::IntervalUnit::Bars;
    const long long grid = countsBars ? kPulsesPerBar : kPulsesPerBeat;

    return grid * std::max(1, params.intervalCount);
}

/// How long a fade takes; 0: a cut. In beats, by the clock's tempo now: a fade moves on by time, so
/// it's smooth between pulses, and ends even if the clock stops halfway.
auto FadeSeconds(const model::SwitcherParams& params, const ClockInput& clock) -> double
{
    if (CountsSeconds(params))
        return std::min(params.fadeSeconds, LongestFade(params));

    constexpr double kUsualBpm = 120.0;
    const double bpm = clock.bpm > 0.0 ? clock.bpm : kUsualBpm;
    return std::min(params.fadeBeats, LongestFade(params)) * 60.0 / bpm;
}

auto IsRunning(const ClockInput& clock) -> bool
{
    return clock.receiving && clock.running;
}

/// Ableton's song position when we have it (changes land on its bar lines), else pulses since the
/// clock appeared.
auto PulsesNow(const ClockInput& clock) -> long long
{
    return clock.positionKnown ? clock.songPulses : clock.totalPulses;
}

} // namespace

auto LongestFade(const model::SwitcherParams& params) -> double
{
    if (CountsSeconds(params))
        return std::min(params.intervalSeconds, model::kMaxFadeSeconds);

    const auto intervalBeats =
        static_cast<double>(IntervalPulses(params)) / static_cast<double>(kPulsesPerBeat);
    return std::min(intervalBeats, model::kMaxFadeBeats);
}

void SwitcherClock::Start(int input, double now)
{
    *this = {};
    m_current = input;
    m_lastTick = now;
    m_lastChange = now;
}

void SwitcherClock::Restart(int input, double now)
{
    const int held = m_held;
    Start(input, now);
    m_held = held;
}

void SwitcherClock::ToggleHold(int input)
{
    if (input == m_held)
        return Resume();

    m_held = input;
    m_next = -1; // PlanNext plans the held one
}

void SwitcherClock::Resume()
{
    if (m_held < 0)
        return;

    m_held = -1;
    m_next = -1;
    m_startsInterval = true;
}

auto SwitcherClock::PlanNext(const model::SwitcherParams& params,
                             const std::vector<int>& inputs,
                             std::mt19937& random) -> int
{
    const auto isAmong = [&](int input) {
        return std::ranges::find(inputs, input) != inputs.end();
    };
    const bool lostHeldInput = m_held >= 0 && !isAmong(m_held);

    if (lostHeldInput)
        Resume();

    if (m_held >= 0)
    {
        m_next = m_held != m_current ? m_held : -1;
        return m_next;
    }

    const bool stillPlanned = m_next >= 0 && m_next != m_current && isAmong(m_next);

    if (!stillPlanned)
        m_next = PickNext(params.shuffle, inputs, random);

    return m_next;
}

auto SwitcherClock::PickNext(bool shuffle,
                             const std::vector<int>& inputs,
                             std::mt19937& random) const -> int
{
    std::vector<int> others;
    std::ranges::copy_if(inputs, std::back_inserter(others),
                         [&](int input) { return input != m_current; });

    if (others.empty())
        return -1;

    if (shuffle)
        return others[std::uniform_int_distribution<size_t>(0, others.size() - 1)(random)];

    const auto after = std::ranges::find_if(others, [&](int input) { return input > m_current; });
    return after != others.end() ? *after : others.front();
}

auto SwitcherClock::Tick(const model::SwitcherParams& params,
                         bool nextReady,
                         double now,
                         const ClockInput& clock) -> Step
{
    AdvanceFade(params, now, clock);

    const bool startsInterval = std::exchange(m_startsInterval, false);

    if (startsInterval)
    {
        m_lastChange = now;
        m_switchPulse = -1;
    }

    if (m_held >= 0)
    {
        // It never moves on by itself, and goes to the held input without waiting for the beat.
        const bool goesToHeld = m_next == m_held && nextReady && !IsMidFade();

        if (!goesToHeld)
            return Step::Stay;

        MoveOn(now, FadeSeconds(params, clock));
        return Step::Switch;
    }

    return CountsSeconds(params) ? TickSeconds(params, nextReady, now, clock)
                                 : TickBeats(params, nextReady, now, clock);
}

auto SwitcherClock::TickSeconds(const model::SwitcherParams& params,
                                bool nextReady,
                                double now,
                                const ClockInput& clock) -> Step
{
    const bool due = Reached(now, m_lastChange, params.intervalSeconds);
    const bool canMoveOn = m_next >= 0 && nextReady && !IsMidFade();

    if (!due || !canMoveOn)
        return Step::Stay;

    MoveOn(now, FadeSeconds(params, clock));
    return Step::Switch;
}

auto SwitcherClock::TickBeats(const model::SwitcherParams& params,
                              bool nextReady,
                              double now,
                              const ClockInput& clock) -> Step
{
    if (!IsRunning(clock))
        return Step::Stay;

    const long long intervalPulses = IntervalPulses(params);
    AnchorToClock(clock, intervalPulses);

    const bool due = m_lastPulse >= m_switchPulse;

    if (!due || m_next < 0)
        return Step::Stay;

    if (nextReady && !IsMidFade())
    {
        MoveOn(now, FadeSeconds(params, clock));
        m_switchPulse = NextSwitch(m_switchPulse, intervalPulses); // stay on the bar lines
        return Step::Switch;
    }

    const bool missedBarLine = m_lastPulse > m_switchPulse + kLateSwitchPulses;

    if (!missedBarLine)
        return Step::Stay;

    m_switchPulse = NextBarLine(m_lastPulse);
    return Step::MissedBarLine;
}

void SwitcherClock::AnchorToClock(const ClockInput& clock, long long intervalPulses)
{
    const long long pulses = PulsesNow(clock);
    const bool notAnchored = m_switchPulse < 0 || m_songGrid != clock.positionKnown;
    const bool clockJumped =
        pulses < m_lastPulse || pulses > NextSwitch(m_switchPulse, intervalPulses);

    if (notAnchored || clockJumped)
    {
        m_songGrid = clock.positionKnown;
        m_switchPulse = NextSwitch(CycleStart(pulses, kPulsesPerBar), intervalPulses);
    }

    m_lastPulse = pulses;
}

void SwitcherClock::AdvanceFade(const model::SwitcherParams& params,
                                double now,
                                const ClockInput& clock)
{
    const double elapsed = now - std::exchange(m_lastTick, now);

    if (!IsFading())
        return;

    const double fadeSeconds = FadeSeconds(params, clock);
    m_fadeDone = fadeSeconds > 0.0 ? m_fadeDone + elapsed / fadeSeconds : 1.0;

    if (m_fadeDone >= 1.0)
        m_fadingOut = -1;
}

auto SwitcherClock::IsMidFade() const -> bool
{
    // Close enough to the end that a change now can't be seen to skip: a fade as long as the interval
    // ends right when the next is due, give or take a frame, or the clock's tempo drifting.
    constexpr double kNearlyDone = 0.95;
    return IsFading() && m_fadeDone < kNearlyDone;
}

auto SwitcherClock::FadeMix() const -> double
{
    if (!IsFading())
        return 1.0;

    return m_fadeDone * m_fadeDone * (3.0 - 2.0 * m_fadeDone); // slow at both ends
}

void SwitcherClock::MoveOn(double now, double fadeSeconds)
{
    m_fadingOut = fadeSeconds > 0.0 ? m_current : -1;
    m_fadeDone = 0.0;
    m_current = m_next;
    m_next = -1;
    m_lastChange = now;
}

auto SwitcherClock::StateAt(double now,
                            const model::SwitcherParams& params,
                            const ClockInput& clock) const -> SwitcherState
{
    SwitcherState state{.passing = m_current,
                        .next = m_next,
                        .held = m_held,
                        .fadingOut = m_fadingOut,
                        .mix = FadeMix()};
    const bool staysPut = m_held >= 0 || m_next < 0;

    if (staysPut)
        return state;

    if (CountsSeconds(params))
    {
        state.secondsToNext = SecondsToNext(params, now);
        return state;
    }

    const double beatsToNext = BeatsToNext();
    state.waitingForClock = !IsRunning(clock) || beatsToNext < 0;

    if (!state.waitingForClock)
        state.beatsToNext = beatsToNext;

    return state;
}

auto SwitcherClock::SecondsToNext(const model::SwitcherParams& params, double now) const -> double
{
    return std::max(0.0, m_lastChange + params.intervalSeconds - now);
}

auto SwitcherClock::BeatsToNext() const -> double
{
    if (m_switchPulse < 0)
        return -1.0;

    const auto pulsesLeft = static_cast<double>(m_switchPulse - m_lastPulse);
    return std::max(0.0, pulsesLeft / static_cast<double>(kPulsesPerBeat));
}

} // namespace gv::engine
