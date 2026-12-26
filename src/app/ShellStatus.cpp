// The readouts: the Status pane (frame timing, lanes), the Messages pane (show issues and app messages) and the
// status bar along the window's bottom (live scene, MIDI, clock, audio, GPU time, Focus). Also the level meter.

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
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
constexpr int kLayoutSettlesByFrame = 5;
constexpr float kLongestSeenFrame = 0.1f; //!< Seconds a frame counts toward a message.
constexpr float kFocusRoom = 140.f; //!< Kept free at the bar's right end for the Focus button.
constexpr float kNarrowestMessage = 120.f; //!< Less room than this shows no message.

/// False when `text` was cut partway through a multi-byte (UTF-8) letter.
auto EndsOnWholeLetter(const std::string& text) -> bool
{
    size_t lead = text.size() - 1;

    while (lead > 0 && (static_cast<unsigned char>(text[lead]) & 0xC0) == 0x80)
        --lead;

    const auto first = static_cast<unsigned char>(text[lead]);
    const size_t length = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;

    return text.size() - lead == length;
}

/// `message`, cut with "..." to fit `width` as a button.
auto ShortenMessage(std::string message, float width) -> std::string
{
    const float room = width - ImGui::GetStyle().FramePadding.x * 2.f;

    if (ImGui::CalcTextSize(message.c_str()).x <= room)
        return message;

    while (!message.empty() && ImGui::CalcTextSize((message + "...").c_str()).x > room)
        message.pop_back();

    // Don't leave half of a multi-byte letter.
    while (!message.empty() && !EndsOnWholeLetter(message))
        message.pop_back();

    return message + "...";
}

void DrawLiveSceneReadout(const ShellState& state)
{
    const auto& performance = state.document->Get();
    const int live = state.engine->LiveScene();
    const bool isLive = live >= 0 && live < static_cast<int>(performance.scenes.size());

    if (isLive)
    {
        const auto& scene = performance.scenes[static_cast<size_t>(live)];
        ImGui::TextColored(kGreen, "LIVE  %s", scene.DisplayName().c_str());
    }
    else
    {
        ImGui::TextColored(kDim, "Nothing live");
    }

    ExplainItemWithOption(help::kLiveReadout);
}

void DrawMidiReadout(const io::MidiInput& midi)
{
    const auto cc = midi.LastControlChange();

    if (cc)
    {
        ImGui::TextColored(kDim, "MIDI ch %d CC %d = %d", cc->channel + 1, cc->controller,
                           cc->value);
    }
    else
    {
        ImGui::TextColored(kDim, "MIDI: no CC received yet");
    }

    ExplainItemWithOption(help::kMidiReadout);
}

void DrawClockReadout(const io::MidiInput& midi)
{
    const auto clock = midi.Clock();
    const bool isRunning = clock.receiving && clock.running;
    const ImVec4 colour = isRunning ? kGreen : kDim;

    ImGui::TextColored(colour, "%s", ClockText(clock).c_str());

    if (!ImGui::IsItemHovered())
        return;

    const std::string from =
        clock.receiving ? "From " + clock.sourceName + "." : std::string("None is coming in.");
    ExplainItem(help::WithNow(help::kMidiClock, from));
}

/// The render size and the live scene's GPU time.
void DrawRenderReadout(const ShellState& state)
{
    ImGui::TextColored(kDim, "%dx%d", state.engine->RenderWidth(), state.engine->RenderHeight());
    ExplainItemWithOption(help::kRenderSize);

    if (state.liveGpuMs < 0.0)
        return;
    ImGui::SameLine(0, 12);
    const bool over = state.liveGpuMs > kGpuBudgetMs;
    ImGui::TextColored(over ? kAmber : kDim, "GPU %.1f ms", state.liveGpuMs);

    const char* now = over ? "Too slow for 60 pictures a second: try a smaller size in Setup, "
                             "or a lighter preset."
                           : "";
    ExplainItem(help::WithNow(help::kGpuTime, now));
}

/// That the live web preview is on, and whether browsers show all of the scene.
void DrawWebPreviewReadout(const std::vector<std::string>& refusals)
{
    if (refusals.empty())
    {
        ImGui::TextColored(kDim, "Web preview on");
        ExplainItemWithOption(help::kWebPreview);
        return;
    }

    ImGui::TextColored(kAmber, "Web preview: some nodes not drawn");

    if (!ImGui::IsItemHovered())
        return;

    std::string reasons;
    for (const auto& refusal : refusals)
        reasons += (reasons.empty() ? "" : "\n") + refusal;

    ExplainItem(help::WithNow(help::kWebPreview, reasons));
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
    ExplainItemWithOption(help::kAudioLevel);
    ImGui::SameLine();
    LevelMeter(stats.audioLevel * 2.f, 70.f, 5.f);
    ExplainItemWithOption(help::kAudioLevel);
    ImGui::SameLine(0, kReadoutGap);
    if (stats.warmTotal > 0 && stats.warmDone < stats.warmTotal)
    {
        ImGui::TextColored(kAmber, "Preparing presets %d/%d", stats.warmDone, stats.warmTotal);
        ExplainItemWithOption(help::kPreWarm);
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
        ExplainItemWithOption(help::kUnsaved);
    }
}

/// Tells someone new about help, until they've opened it once.
void DrawHelpReminder(const Settings& settings)
{
    if (settings.knowsHelp)
        return;

    ImGui::SameLine(0, kReadoutGap);
    ImGui::TextColored(kAccent, "Hold Option and point at anything to see what it does");
    ExplainItemWithOption(help::kHelpReminder);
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

    ExplainItem(panes.focus ? help::kShowPanels : help::kFocus);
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
    ExplainPane(help::kStatusPane);
    const auto stats = state.engine->GetStats();

    if (state.frameIntervalsMs != nullptr && !state.frameIntervalsMs->empty())
    {
        std::vector<float> values(state.frameIntervalsMs->begin(), state.frameIntervalsMs->end());
        const float worst = *std::max_element(values.begin(), values.end());
        char overlay[96];
        std::snprintf(overlay, sizeof(overlay), "frame interval: last %.1f ms, worst %.1f ms", values.back(), worst);
        ImGui::PlotLines("##frames", values.data(), static_cast<int>(values.size()), 0, overlay, 0.f, 50.f, ImVec2(-1, 60));
        ExplainItemWithOption(help::kFrameGraph);
    }
    ImGui::Text("Frames over 25 ms: %lld", state.slowFrames);
    ExplainItemWithOption(help::kSlowFrames);
    ImGui::SameLine(0, 24);
    ImGui::Text("Held (no new frame): %lld of %lld (%lld waiting for a scene)", stats.heldTicks, stats.ticks, stats.heldWaitingTicks);
    ExplainItemWithOption(help::kHeldFrames);
    if (stats.warmTotal > 0)
    {
        ImGui::Text("Pre-warm: %d / %d presets", stats.warmDone, stats.warmTotal);
        ExplainItemWithOption(help::kPreWarm);
    }

    for (size_t lane = 0; lane < stats.laneQueue.size(); ++lane)
    {
        ImGui::TextColored(kDim, "Lane %zu: %zu queued, live render %.1f ms CPU / %.1f ms GPU",
                           lane, stats.laneQueue[lane], stats.laneRenderMs[lane],
                           stats.laneGpuMs[lane]);
        ExplainItemWithOption(help::kLane);
    }

    if (state.thumbnails != nullptr)
    {
        ImGui::TextColored(kDim, "Preview instances: %d", state.thumbnails->LiveInstances());
        ExplainItemWithOption(help::kPreviewInstances);
    }

    ImGui::End();
}

void Shell::DrawMessages(const ShellState& state)
{
    const bool focusRequested = m_showMessagesTab > 0 && --m_showMessagesTab == 0;

    if (focusRequested)
        ImGui::SetNextWindowFocus();

    MessageLog* log = state.messages;
    const std::string title = log != nullptr ? log->TabTitle() : kMessages;
    const bool onScreen = ImGui::Begin(title.c_str());
    ExplainPane(help::kMessagesPane);

    if (state.issues != nullptr)
    {
        for (const auto& issue : *state.issues)
        {
            const bool isError = issue.severity == model::Issue::Severity::Error;
            ImGui::TextColored(isError ? kRed : kAmber, "%s %s", issue.path.c_str(),
                               issue.message.c_str());
        }
    }

    if (log != nullptr)
    {
        for (const auto& message : log->All())
            ImGui::TextWrapped("%s", message.c_str());

        // In the first frames a new layout has every tab in front for a moment.
        const bool layoutSettled = ImGui::GetFrameCount() > kLayoutSettlesByFrame;

        if (onScreen && layoutSettled)
            log->MarkRead();
    }

    ImGui::End();
}

void Shell::ShowMessagesTab(const ShellState& state, AppActions& actions)
{
    PaneLayout& panes = state.settings->panes;

    if (panes.IsCollapsed(PaneArea::Bottom))
    {
        panes.Toggle(PaneArea::Bottom);
        actions.SettingsChanged();
    }

    m_showMessagesTab = 2; // after the area is back and docked
}

/// The newest message, for a few seconds, in the room left before the Focus button.
void Shell::DrawNewestMessage(const ShellState& state, AppActions& actions, float room)
{
    if (state.messages == nullptr)
        return;

    // A file panel holds one frame for as long as it's open; that isn't time the message was seen.
    const float seen = std::min(ImGui::GetIO().DeltaTime, kLongestSeenFrame);
    state.messages->AdvanceTime(seen);
    const std::string* newest = state.messages->RecentMessage();

    if (newest == nullptr || room < kNarrowestMessage)
        return;

    ImGui::SameLine(0.f, kReadoutGap);
    const std::string shown = ShortenMessage(*newest, room);

    if (ImGui::SmallButton((shown + "###newest-message").c_str()))
        ShowMessagesTab(state, actions);

    ExplainItem(help::WithNow(help::kNewestMessage, *newest));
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
            DrawHelpReminder(*state.settings);

            const float taken = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
            const float room = ImGui::GetWindowWidth() - taken - kFocusRoom - kReadoutGap;
            DrawNewestMessage(state, actions, room);
            DrawFocusButton(state.settings->panes, actions);
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace gv::app
