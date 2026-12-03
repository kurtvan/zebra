// File > Render Video…'s modal dialog: the render's choices, then its progress and Cancel (see RenderDialog.hpp).

#include "app/RenderDialog.hpp"

#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "common/FitRect.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace gv::app {

namespace {

constexpr const char* kPopup = "Render Video";
constexpr float kFrameWidth = 360.f; //!< The rendered frame's width in the dialog (portrait: its height).
constexpr float kButtonWidth = 110.f;

/// Picks one of `options` (a radio button each, side by side), then shows `label`. True when it changes.
template <typename T>
auto ChooseOne(const char* label, T& value, std::initializer_list<std::pair<T, const char*>> options) -> bool
{
    bool changed = false;
    ImGui::PushID(label);
    for (const auto& [option, name] : options)
    {
        if (ImGui::RadioButton(name, value == option) && value != option)
        {
            value = option;
            changed = true;
        }
        ImGui::SameLine();
    }
    ImGui::TextColored(kDim, "%s", label);
    ImGui::PopID();
    return changed;
}

} // namespace

void RenderDialog::Draw(ShellState& state, AppActions& actions)
{
    if (state.openRenderDialogSeconds > 0.0 && !ImGui::IsPopupOpen(kPopup))
        m_choices.seconds = state.openRenderDialogSeconds;
    const bool rendering = state.render != nullptr;
    if ((state.openRenderDialogSeconds > 0.0 || rendering) && !ImGui::IsPopupOpen(kPopup))
        ImGui::OpenPopup(kPopup);
    const bool finished = m_rendering && !rendering;
    m_rendering = rendering;

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    if (finished)
        ImGui::CloseCurrentPopup(); // the Messages pane says how it went
    else if (rendering)
        DrawProgress(state, actions);
    else
        DrawChoices(state, actions);
    ImGui::EndPopup();
}

void RenderDialog::DrawChoices(const ShellState& state, AppActions& actions)
{
    ImGui::TextUnformatted("The Viewport at the canvas size, with the timeline's sound and scene cues.");
    ImGui::Spacing();
    DrawRange(state);
    ChooseOne("Frame rate", m_choices.fps, {{30, "30 fps"}, {60, "60 fps"}});
    ChooseOne("Codec", m_choices.codec, {{RenderCodec::H264, "H.264"}, {RenderCodec::Hevc, "HEVC"}});
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("H.264 plays everywhere. HEVC makes smaller files at the same quality.");
    ChooseOne("Quality", m_choices.quality, {{RenderQuality::Good, "Good"}, {RenderQuality::High, "High"}, {RenderQuality::Best, "Best"}});
    DrawLeftOutTracks(state.document->Get().timeline);

    ImGui::Separator();
    if (ImGui::Button("Render…", ImVec2(kButtonWidth, 0)))
        actions.RenderVideo(m_choices); // asks where to save; the dialog shows the progress from the next frame
    ImGui::SameLine();
    if (ImGui::Button("Close", ImVec2(kButtonWidth, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        ImGui::CloseCurrentPopup();
}

void RenderDialog::DrawRange(const ShellState& state)
{
    const auto [loopStart, loopEnd] = state.timeline != nullptr ? state.timeline->Loop() : std::pair<double, double>{0.0, 0.0};
    const bool hasLoop = loopEnd > loopStart;
    m_choices.loopRegion = m_choices.loopRegion && hasLoop;
    if (ImGui::RadioButton("Whole timeline", !m_choices.loopRegion))
        m_choices.loopRegion = false;
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasLoop);
    if (ImGui::RadioButton("Loop region", m_choices.loopRegion))
        m_choices.loopRegion = true;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !hasLoop)
        ImGui::SetTooltip("Set a loop region in the Timeline first.");

    ImGui::SetNextItemWidth(120.f);
    if (m_choices.loopRegion)
    {
        double seconds = loopEnd - loopStart;
        ImGui::BeginDisabled();
        ImGui::InputDouble("Length (s)", &seconds, 0.0, 0.0, "%.2f");
        ImGui::EndDisabled();
        return;
    }
    if (ImGui::InputDouble("Length (s)", &m_choices.seconds, 1.0, 10.0, "%.2f"))
        m_choices.seconds = std::max(0.1, m_choices.seconds);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("From the timeline's start. Past the end of the audio, the video is silent.");
}

void RenderDialog::DrawProgress(const ShellState& state, AppActions& actions)
{
    const RenderProgress& progress = *state.render;
    if (state.preview != 0 && state.engine != nullptr && state.engine->RenderWidth() > 0)
    {
        // The frame just rendered, as the Preview shows it (GL textures are bottom-up: flip V).
        const Rect fit = FitRect(state.engine->RenderWidth(), state.engine->RenderHeight(), static_cast<int>(kFrameWidth), static_cast<int>(kFrameWidth));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + static_cast<float>(fit.x));
        ImGui::Image(static_cast<ImTextureID>(state.preview), ImVec2(static_cast<float>(fit.width), static_cast<float>(fit.height)), ImVec2(0, 1), ImVec2(1, 0));
    }
    char frames[64];
    std::snprintf(frames, sizeof(frames), "Frame %lld of %lld", progress.framesDone, progress.frameCount);
    ImGui::ProgressBar(progress.Fraction(), ImVec2(kFrameWidth, 0), frames);
    ImGui::TextColored(kDim, "%s", RenderTimeLeftText(progress).c_str());
    ImGui::Separator();
    if (ImGui::Button("Cancel", ImVec2(kButtonWidth, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        actions.CancelVideoRender();
    ImGui::SameLine();
    ImGui::TextColored(kDim, "Cancel deletes the unfinished video.");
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

} // namespace gv::app
