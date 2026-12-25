// The output window's rules: it never covers the editor, and it comes back when its display does.

#include "app/OutputControl.hpp"

#include <algorithm>

namespace gv::app {

namespace {

auto FirstDisplayWithoutEditor(const std::vector<Display>& displays, std::uint32_t editorDisplay)
    -> const Display*
{
    const auto found = std::ranges::find_if(
        displays, [&](const Display& display) { return display.id != editorDisplay; });

    return found == displays.end() ? nullptr : &*found;
}

} // namespace

auto FindDisplay(const std::vector<Display>& displays, const RememberedDisplay& remembered)
    -> const Display*
{
    const auto sameUuid = std::ranges::find(displays, remembered.uuid, &Display::uuid);
    if (sameUuid != displays.end())
        return &*sameUuid;

    const auto sameName = std::ranges::find(displays, remembered.name, &Display::name);
    const bool nameIsUnique = std::ranges::count(displays, remembered.name, &Display::name) == 1;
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

void OutputControl::Follow(const std::vector<Display>& displays,
                           std::uint32_t editorDisplay,
                           RememberedDisplay& chosen)
{
    if (!m_turnedOn)
    {
        Uncover();
        m_covered.reset();
        m_state = OutputState::Off;
        return;
    }

    const bool noneChosen = chosen.uuid.empty();
    const Display* target = noneChosen ? FirstDisplayWithoutEditor(displays, editorDisplay)
                                       : FindDisplay(displays, chosen);

    m_state = StateWith(target, editorDisplay, noneChosen);
    if (m_state != OutputState::On)
        return Uncover();

    chosen = {target->uuid, target->name};
    Cover(*target);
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

/// Opens the window on `target`, or opens it afresh if that display's id, size or place changed.
void OutputControl::Cover(const Display& target)
{
    const bool alreadyThere = m_isOpen && m_covered == target;
    if (alreadyThere)
        return;

    m_isOpen = m_surface.Open(target);

    if (m_isOpen)
    {
        m_covered = target;
        return;
    }

    m_failedOn = target;
    m_state = OutputState::Failed;
}

void OutputControl::Uncover()
{
    if (!m_isOpen)
        return;

    m_surface.Close();
    m_isOpen = false;
}

} // namespace gv::app
