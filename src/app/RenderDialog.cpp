// File > Render Video…'s modal dialog: the render's presets and choices, then its progress and
// Cancel, then how it went with Reveal in Finder (see RenderDialog.hpp).

#include "app/RenderDialog.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/RenderHelp.hpp"
#include "app/RenderPresets.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "common/FitRect.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <utility>

namespace gv::app {

namespace {

constexpr const char* kPopup = "Render Video";
constexpr float kFrameWidth = 360.f; //!< The rendered frame's width in the dialog (portrait: its height).
constexpr float kButtonWidth = 110.f;
constexpr float kRevealButtonWidth = 150.f;

/// One choice of a row of radio buttons.
template<typename T>
struct Option {
    T value;
    HelpText help; //!< Its name is the button's label.
};

/// Picks one of `options` (a radio button each, side by side), then shows `label`. True when it
/// changes.
template<typename T>
auto ChooseOne(const char* label, T& value, std::initializer_list<Option<T>> options) -> bool
{
    bool changed = false;
    ImGui::PushID(label);

    for (const Option<T>& option : options)
    {
        const std::string name(option.help.name);
        const bool clicked = ImGui::RadioButton(name.c_str(), value == option.value);
        ExplainItem(option.help);
        ImGui::SameLine();

        if (clicked && value != option.value)
        {
            value = option.value;
            changed = true;
        }
    }

    ImGui::TextColored(kDim, "%s", label);
    ImGui::PopID();
    return changed;
}

/// Explains a preset's button: the size and frame rate it sets.
void ExplainPreset(const RenderPreset& preset)
{
    const std::string what = "Sets the show's picture and the video to " +
                             std::to_string(preset.width) + " x " + std::to_string(preset.height) +
                             ", at " + std::to_string(preset.fps) + " frames a second.";
    ExplainItem({.name = preset.name, .what = what});
}

/// Reveal in Finder, for the video just saved; the next button goes beside it.
void DrawRevealButton(const std::filesystem::path& file)
{
    if (ImGui::Button("Reveal in Finder", ImVec2(kRevealButtonWidth, 0)))
        RevealInFinder(file);

    ExplainItem(help::kRevealVideo);
    ImGui::SameLine();
}

/// Close, or Escape. True when the window should close.
auto DrawCloseButton() -> bool
{
    const bool clicked = ImGui::Button("Close", ImVec2(kButtonWidth, 0));
    ExplainItem(help::kCloseRender);

    return clicked || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
}

} // namespace

void RenderDialog::Draw(ShellState& state, AppActions& actions)
{
    OpenWhenAsked(state);

    const bool rendering = state.render != nullptr;
    const bool justFinished = m_rendering && !rendering;
    m_rendering = rendering;

    if (justFinished)
        m_showingOutcome = true;

    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    const auto flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    const bool open = ImGui::BeginPopupModal(kPopup, nullptr, flags);

    if (!open)
        return;

    DrawPage(state, actions);
    ImGui::EndPopup();
}

void RenderDialog::OpenWhenAsked(const ShellState& state)
{
    const bool asked = state.openRenderDialogSeconds > 0.0;
    const bool rendering = state.render != nullptr;
    const bool alreadyOpen = ImGui::IsPopupOpen(kPopup);

    if (alreadyOpen || !(asked || rendering))
        return;

    if (asked)
        StartFromLastRender(state);

    ImGui::OpenPopup(kPopup);
}

void RenderDialog::StartFromLastRender(const ShellState& state)
{
    const bool loopRegion = m_choices.loopRegion;

    m_choices = RememberedChoices(state.settings->render, state.openRenderDialogSeconds);
    m_choices.loopRegion = loopRegion;
    m_presetRefusal.clear();
    m_showingOutcome = false;
}

void RenderDialog::DrawPage(const ShellState& state, AppActions& actions)
{
    if (state.render != nullptr)
    {
        DrawProgress(state, actions);
        return;
    }

    if (m_showingOutcome)
    {
        DrawOutcome(state);
        return;
    }

    DrawChoices(state, actions);
}

void RenderDialog::DrawChoices(const ShellState& state, AppActions& actions)
{
    ImGui::TextUnformatted("The Viewport, with the timeline's sound and scene cues.");
    ImGui::Spacing();

    DrawPresets(state, actions);
    DrawSize(state);
    ImGui::Spacing();

    DrawRange(state);
    DrawFormat();
    DrawLeftOutTracks(state.document->Get().timeline);
    DrawMissingFiles(state);

    ImGui::Separator();
    // Render… asks where to save; the progress shows from the next frame.
    if (ImGui::Button("Render…", ImVec2(kButtonWidth, 0)))
        actions.RenderVideo(m_choices);

    ExplainItem(help::kStartRender);
    ImGui::SameLine();

    if (DrawCloseButton())
        ImGui::CloseCurrentPopup();
}

void RenderDialog::DrawPresets(const ShellState& state, AppActions& actions)
{
    const model::Canvas& canvas = state.document->Get().canvas;

    for (const auto& preset : kRenderPresets)
    {
        const bool matches = MatchesRenderPreset(preset, canvas, m_choices.fps);
        if (ImGui::RadioButton(preset.name, matches))
            UsePreset(preset, state, actions);

        if (ImGui::IsItemHovered())
            ExplainPreset(preset);

        ImGui::SameLine();
    }
    ImGui::TextColored(kDim, "Preset");

    if (!m_presetRefusal.empty())
        ImGui::TextColored(kAmber, "%s", m_presetRefusal.c_str());
}

void RenderDialog::UsePreset(const RenderPreset& preset,
                             const ShellState& state,
                             AppActions& actions)
{
    m_presetRefusal = RenderPresetRefusal(preset, state.largestPicture);
    if (!m_presetRefusal.empty())
        return;

    m_choices.fps = preset.fps;

    const model::Canvas canvas = CanvasForPreset(preset);
    const auto& performance = state.document->Get();
    if (performance.canvas == canvas)
        return;

    auto edited = performance;
    edited.canvas = canvas;
    actions.Edit(std::move(edited), "Change Canvas Size"); // the video's size is the canvas's
}

void RenderDialog::DrawSize(const ShellState& state)
{
    const bool matchScreen = state.document->Get().canvas.matchScreen;
    const int width = state.engine->RenderWidth() & ~1; // as the render rounds it
    const int height = state.engine->RenderHeight() & ~1;

    const char* where = matchScreen ? "this screen's size (Match screen is on in Setup)"
                                    : "the show's canvas size (Setup)";
    ImGui::TextColored(kDim, "Size: %d x %d, %s.", width, height, where);
    ExplainItemWithOption(help::kVideoSize);
}

void RenderDialog::DrawFormat()
{
    ChooseOne("Frame rate", m_choices.fps, {{30, help::kFps30}, {60, help::kFps60}});

    ChooseOne("Codec", m_choices.codec,
              {{RenderCodec::H264, help::kH264}, {RenderCodec::Hevc, help::kHevc}});

    ChooseOne("Quality", m_choices.quality,
              {{RenderQuality::Good, help::kQualityGood},
               {RenderQuality::High, help::kQualityHigh},
               {RenderQuality::Best, help::kQualityBest}});
}

void RenderDialog::DrawOutcome(const ShellState& state)
{
    const RenderOutcome* outcome = state.renderOutcome;
    const bool cancelled = outcome == nullptr || outcome->cancelled;

    if (cancelled)
    {
        CloseOutcome(); // the Messages pane says it was cancelled
        return;
    }

    const std::string name = outcome->file.filename().string();
    const char* error = outcome->error.c_str();
    const bool saved = outcome->error.empty();

    if (saved)
        ImGui::TextColored(kGreen, "Saved the video \"%s\".", name.c_str());
    else
        ImGui::TextColored(kRed, "The video \"%s\" wasn't saved: %s", name.c_str(), error);

    ImGui::Separator();
    if (saved)
        DrawRevealButton(outcome->file);

    if (DrawCloseButton())
        CloseOutcome();
}

void RenderDialog::CloseOutcome()
{
    m_showingOutcome = false;
    ImGui::CloseCurrentPopup();
}

void RenderDialog::DrawRange(const ShellState& state)
{
    const auto [loopStart, loopEnd] =
        state.timeline != nullptr ? state.timeline->Loop() : std::pair<double, double>{0.0, 0.0};
    const bool hasLoop = loopEnd > loopStart;
    m_choices.loopRegion = m_choices.loopRegion && hasLoop;

    DrawRangeChoice(hasLoop);
    DrawLength(loopEnd - loopStart);
}

void RenderDialog::DrawRangeChoice(bool hasLoop)
{
    if (ImGui::RadioButton("Whole timeline", !m_choices.loopRegion))
        m_choices.loopRegion = false;

    ExplainItem(help::kWholeTimeline);
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasLoop);

    if (ImGui::RadioButton("Loop region", m_choices.loopRegion))
        m_choices.loopRegion = true;

    ImGui::EndDisabled();

    const char* now = hasLoop ? "" : "Set a loop region in the Timeline first.";
    ExplainItem(help::WithNow(help::kLoopRegion, now));
}

void RenderDialog::DrawLength(double loopSeconds)
{
    ImGui::SetNextItemWidth(120.f);

    if (m_choices.loopRegion)
    {
        ImGui::BeginDisabled();
        ImGui::InputDouble("Length (s)", &loopSeconds, 0.0, 0.0, "%.2f");
        ImGui::EndDisabled();
        ExplainItemWithOption(help::kLoopLength);
        return;
    }

    if (ImGui::InputDouble("Length (s)", &m_choices.seconds, 1.0, 10.0, "%.2f"))
        m_choices.seconds = std::max(0.1, m_choices.seconds);

    ExplainItem(help::kLength);
}

void RenderDialog::DrawProgress(const ShellState& state, AppActions& actions)
{
    const RenderProgress& progress = *state.render;
    DrawRenderedFrame(state);

    char frames[64];
    std::snprintf(frames, sizeof(frames), "Frame %lld of %lld", progress.framesDone,
                  progress.frameCount);
    ImGui::ProgressBar(progress.Fraction(), ImVec2(kFrameWidth, 0), frames);
    ImGui::TextColored(kDim, "%s", RenderTimeLeftText(progress).c_str());
    ImGui::Separator();

    const bool clicked = ImGui::Button("Cancel", ImVec2(kButtonWidth, 0));
    ExplainItem(help::kCancelRender);

    if (clicked || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        actions.CancelVideoRender();

    ImGui::SameLine();
    ImGui::TextColored(kDim, "Cancel deletes the unfinished video.");
}

/// The frame just rendered, as the Preview shows it.
void RenderDialog::DrawRenderedFrame(const ShellState& state)
{
    const bool hasPicture =
        state.preview != 0 && state.engine != nullptr && state.engine->RenderWidth() > 0;

    if (!hasPicture)
        return;

    const Rect fit = FitRect(state.engine->RenderWidth(), state.engine->RenderHeight(),
                             static_cast<int>(kFrameWidth), static_cast<int>(kFrameWidth));
    const ImVec2 size(static_cast<float>(fit.width), static_cast<float>(fit.height));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + static_cast<float>(fit.x));

    // GL textures are bottom-up: flip V.
    ImGui::Image(static_cast<ImTextureID>(state.preview), size, ImVec2(0, 1), ImVec2(1, 0));
}

void RenderDialog::DrawLeftOutTracks(const model::Timeline& timeline)
{
    const auto leftOut = TracksLeftOutOfRender(timeline);
    if (leftOut.empty())
        return;
    ImGui::Spacing();
    ImGui::TextColored(kAmber, "Left out of the video's sound:");
    for (const auto& track : leftOut)
        ImGui::BulletText("%s", track.c_str());
}

void RenderDialog::DrawMissingFiles(const ShellState& state)
{
    const int live = state.engine != nullptr ? state.engine->LiveScene() : -1;
    const int selected = state.selectedScene != nullptr ? std::max(0, *state.selectedScene) : 0;
    const auto files = FilesMissingInRender(state.document->Get(), live >= 0 ? live : selected);

    if (files.empty())
        return;

    ImGui::Spacing();
    ImGui::TextColored(kRed, "Files not found, so the video plays without them:");

    for (const auto& file : files)
        ImGui::BulletText("%s", file.c_str());
}

} // namespace gv::app
