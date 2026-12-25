// The output window's rules: it never covers the editor, and it comes back when its display does.

#include "app/OutputControl.hpp"

#include <algorithm>
#include <utility>

namespace gv::app {

namespace {

auto FirstDisplayWithoutEditor(const std::vector<Display>& displays, std::uint32_t editorDisplay)
    -> const Display*
{
    const auto found = std::ranges::find_if(
        displays, [&](const Display& display) { return display.id != editorDisplay; });

    return found == displays.end() ? nullptr : &*found;
}

auto IsNameShared(const std::string& name, const std::vector<Display>& displays) -> bool
{
    return std::ranges::count(displays, name, &Display::name) > 1;
}

/// Remembers it when another display with the chosen one's name turns up. True if it's news.
auto NoteSharedName(RememberedDisplay& chosen, const std::vector<Display>& displays) -> bool
{
    if (chosen.nameWasShared || !chosen.IsChosen())
        return false;

    chosen.nameWasShared = IsNameShared(chosen.name, displays);
    return chosen.nameWasShared;
}

} // namespace

auto Remember(const Display& display, const std::vector<Display>& displays) -> RememberedDisplay
{
    return {display.uuid, display.name, IsNameShared(display.name, displays)};
}

auto FindDisplay(const std::vector<Display>& displays, const RememberedDisplay& remembered)
    -> const Display*
{
    const auto sameUuid = std::ranges::find(displays, remembered.uuid, &Display::uuid);
    if (!remembered.uuid.empty() && sameUuid != displays.end())
        return &*sameUuid;

    if (remembered.nameWasShared)
        return nullptr;

    const auto sameName = std::ranges::find(displays, remembered.name, &Display::name);
    const bool nameIsUnique =
        sameName != displays.end() && !IsNameShared(remembered.name, displays);
    return nameIsUnique ? &*sameName : nullptr;
}

auto OutputStateText(OutputState state, const std::string& display) -> std::string
{
    switch (state)
    {
        case OutputState::Off:
            return "The output window is off.";
        case OutputState::On:
            return "The output window is on " + display + ".";
        case OutputState::NoSecondDisplay:
            return "Connect a second display for the output window. With one display, Cmd+F shows "
                   "only the visuals on it.";
        case OutputState::DisplayMissing:
            return display + " isn't connected. The output window opens when it is.";
        case OutputState::EditorIsThere:
            return "This window is on " + display +
                   ", so the output window stays closed there. Move this window to another "
                   "display, or choose another one for the output.";
        case OutputState::Failed:
            return "The output window couldn't be opened on " + display + " (see the log).";
    }

    return {};
}

auto OutputControl::Follow(const std::vector<Display>& displays,
                           std::uint32_t editorDisplay,
                           RememberedDisplay& chosen) -> bool
{
    const bool newlyShared = NoteSharedName(chosen, displays);

    if (!m_turnedOn)
        return TurnOff() || newlyShared;

    const bool noneChosen = !chosen.IsChosen();
    const Display* target = noneChosen ? FirstDisplayWithoutEditor(displays, editorDisplay)
                                       : FindDisplay(displays, chosen);

    if (target == nullptr)
        m_failedOn.reset(); // plugged in again, it's worth another try

    const OutputState before = std::exchange(m_state, StateWith(target, editorDisplay, noneChosen));

    if (m_state != OutputState::On)
    {
        Uncover();
        return newlyShared || m_state != before;
    }

    if (noneChosen)
        chosen = Remember(*target, displays);

    const bool opened = Cover(*target);
    return opened || noneChosen || newlyShared || m_state != before;
}

auto OutputControl::TurnOff() -> bool
{
    Uncover();
    m_covered.reset();
    return std::exchange(m_state, OutputState::Off) != OutputState::Off;
}

auto OutputControl::StateWith(const Display* target,
                              std::uint32_t editorDisplay,
                              bool noneChosen) const -> OutputState
{
    if (target == nullptr)
        return noneChosen ? OutputState::NoSecondDisplay : OutputState::DisplayMissing;

    if (target->id == editorDisplay)
        return OutputState::EditorIsThere;

    return m_failedOn == *target ? OutputState::Failed : OutputState::On;
}

/// Opens the window on `target`, or opens it afresh if that display was unplugged for a moment,
/// or its id, size or place changed. True if it opened now.
auto OutputControl::Cover(const Display& target) -> bool
{
    const bool alreadyThere = m_isOpen && !m_surface.LostDisplay() && m_covered == target;
    if (alreadyThere)
        return false;

    m_isOpen = m_surface.Open(target);

    if (m_isOpen)
    {
        m_covered = target;
        return true;
    }

    m_failedOn = target;
    m_state = OutputState::Failed;
    return false;
}

void OutputControl::Uncover()
{
    if (!m_isOpen)
        return;

    m_surface.Close();
    m_isOpen = false;
}

} // namespace gv::app
