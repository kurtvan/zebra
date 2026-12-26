#pragma once

// When the help box shows (Help.hpp): while Option is held on its own, or from one press of ? to the
// next. Pure, so the timing is tested without ImGui (test_help.cpp).

#include <optional>

namespace gv::app {

/// What the keyboard and mouse are doing this frame.
struct HelpInput {
    double seconds{0.0};    //!< The time now.
    bool optionHeld{false}; //!< Option is down.
    bool otherKeyPressed{
        false};            //!< Another key went down, or another modifier (Cmd, Shift) is down.
    bool mouseHeld{false}; //!< A mouse button is down.
    bool questionPressed{false}; //!< ? was pressed.
    bool typing{false};          //!< A text field has the keyboard.
};

/// Whether help shows, from Option and ?.
class HelpKey
{
public:
    /// Option is held this long before help shows, so Option on its way to a shortcut doesn't flash it.
    static constexpr double kDelaySeconds = 0.1;
    /// The same in a text field, where Option starts letters like é and jumps between words.
    static constexpr double kTypingDelaySeconds = 0.5;

    void Step(const HelpInput& input)
    {
        if (input.questionPressed && !input.typing)
            Toggle();

        FollowOption(input);
        m_mouseHeld = input.mouseHeld;
    }

    /// Turns help on until the next time, or off.
    void Toggle()
    {
        m_staysOn = !m_staysOn;
    }

    /// Help shows now. Never while a mouse button is down: that's a click or a drag at work.
    [[nodiscard]] auto IsShowing() const -> bool
    {
        return !m_mouseHeld && (m_staysOn || m_optionShows);
    }

    [[nodiscard]] auto StaysOn() const -> bool
    {
        return m_staysOn;
    }

private:
    void FollowOption(const HelpInput& input)
    {
        m_optionShows = false;

        if (!input.optionHeld)
        {
            m_heldSince.reset();
            m_usedForMore = false;
            return;
        }

        if (!m_heldSince)
            m_heldSince = input.seconds;

        // Option was part of a shortcut, a click or a drag: no help until it's let go.
        if (input.otherKeyPressed || input.mouseHeld)
            m_usedForMore = true;

        const double delay = input.typing ? kTypingDelaySeconds : kDelaySeconds;
        m_optionShows = !m_usedForMore && input.seconds - *m_heldSince >= delay;
    }

    bool m_staysOn{false};
    bool m_optionShows{false};
    bool m_usedForMore{false}; //!< Something else was pressed since Option went down.
    bool m_mouseHeld{false};
    std::optional<double> m_heldSince; //!< When Option went down.
};

} // namespace gv::app
