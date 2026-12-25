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

    const bool changed =
        m_outputControl.Follow(m_displays, m_editorDisplay, m_settings.outputDisplay);

    if (!changed)
        return;

    SaveSettings(); // it may be the first display chosen
    UpdateRenderSize();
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
    // A video render has no new frames for the output, and goes on once the menu closes.
    const bool nothingToShow = !m_liveOutput.IsOpen() || m_renderJob;
    if (nothingToShow)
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
    m_settings.outputDisplay = Remember(display, m_displays);
    SaveSettings();
}

} // namespace gv::app
