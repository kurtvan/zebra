// Whether a playing video shows about as many new frames as it has, for the scene list's warning:
// with too many large videos at once, decoding is what falls behind first. Pure.
#pragma once

#include <algorithm>

namespace gv::app {

/// Measures one video over a couple of seconds at a time.
class VideoPace
{
public:
    /// Call every tick. `framesShown`: how many new frames it has shown so far. `fps`: how many a
    /// second it has at its speed; 0: not known, so it's never behind.
    void Count(bool playing, long long framesShown, double fps, double nowSeconds)
    {
        const bool startsOver = !playing || fps <= 0.0 || fps != m_fps;

        if (startsOver)
        {
            const bool canMeasure = playing && fps > 0.0;
            *this = {};
            m_fps = canMeasure ? fps : 0.0;
            StartWindow(framesShown, nowSeconds);
            return;
        }

        ++m_ticks;
        const double seconds = nowSeconds - m_since;

        if (seconds < kWindowSeconds)
            return;

        // A tick shows one new frame at most, however many the video has.
        const double due = std::min(m_fps * seconds, static_cast<double>(m_ticks));
        m_shownFps = static_cast<double>(framesShown - m_framesBefore) / seconds;
        const bool isSlow =
            static_cast<double>(framesShown - m_framesBefore) < due * kKeepsUpShare;
        m_slowWindows = isSlow ? m_slowWindows + 1 : 0;
        StartWindow(framesShown, nowSeconds);
    }

    /// True while it plays and showed too few new frames twice in a row: once can be a hiccup.
    [[nodiscard]] auto IsBehind() const -> bool
    {
        return m_slowWindows >= 2;
    }

    /// How many new frames a second it showed over the last couple of seconds.
    [[nodiscard]] auto ShownFps() const -> double
    {
        return m_shownFps;
    }

private:
    static constexpr double kWindowSeconds = 2.0;
    /// Looping back and frames that fall between two ticks cost a few percent.
    static constexpr double kKeepsUpShare = 0.75;

    void StartWindow(long long framesShown, double nowSeconds)
    {
        m_framesBefore = framesShown;
        m_since = nowSeconds;
        m_ticks = 0;
    }

    double m_fps{0.0}; //!< 0: not measuring.
    double m_since{0.0};
    long long m_framesBefore{0};
    long long m_ticks{0};
    double m_shownFps{0.0};
    int m_slowWindows{0}; //!< In a row.
};

} // namespace gv::app
