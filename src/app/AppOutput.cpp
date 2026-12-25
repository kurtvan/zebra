// The output window's part of the app: following the displays as they come and go, turning the
// window on and off, and telling the artist what became of it.

#include "app/App.hpp"

#include "app/macos/Displays.hpp"

namespace gv::app {

/// Once a frame: opens, moves or closes the output window to match the displays there are now.
void App::FollowDisplays()
{
    UpdateDisplays();
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext); // a new window shares its textures

    const OutputState stateBefore = m_outputControl.State();
    const auto coveredBefore = m_outputControl.Covered();
    const RememberedDisplay chosenBefore = m_settings.outputDisplay;

    m_outputControl.Follow(m_displays, m_editorDisplay, m_settings.outputDisplay);

    if (m_settings.outputDisplay != chosenBefore)
        SaveSettings();

    if (m_outputControl.Covered() != coveredBefore)
        UpdateRenderSize();

    if (m_outputControl.State() != stateBefore)
        TellOutputState();
}

void App::UpdateDisplays()
{
    if (m_options.smokeOutput)
    {
        m_displays = SmokeDisplays();
        return;
    }

    if (TakeDisplaysChanged())
        m_displays = ListDisplays();

    // Minimised, the window is on no display: it will come back to the one it was on.
    m_editorDisplay = DisplayOfWindow(m_editorWindow).value_or(m_editorDisplay);
}

void App::TellOutputState()
{
    const OutputState state = m_outputControl.State();

    if (state != OutputState::Off)
        AddMessage(OutputStateText(state, m_settings.outputDisplay.name));
}

void App::KeepOutputMoving()
{
    if (!m_liveOutput.IsOpen())
        return;

    TriggerSceneFromMidi();
    CutToCuedScene();
    ShowOnOutput(TickEngine());
}

void App::ToggleOutput()
{
    m_outputControl.TurnOn(!m_outputControl.IsTurnedOn());
}

void App::ChooseOutputDisplay(const Display& display)
{
    m_settings.outputDisplay = {display.uuid, display.name};
    SaveSettings();
}

} // namespace gv::app
