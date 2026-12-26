// The output window in the editor: Setup's switch and choice of display, and the status bar's
// note that it's on.

#include "app/Help.hpp"
#include "app/OutputControl.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>

#include <string>

namespace gv::app {

namespace {

auto DescribeDisplay(const Display& display) -> std::string
{
    return display.name + " (" + std::to_string(display.width) + "x" +
           std::to_string(display.height) + ")";
}

/// What the choice of display shows while it's closed.
auto DescribeChosenDisplay(const ShellState& state) -> std::string
{
    const RememberedDisplay& chosen = state.settings->outputDisplay;
    if (!chosen.IsChosen())
        return "Choose a display";

    const Display* display = FindDisplay(*state.displays, chosen);
    return display != nullptr ? DescribeDisplay(*display) : chosen.name + " (not connected)";
}

void DrawDisplayChoice(const ShellState& state, AppActions& actions)
{
    const Display* chosen = FindDisplay(*state.displays, state.settings->outputDisplay);

    ImGui::SetNextItemWidth(-1);
    const bool open = ImGui::BeginCombo("##output-display", DescribeChosenDisplay(state).c_str());
    ExplainItem(help::kOutputDisplay);

    if (!open)
        return;

    for (const Display& display : *state.displays)
    {
        const bool hasEditor = display.id == state.editorDisplay;
        const std::string label =
            DescribeDisplay(display) + (hasEditor ? ", Zebra is here" : "") + "##" + display.uuid;

        if (ImGui::Selectable(label.c_str(), &display == chosen))
            actions.ChooseOutputDisplay(display);

        const std::string name = DescribeDisplay(display);
        HelpText displayHelp = help::kDisplayOption;
        displayHelp.name = name;
        ExplainItemWithOption(displayHelp);
    }

    ImGui::EndCombo();
}

auto StateColour(OutputState state) -> const ImVec4&
{
    return state == OutputState::On ? kGreen : kAmber;
}

} // namespace

void DrawOutputSetup(const ShellState& state, AppActions& actions)
{
    bool on = state.output->IsTurnedOn();
    if (ImGui::Checkbox("Output window", &on))
        actions.ToggleOutput();

    ExplainItem(help::kOutputWindow);

    DrawDisplayChoice(state, actions);

    const OutputState output = state.output->State();
    if (output == OutputState::Off)
        return;

    ImGui::PushStyleColor(ImGuiCol_Text, StateColour(output));
    ImGui::TextWrapped("%s", OutputStateText(output, state.settings->outputDisplay.name).c_str());
    ImGui::PopStyleColor();
}

void DrawOutputReadout(const ShellState& state)
{
    const OutputState output = state.output->State();
    const std::string& display = state.settings->outputDisplay.name;

    if (output == OutputState::On)
        ImGui::TextColored(kGreen, "Output on %s", display.c_str());
    else
        ImGui::TextColored(kAmber, "Output waiting");


    if (!ImGui::IsItemHovered())
        return;

    const std::string now = OutputStateText(output, display);
    ExplainItem(help::WithNow(help::kOutputReadout, now));
}

} // namespace gv::app
