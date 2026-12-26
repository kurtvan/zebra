// The Setup pane: the show's name, its canvas size, audio input, timeline output, MIDI and the library and
// texture folders. Settings edits go through AppActions; the canvas size is part of the show (undoable).

#include "app/Shell.hpp"

#include "app/CanvasPresets.hpp"
#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "app/nodes/ValueSlider.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

namespace {

/// A canvas size the model accepts: clamped to the allowed range and rounded down to an even number.
auto CanvasSize(int size) -> int
{
    return std::clamp(size, model::kMinCanvasSize, model::kMaxCanvasSize) & ~1;
}

/// Changes the show's canvas to `changed`, if it's different, as one undoable edit.
void SetCanvas(const ShellState& state, AppActions& actions, model::Canvas changed)
{
    const auto& performance = state.document->Get();
    if (changed == performance.canvas)
        return;
    auto edited = performance;
    edited.canvas = changed;
    actions.Edit(std::move(edited), "Change Canvas Size");
}

/// A typed canvas width or height. It applies when the field is left, so the lanes don't resize on every keystroke:
/// returns the size then, else nothing. `field` holds what's being typed (-1: not editing).
auto EditCanvasSizeField(const char* id, const HelpText& help, int value, int& field)
    -> std::optional<int>
{
    int shown = field >= 0 ? field : value;
    ImGui::SetNextItemWidth(80);

    if (ImGui::InputInt(id, &shown, 0, 0))
        field = shown;

    ExplainItem(help);

    if (!ImGui::IsItemDeactivated())
        return std::nullopt;

    const int typed = field;
    field = -1;

    return typed >= 0 ? std::optional<int>(CanvasSize(typed)) : std::nullopt;
}

/// The common canvas sizes ("1920x1080 (HD)"...), or "Custom".
void DrawCanvasPresetCombo(const ShellState& state, AppActions& actions)
{
    const model::Canvas& canvas = state.document->Get().canvas;
    const char* current = "Custom";
    for (const auto& preset : kCanvasPresets)
    {
        if (preset.width == canvas.width && preset.height == canvas.height)
            current = preset.label;
    }
    ImGui::SetNextItemWidth(-1);
    const bool open = ImGui::BeginCombo("##canvas-preset", current);
    ExplainItem(help::kCanvasPreset);

    if (!open)
        return;

    for (const auto& preset : kCanvasPresets)
    {
        const bool chosen = preset.width == canvas.width && preset.height == canvas.height;

        if (ImGui::Selectable(preset.label, chosen))
            SetCanvas(state, actions, {false, preset.width, preset.height});

        const std::string what = "Sets the picture to " + std::to_string(preset.width) + " x " +
                                 std::to_string(preset.height) + " pixels.";
        ExplainItemWithOption({.name = preset.label, .what = what});
    }

    ImGui::EndCombo();
}

/// The live scene's GPU time per frame, against what 60 fps allows.
void DrawLiveGpuTime(const ShellState& state)
{
    if (state.liveGpuMs < 0.0)
        return;

    if (state.liveGpuMs > kGpuBudgetMs)
        ImGui::TextColored(kAmber, "Live scene: %.1f ms GPU per frame, over the %.1f ms\nthat 60 fps allows.", state.liveGpuMs, kGpuBudgetMs);
    else
        ImGui::TextColored(kDim, "Live scene: %.1f ms GPU per frame (60 fps allows %.1f).", state.liveGpuMs, kGpuBudgetMs);

    ExplainItemWithOption(help::kGpuTime);
}

void DrawPerformanceName(const ShellState& state, AppActions& actions)
{
    ImGui::SeparatorText("Performance");
    std::string name = state.document->Get().name;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##performance-name", "Performance name", &name))
    {
        auto edited = state.document->Get();
        edited.name = name;
        actions.Edit(std::move(edited), "Rename Performance", "performance-name");
    }
    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.EndEdit();

    ExplainItem(help::kShowName);
    DimTextWrapped("%s", state.document->Path().empty() ? "Not saved yet"
                                                        : state.document->Path().c_str());
    ExplainItemWithOption(help::kShowFile);
}

/// The slider for the channel that triggers scenes.
void DrawMidiChannel(const ShellState& state, AppActions& actions)
{
    int channel = state.settings->midiChannel + 1;
    ImGui::SetNextItemWidth(-80);

    if (DrawValueSlider("Channel", channel, 1, 16))
        actions.SetMidiChannel(channel - 1);

    ExplainItem(help::kMidiChannel);
}

/// The MIDI sources Zebra listens to: how many, then their names.
void DrawMidiSources(const std::vector<std::string>& sources)
{
    ImGui::Text("%zu source%s", sources.size(), sources.size() == 1 ? "" : "s");
    ExplainItemWithOption(help::kMidiSources);

    for (const auto& source : sources)
        ImGui::BulletText("%s", source.c_str());
}

/// The MIDI clock and where it comes from, or how to turn it on in Ableton.
void DrawMidiClock(const io::ClockState& clock)
{
    ImGui::Text("Clock: %s", ClockText(clock).c_str());
    ExplainItemWithOption(help::kMidiClock);

    if (!clock.receiving)
    {
        DimTextWrapped("In Ableton: Preferences > Link, Tempo & MIDI, turn on Sync for the "
                       "IAC Driver output.");
        return;
    }

    if (!clock.sourceName.empty())
        ImGui::TextColored(kDim, "from %s", clock.sourceName.c_str());
}

/// The MIDI channel, the sources and the clock.
void DrawMidiSetup(const ShellState& state, AppActions& actions)
{
    ImGui::SeparatorText("MIDI");
    DrawMidiChannel(state, actions);
    ImGui::TextColored(kDim, "Scenes are triggered by CC %d on this channel.",
                       io::kSceneTriggerController);

    if (state.midi == nullptr)
        return;

    DrawMidiSources(state.midi->SourceNames());
    DrawMidiClock(state.midi->Clock());
}

/// The list of inputs to capture from.
void DrawAudioDevicePicker(const Settings& settings,
                           const std::vector<std::string>& devices,
                           AppActions& actions)
{
    const char* current =
        settings.audioDevice.empty() ? "System default" : settings.audioDevice.c_str();
    ImGui::SetNextItemWidth(-80);

    const bool open = ImGui::BeginCombo("##audio", current);
    ExplainItem(help::kAudioDevice);

    if (!open)
        return;

    if (ImGui::Selectable("System default", settings.audioDevice.empty()))
        actions.SetAudioDevice("");

    ExplainItemWithOption(help::kDefaultInput);

    for (const auto& device : devices)
    {
        if (ImGui::Selectable(device.c_str(), device == settings.audioDevice))
            actions.SetAudioDevice(device);

        HelpText deviceHelp = help::kInputDevice;
        deviceHelp.name = device;
        ExplainItemWithOption(deviceHelp);
    }

    ImGui::EndCombo();
}

/// The input's gain, and the level coming in after it.
void DrawAudioGain(const ShellState& state, AppActions& actions)
{
    ImGui::SetNextItemWidth(-80);

    if (DrawValueSlider("Gain", state.settings->gain, 0.f, 8.f, "%.2fx"))
        actions.SettingsChanged();

    ExplainItem(help::kAudioGain);

    const float level = state.engine->GetStats().audioLevel;
    LevelMeter(level * 2.f, std::max(40.f, ImGui::GetContentRegionAvail().x - 80.f), 6.f);
    ExplainItemWithOption(help::kAudioLevel);
}

} // namespace

void Shell::DrawSetup(ShellState& state, AppActions& actions)
{
    ImGui::Begin(kSetup);
    ExplainPane(help::kSetupPane);
    auto& settings = *state.settings;
    DrawPerformanceName(state, actions);

    ImGui::SeparatorText("Output");
    DrawOutputSetup(state, actions);
    DrawCanvas(state, actions);

    DrawAudioInputSetup(state, actions);
    if (state.timeline != nullptr)
        DrawTimelineOutput(state, actions);
    DrawMidiSetup(state, actions);

    ImGui::SeparatorText("Folders");
    ImGui::Text("Library");
    DrawLibraryFolders(settings, actions);
    ImGui::Text("Textures");
    DimTextWrapped("%s", settings.texturePaths.empty()
                             ? "(not set: presets that use textures sample black)"
                             : settings.texturePaths.front().c_str());
    const bool choose = ImGui::Button("Choose...##textures");
    ExplainItem(help::kTextureFolder);

    if (choose)
    {
        if (auto folder = ChooseFolder("Choose the texture folder"))
            actions.SetTextureFolder(*folder);
    }
    ImGui::End();
}

void Shell::DrawCanvas(const ShellState& state, AppActions& actions)
{
    const model::Canvas& canvas = state.document->Get().canvas;
    bool match = canvas.matchScreen;
    if (ImGui::Checkbox("Match screen", &match))
        SetCanvas(state, actions, {match, canvas.width, canvas.height});

    ExplainItem(help::kMatchScreen);

    if (canvas.matchScreen)
    {
        DimTextWrapped("Rendering at %dx%d, at most 1,920 pixels wide. With one screen, Cmd+F "
                       "shows only the visuals on it.",
                       state.engine->RenderWidth(), state.engine->RenderHeight());
    }
    else
    {
        DrawCanvasPresetCombo(state, actions);
        DrawCanvasSizeFields(state, actions);
        DimTextWrapped("Every scene renders at this size. On a screen of another shape, "
                       "black bars fill the rest.");
    }
    DrawLiveGpuTime(state);
}

void Shell::DrawCanvasSizeFields(const ShellState& state, AppActions& actions)
{
    const model::Canvas& canvas = state.document->Get().canvas;
    if (auto width = EditCanvasSizeField("##canvas-width", help::kCanvasWidth, canvas.width,
                                         m_canvasWidthField))
        SetCanvas(state, actions, {false, *width, canvas.height});
    ImGui::SameLine();
    ImGui::TextUnformatted("x");
    ImGui::SameLine();
    if (auto height = EditCanvasSizeField("##canvas-height", help::kCanvasHeight, canvas.height,
                                          m_canvasHeightField))
        SetCanvas(state, actions, {false, canvas.width, *height});
    ImGui::SameLine();
    ImGui::TextColored(kDim, "pixels");
}

void Shell::DrawAudioInputSetup(ShellState& state, AppActions& actions)
{
    ImGui::SeparatorText("Audio input");
    DrawAudioDevicePicker(*state.settings, m_audioDevices, actions);
    ImGui::SameLine();

    const bool refresh = ImGui::Button("Refresh");
    ExplainItem(help::kAudioRefresh);

    if (refresh)
        m_audioDevices = io::AudioInput::ListDevices();

    const bool opening = state.audio != nullptr && state.audio->IsOpening();
    const bool failed = state.audio != nullptr && !opening && !state.audio->IsOpen();

    if (opening)
        ImGui::TextColored(kRed, "Not capturing yet: the device isn't answering (another app may "
                                 "be holding it).");
    else if (failed)
        ImGui::TextColored(kRed, "Not capturing: the device couldn't be opened or was removed.");

    DrawAudioGain(state, actions);
}

void Shell::DrawTimelineOutput(ShellState& state, AppActions& actions)
{
    ImGui::SeparatorText("Timeline");
    ImGui::TextColored(kDim, "Play and edit it in the Timeline pane.");

    const std::string& chosen = state.settings->audioOutput;
    const char* current = chosen.empty() ? "System default" : chosen.c_str();
    ImGui::SetNextItemWidth(-80);
    const bool open = ImGui::BeginCombo("Output", current);
    ExplainItem(help::kTimelineOutput);

    if (!open)
        return;

    if (ImGui::Selectable("System default", chosen.empty()))
        actions.SetAudioOutput("");

    ExplainItemWithOption(help::kDefaultOutput);

    for (const auto& device : m_outputDevices)
    {
        if (ImGui::Selectable(device.c_str(), device == state.settings->audioOutput))
            actions.SetAudioOutput(device);

        HelpText deviceHelp = help::kOutputDevice;
        deviceHelp.name = device;
        ExplainItemWithOption(deviceHelp);
    }

    ImGui::EndCombo();
}

} // namespace gv::app
