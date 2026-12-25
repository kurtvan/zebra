// The readouts: the Status pane (frame timing, lanes), the Messages pane (show issues and app messages) and the
// status bar along the window's bottom (live scene, MIDI, clock, audio, GPU time, Focus). Also the level meter.

#include "app/Shell.hpp"

#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace gv::app {

namespace {

constexpr float kReadoutGap = 28.f; //!< Space between the status bar's readouts.

void DrawLiveSceneReadout(const ShellState& state)
{
    const auto& performance = state.document->Get();
    const int live = state.engine->LiveScene();
    if (live >= 0 && live < static_cast<int>(performance.scenes.size()))
        ImGui::TextColored(kGreen, "LIVE  %s", performance.scenes[static_cast<size_t>(live)].DisplayName().c_str());
    else
        ImGui::TextColored(kDim, "Nothing live");
}

void DrawMidiReadout(const io::MidiInput& midi)
{
    if (auto cc = midi.LastControlChange())
        ImGui::TextColored(kDim, "MIDI ch %d CC %d = %d", cc->channel + 1, cc->controller, cc->value);
    else
        ImGui::TextColored(kDim, "MIDI: no CC received yet");
}

void DrawClockReadout(const io::MidiInput& midi)
{
    const auto clock = midi.Clock();
    ImGui::TextColored(clock.receiving ? (clock.running ? kGreen : kDim) : kDim, "%s", ClockText(clock).c_str());
    if (clock.receiving && ImGui::IsItemHovered())
        ImGui::SetTooltip("MIDI clock from %s", clock.sourceName.c_str());
}

/// The render size and the live scene's GPU time.
void DrawRenderReadout(const ShellState& state)
{
    ImGui::TextColored(kDim, "%dx%d", state.engine->RenderWidth(), state.engine->RenderHeight());
    if (state.liveGpuMs < 0.0)
        return;
    ImGui::SameLine(0, 12);
    const bool over = state.liveGpuMs > kGpuBudgetMs;
    ImGui::TextColored(over ? kAmber : kDim, "GPU %.1f ms", state.liveGpuMs);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The live scene's GPU time per frame, over the last second.%s",
                          over ? "\nOver 16.7 ms it can't keep up with 60 fps: try a smaller canvas or a lighter preset." : "");
}

/// That the live web preview is on, and whether browsers show all of the scene.
void DrawWebPreviewReadout(const std::vector<std::string>& refusals)
{
    if (refusals.empty())
        return ImGui::TextColored(kDim, "Web preview on");

    ImGui::TextColored(kAmber, "Web preview: some nodes not drawn");
    if (!ImGui::IsItemHovered())
        return;

    std::string reasons;
    for (const auto& refusal : refusals)
        reasons += (reasons.empty() ? "" : "\n") + refusal;
    ImGui::SetTooltip("%s", reasons.c_str());
}

/// Every readout, left to right.
void DrawStatusReadouts(const ShellState& state)
{
    DrawLiveSceneReadout(state);
    ImGui::SameLine(0, kReadoutGap);
    if (state.midi != nullptr)
        DrawMidiReadout(*state.midi);
    ImGui::SameLine(0, kReadoutGap);
    const auto stats = state.engine->GetStats();
    if (state.midi != nullptr)
    {
        DrawClockReadout(*state.midi);
        ImGui::SameLine(0, kReadoutGap);
    }
    ImGui::TextColored(kDim, "Audio");
    ImGui::SameLine();
    LevelMeter(stats.audioLevel * 2.f, 70.f, 5.f);
    ImGui::SameLine(0, kReadoutGap);
    if (stats.warmTotal > 0 && stats.warmDone < stats.warmTotal)
    {
        ImGui::TextColored(kAmber, "Preparing presets %d/%d", stats.warmDone, stats.warmTotal);
        ImGui::SameLine(0, kReadoutGap);
    }
    DrawRenderReadout(state);
    if (state.output->IsTurnedOn())
    {
        ImGui::SameLine(0, kReadoutGap);
        DrawOutputReadout(state);
    }
    if (state.webPreviewRefusals != nullptr)
    {
        ImGui::SameLine(0, kReadoutGap);
        DrawWebPreviewReadout(*state.webPreviewRefusals);
    }
    if (state.document->IsDirty())
    {
        ImGui::SameLine(0, kReadoutGap);
        ImGui::TextColored(kAmber, "Unsaved changes");
    }
}

/// Focus mode's button, at the bar's right end.
void DrawFocusButton(PaneLayout& panes, AppActions& actions)
{
    const char* focusLabel = panes.focus ? "Show Panels" : "Focus";
    const float padding = ImGui::GetStyle().FramePadding.x;
    const float focusWidth = ImGui::CalcTextSize(focusLabel).x + padding * 2.f;
    const float rightEnd = ImGui::GetWindowContentRegionMax().x - focusWidth;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + kReadoutGap, rightEnd));

    if (ImGui::SmallButton(focusLabel))
    {
        panes.ToggleFocus();
        actions.SettingsChanged();
    }

    if (!ImGui::IsItemHovered())
        return;

    const char* tooltip = panes.focus ? "Bring back the panels that were open (Cmd+0)"
                                      : "Hide every panel around the Graph (Cmd+0)";
    ImGui::SetTooltip("%s", tooltip);
}

} // namespace

void LevelMeter(float level, float width, float height)
{
    const float lineHeight = ImGui::GetFrameHeight();
    const ImVec2 position = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, lineHeight));
    const float y = position.y + (lineHeight - height) * 0.5f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(ImVec2(position.x, y), ImVec2(position.x + width, y + height), ImGui::GetColorU32(ImGuiCol_FrameBg), height * 0.5f);
    const float filled = std::clamp(level, 0.f, 1.f) * width;
    if (filled > 0.5f)
        draw->AddRectFilled(ImVec2(position.x, y), ImVec2(position.x + filled, y + height), ImGui::GetColorU32(level > 0.95f ? kAmber : kAccent), height * 0.5f);
}

auto ClockText(const io::ClockState& clock) -> std::string
{
    if (!clock.receiving)
        return "No MIDI clock";
    char text[64];
    if (clock.running && clock.positionKnown)
        std::snprintf(text, sizeof(text), "%.1f BPM  bar %lld . %d", clock.bpm, clock.Bar(), clock.BeatInBar());
    else if (clock.running)
        std::snprintf(text, sizeof(text), "%.1f BPM  playing", clock.bpm);
    else
        std::snprintf(text, sizeof(text), "%.1f BPM  stopped", clock.bpm);
    return text;
}

void Shell::DrawStatus(const ShellState& state)
{
    ImGui::Begin(kStatus);
    const auto stats = state.engine->GetStats();

    if (state.frameIntervalsMs != nullptr && !state.frameIntervalsMs->empty())
    {
        std::vector<float> values(state.frameIntervalsMs->begin(), state.frameIntervalsMs->end());
        const float worst = *std::max_element(values.begin(), values.end());
        char overlay[96];
        std::snprintf(overlay, sizeof(overlay), "frame interval: last %.1f ms, worst %.1f ms", values.back(), worst);
        ImGui::PlotLines("##frames", values.data(), static_cast<int>(values.size()), 0, overlay, 0.f, 50.f, ImVec2(-1, 60));
    }
    ImGui::Text("Frames over 25 ms: %lld", state.slowFrames);
    ImGui::SameLine(0, 24);
    ImGui::Text("Held (no new frame): %lld of %lld (%lld waiting for a scene)", stats.heldTicks, stats.ticks, stats.heldWaitingTicks);
    if (stats.warmTotal > 0)
        ImGui::Text("Pre-warm: %d / %d presets", stats.warmDone, stats.warmTotal);
    for (size_t lane = 0; lane < stats.laneQueue.size(); ++lane)
        ImGui::TextColored(kDim, "Lane %zu: %zu queued, live render %.1f ms CPU / %.1f ms GPU", lane, stats.laneQueue[lane], stats.laneRenderMs[lane], stats.laneGpuMs[lane]);
    if (state.thumbnails != nullptr)
        ImGui::TextColored(kDim, "Preview instances: %d", state.thumbnails->LiveInstances());
    ImGui::End();
}

void Shell::DrawMessages(const ShellState& state)
{
    ImGui::Begin(kMessages);
    if (state.issues != nullptr)
    {
        for (const auto& issue : *state.issues)
            ImGui::TextColored(issue.severity == model::Issue::Severity::Error ? kRed : kAmber, "%s %s", issue.path.c_str(), issue.message.c_str());
    }
    if (state.messages != nullptr)
    {
        for (const auto& message : *state.messages)
            ImGui::TextWrapped("%s", message.c_str());
    }
    ImGui::End();
}

void Shell::DrawStatusBar(ShellState& state, AppActions& actions)
{
    const float height = ImGui::GetFrameHeight() + 6.f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 3));
    if (ImGui::BeginViewportSideBar("##statusbar", ImGui::GetMainViewport(), ImGuiDir_Down, height,
                                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar))
    {
        if (ImGui::BeginMenuBar())
        {
            DrawStatusReadouts(state);
            DrawFocusButton(state.settings->panes, actions);
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace gv::app
