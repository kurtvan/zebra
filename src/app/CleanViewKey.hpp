#pragma once

// The node canvas's clean-view key (Tab): hold it to peek at the picture without the graph, tap it
// to keep the graph hidden until the next tap. Pure, so the timing is tested without ImGui
// (test_canvas_picture.cpp).

namespace gv::app {

/// Whether the canvas hides its graph, from the clean-view key's presses and releases.
class CleanViewKey
{
public:
    /// A press let go within this many seconds is a tap (it toggles); held longer, it's a peek.
    static constexpr double kTapSeconds = 0.25;

    /// The key went down at `seconds`. A repeat while it's held changes nothing.
    void Press(double seconds)
    {
        if (m_held)
            return;

        m_held = true;
        m_pressedAt = seconds;
    }

    /// The key came up at `seconds`: a tap toggles the kept clean view, a peek just ends.
    void Release(double seconds)
    {
        if (!m_held)
            return;

        m_held = false;
        const bool tapped = seconds - m_pressedAt < kTapSeconds;

        if (tapped)
            m_kept = !m_kept;
    }

    /// The toolbar's toggle: keeps the clean view, or brings the graph back.
    void Toggle()
    {
        m_kept = !m_kept;
    }

    /// The graph is hidden: the key is held, or the clean view was kept.
    [[nodiscard]] auto IsClean() const -> bool
    {
        return m_held || m_kept;
    }

    /// The key is down now.
    [[nodiscard]] auto IsHeld() const -> bool
    {
        return m_held;
    }

private:
    bool m_held{false};      //!< The key is down.
    bool m_kept{false};      //!< A tap turned the clean view on, until the next tap.
    double m_pressedAt{0.0}; //!< When the key went down, in seconds.
};

} // namespace gv::app
