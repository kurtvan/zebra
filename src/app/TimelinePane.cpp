// The Timeline pane's transport, ruler, track headers and clip lanes (its scene cues are in TimelineCues.cpp).

#include "app/TimelinePane.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "app/nodes/ValueSlider.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>

namespace gv::app {

namespace {

constexpr float kLaneHeight = 58.f;
constexpr int kFramesPerPeak = 128;      //!< Waveform detail: 375 peaks a second at 48 kHz.
constexpr double kUndecodedSeconds = 4.0; //!< A clip's width on screen until its file is decoded.
constexpr float kSnapPixels = 8.f;
constexpr float kEdgePixels = 6.f; //!< How near a clip's edge a drag trims it.

auto Colour(ImVec4 colour, float alpha) -> ImU32
{
    colour.w = alpha;
    return ImGui::GetColorU32(colour);
}

/// One of a track's M, S and Mix buttons, lit in `colour` while `on`. True when pressed.
auto DrawTrackToggle(const char* label, bool on, ImVec4 colour, const HelpText& help) -> bool
{
    const float width = std::max(ImGui::GetFrameHeight(), ImGui::CalcTextSize(label).x + 8.f);
    const ImU32 fill = on ? Colour(colour, 0.8f) : ImGui::GetColorU32(ImGuiCol_Button);

    ImGui::PushStyleColor(ImGuiCol_Button, fill);
    const bool pressed = ImGui::Button(label, ImVec2(width, 0.f));
    ImGui::PopStyleColor();

    ExplainItem(help);

    return pressed;
}

} // namespace

void TimelinePane::Draw(ShellState& state, AppActions& actions)
{
    m_hovered = false;
    const bool onScreen = ImGui::Begin(kTimelineWindow);
    ExplainPane(help::kTimelinePane);

    if (!onScreen || state.timeline == nullptr)
    {
        ImGui::End();
        return;
    }
    m_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    DrawToolbar(state, actions);

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = std::max(1.f, ImGui::GetContentRegionAvail().x - kHeaderWidth);
    DrawRuler(state, ImVec2(origin.x + kHeaderWidth, origin.y), width);
    DrawCues(state, actions, ImVec2(origin.x, origin.y + kRulerHeight), width);

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kRulerHeight + kCueRowHeight));
    const bool zooming = ImGui::GetIO().KeySuper && m_hovered;
    if (ImGui::BeginChild("##lanes", ImVec2(0, 0), ImGuiChildFlags_None, zooming ? ImGuiWindowFlags_NoScrollWithMouse : 0))
        DrawLanes(state, actions, ImGui::GetCursorScreenPos(), width);
    ImGui::EndChild();

    // While playing, the view pages along to keep the playhead in sight.
    const double x = m_view.ToX(state.timeline->Seconds());
    if (state.timeline->Playing() && !m_dragging && (x < 0.0 || x > width))
        m_view.start = std::max(0.0, state.timeline->Seconds() - 0.05 * width / m_view.pixelsPerSecond);
    ImGui::End();
}

void TimelinePane::HandleSpace(ShellState& state, AppActions& actions)
{
    const bool typing = ImGui::GetIO().WantTextInput;
    if (state.timeline == nullptr || typing)
        return; // text fields get their spaces
    // Owned from the next frame on: ImGui's keyboard navigation only presses a focused button with an unowned Space.
    ImGui::SetKeyOwner(ImGuiKey_Space, ImHashStr("TimelineSpace"));
    if (SpaceTogglesPlay(ImGui::IsKeyPressed(ImGuiKey_Space, false), typing))
        actions.PlayTimeline(!state.timeline->Playing());
}

void TimelinePane::DrawToolbar(ShellState& state, AppActions& actions)
{
    auto& player = *state.timeline;
    if (ImGui::Button(player.Playing() ? "Pause" : "Play", ImVec2(60.f, 0.f)))
        actions.PlayTimeline(!player.Playing());
    ExplainItem(player.Playing() ? help::kPause : help::kPlay);
    ImGui::SameLine();
    if (ImGui::Button("To start"))
        player.Seek(0.0);

    ExplainItem(help::kToStart);
    ImGui::SameLine();
    ImGui::Text("%s", FormatTime(player.Seconds(), 0.1).c_str());
    ExplainItemWithOption(help::kTime);

    ImGui::SameLine(0.f, 20.f);
    auto [loopStart, loopEnd] = player.Loop();
    bool loop = loopEnd > loopStart;
    if (ImGui::Checkbox("Loop", &loop))
        player.SetLoop(loop ? player.Seconds() : 0.0, loop ? player.Seconds() + 8.0 : 0.0);

    ExplainItem(help::kLoop);

    if (loop)
    {
        float range[2] = {static_cast<float>(loopStart), static_cast<float>(loopEnd)};
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160.f);
        if (ImGui::DragFloat2("##loop", range, 0.05f, 0.f, 36000.f, "%.2f s") && range[1] > range[0])
            player.SetLoop(range[0], range[1]);
        ExplainItem(help::kLoopRange);
    }

    ImGui::SameLine(0.f, 20.f);
    if (ImGui::Button("Add Audio..."))
    {
        const int selected = SelectedIndex(state.document->Get().timeline);
        ChooseAndAddFiles(state, actions, LaneTarget{selected >= 0 ? m_selected->track : -1, player.Seconds()});
    }
    ExplainItem(help::kAddAudio);
    ImGui::SameLine();
    if (ImGui::Button("Add Track"))
    {
        auto edited = state.document->Get();
        model::AddTrack(edited.timeline);
        actions.Edit(std::move(edited), "Add Track");
    }
    ExplainItem(help::kAddTrack);
    ImGui::SameLine();
    DrawAddCueButton(state, actions);
    HelpLine("Drop audio files here. Pinch or Cmd+scroll to zoom.");
}

void TimelinePane::DrawRuler(ShellState& state, ImVec2 min, float width)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(min.x + width, min.y + kRulerHeight);
    draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg));

    // The loop region, shaded.
    const auto [loopStart, loopEnd] = state.timeline->Loop();
    if (loopEnd > loopStart)
    {
        const float a = std::clamp(min.x + static_cast<float>(m_view.ToX(loopStart)), min.x, max.x);
        const float b = std::clamp(min.x + static_cast<float>(m_view.ToX(loopEnd)), min.x, max.x);
        draw->AddRectFilled(ImVec2(a, min.y), ImVec2(b, max.y), Colour(kAccent, 0.3f));
    }

    const double step = RulerStep(m_view.pixelsPerSecond);
    draw->PushClipRect(min, max, true);
    for (double t = std::floor(m_view.start / step) * step; m_view.ToX(t) <= width; t += step)
    {
        const float x = min.x + static_cast<float>(m_view.ToX(t));
        draw->AddLine(ImVec2(x, max.y - 8.f), ImVec2(x, max.y), ImGui::GetColorU32(kDim));
        const float half = min.x + static_cast<float>(m_view.ToX(t + step * 0.5));
        draw->AddLine(ImVec2(half, max.y - 4.f), ImVec2(half, max.y), ImGui::GetColorU32(kDim));
        draw->AddText(ImVec2(x + 3.f, min.y + 2.f), ImGui::GetColorU32(kDim), FormatTime(t, step).c_str());
    }
    const float playhead = min.x + static_cast<float>(m_view.ToX(state.timeline->Seconds()));
    draw->AddTriangleFilled(ImVec2(playhead - 5.f, min.y), ImVec2(playhead + 5.f, min.y), ImVec2(playhead, min.y + 7.f), ImGui::GetColorU32(kAmber));
    draw->AddLine(ImVec2(playhead, min.y), ImVec2(playhead, max.y), ImGui::GetColorU32(kAmber), 1.5f);
    draw->PopClipRect();

    // Click or drag to scrub.
    ImGui::SetCursorScreenPos(min);
    ImGui::InvisibleButton("##ruler", ImVec2(width, kRulerHeight));
    if (ImGui::IsItemActive())
        state.timeline->Seek(std::max(0.0, m_view.ToSeconds(ImGui::GetIO().MousePos.x - min.x)));
    if (!ImGui::IsItemActive())
        ExplainItem(help::kRuler);
}

void TimelinePane::EditTrack(ShellState& state, AppActions& actions, int index, const char* label, const char* coalesce,
                             const std::function<void(model::Track&)>& change)
{
    auto edited = state.document->Get();
    auto& track = edited.timeline.tracks[static_cast<size_t>(index)];
    const std::string key = coalesce == nullptr ? std::string{} : coalesce + track.id;
    change(track);
    actions.Edit(std::move(edited), label, key);
}

void TimelinePane::DrawTrackHeader(ShellState& state, AppActions& actions, int index, ImVec2 min)
{
    const auto& track = state.document->Get().timeline.tracks[static_cast<size_t>(index)];
    ImGui::PushID(track.id.c_str());

    ImGui::SetCursorScreenPos(ImVec2(min.x + 4.f, min.y + 3.f));
    std::string name = track.name;
    ImGui::SetNextItemWidth(kHeaderWidth - 10.f);
    const bool renamed = ImGui::InputTextWithHint("##name", track.id.c_str(), &name);

    if (renamed)
    {
        EditTrack(state, actions, index, "Rename Track", "track-name-",
                  [&](model::Track& t) { t.name = name; });
    }

    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.EndEdit();

    ExplainItemWithOption(help::kTrackName);

    ImGui::SetCursorScreenPos(ImVec2(min.x + 4.f, min.y + ImGui::GetFrameHeight() + 6.f));
    DrawTrackToggles(state, actions, index);
    DrawTrackMenu(state, actions, index, min);
    ImGui::PopID();
}

/// A right-click anywhere on the track's header opens its menu.
void TimelinePane::DrawTrackMenu(ShellState& state, AppActions& actions, int index, ImVec2 min)
{
    const ImVec2 max(min.x + kHeaderWidth, min.y + kLaneHeight);
    const bool overHeader = ImGui::IsMouseHoveringRect(min, max) && ImGui::IsWindowHovered();

    if (overHeader && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        ImGui::OpenPopup("##track-menu");

    if (!ImGui::BeginPopup("##track-menu"))
        return;

    const bool deleted = ImGui::MenuItem("Delete Track");
    ExplainItem(help::kDeleteTrack);

    if (deleted)
    {
        auto edited = state.document->Get();
        model::DeleteTrack(edited.timeline, index);
        actions.Edit(std::move(edited), "Delete Track");
    }

    ImGui::EndPopup();
}

void TimelinePane::DrawTrackToggles(ShellState& state, AppActions& actions, int index)
{
    const auto& track = state.document->Get().timeline.tracks[static_cast<size_t>(index)];
    const float left = ImGui::GetCursorScreenPos().x;

    const bool mutePressed = DrawTrackToggle("M", track.mute, kAmber, help::kMute);

    if (mutePressed)
        EditTrack(state, actions, index, track.mute ? "Unmute Track" : "Mute Track", nullptr,
                  [](model::Track& t) { t.mute = !t.mute; });

    ImGui::SameLine(0.f, 3.f);

    if (DrawTrackToggle("S", track.solo, kAmber, help::kSolo))
        EditTrack(state, actions, index, track.solo ? "Unsolo Track" : "Solo Track", nullptr,
                  [](model::Track& t) { t.solo = !t.solo; });

    ImGui::SameLine(0.f, 3.f);
    DrawMixToggle(state, actions, index);

    ImGui::SameLine(0.f, 6.f);
    const float used = ImGui::GetCursorScreenPos().x - left;
    DrawTrackVolume(state, actions, index, std::max(30.f, kHeaderWidth - 10.f - used));
}

void TimelinePane::DrawMixToggle(ShellState& state, AppActions& actions, int index)
{
    const auto& track = state.document->Get().timeline.tracks[static_cast<size_t>(index)];
    const HelpText& tip = track.inMix ? help::kInMix : help::kVisualsOnly;

    if (!DrawTrackToggle("Mix", track.inMix, kAccent, tip))
        return;

    EditTrack(state, actions, index,
              track.inMix ? "Leave Track Out of the Mix" : "Put Track in the Mix", nullptr,
              [](model::Track& t) { t.inMix = !t.inMix; });
}

void TimelinePane::DrawTrackVolume(ShellState& state, AppActions& actions, int index, float width)
{
    float volume = state.document->Get().timeline.tracks[static_cast<size_t>(index)].volume;
    ImGui::SetNextItemWidth(width);

    if (DrawValueSlider("##volume", volume, 0.f, model::kMaxTimelineGain, "vol %.2f"))
        EditTrack(state, actions, index, "Track Volume", "track-volume-",
                  [&](model::Track& t) { t.volume = volume; });

    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.EndEdit();

    ExplainItem(help::kTrackVolume);
}

void TimelinePane::DrawLanes(ShellState& state, AppActions& actions, ImVec2 min, float width)
{
    const auto& timeline = state.document->Get().timeline;
    const LaneArea lanes{min, width, static_cast<int>(timeline.tracks.size())};

    AddDroppedFiles(state, actions, lanes);

    for (int t = 0; t < lanes.tracks; ++t)
        DrawTrackHeader(state, actions, t, ImVec2(min.x, min.y + t * kLaneHeight));

    const LanePointer pointer = CoverLanesWithButton(lanes);
    const ClipHit hit = pointer.hovered ? FindClipUnderPointer(state, lanes) : ClipHit{};

    ZoomAndScrollLanes(state, lanes, pointer);

    const bool pressed = pointer.activated && ImGui::IsMouseClicked(ImGuiMouseButton_Left);

    if (pressed)
        PickUpClip(state, lanes, hit);

    DragHeldClip(state, lanes, pointer);
    DropHeldClip(state, actions, pointer);
    ShowTrimCursor(pointer, hit);
    OpenLaneMenus(state, lanes, pointer, hit);
    ShowClipTip(state, pointer, hit);

    const ClipHit selected = DeleteSelectedClipOnKey(state, actions);
    DrawLaneClips(state, lanes, selected);

    ClipMenu(state, actions);
    DrawLaneMenu(state, actions);
}

/// Where the point `at` falls on the lanes: a track (or none, below them) and a time.
auto TimelinePane::TargetAt(const LaneArea& lanes, ImVec2 at) const -> LaneTarget
{
    const float laneLeft = lanes.min.x + kHeaderWidth;
    return LaneAt(m_view, at.x - laneLeft, at.y - lanes.min.y, kLaneHeight, lanes.tracks);
}

/// Finder drops: on a lane at the drop time, or below the lanes for a new track.
void TimelinePane::AddDroppedFiles(ShellState& state, AppActions& actions, const LaneArea& lanes)
{
    const bool dropped = state.droppedFiles != nullptr && !state.droppedFiles->empty();

    if (!m_hovered || !dropped)
        return;

    auto files = std::move(*state.droppedFiles);
    state.droppedFiles->clear();

    LaneTarget target = TargetAt(lanes, ImGui::GetIO().MousePos);
    target.seconds = SnapPoint(state, target.seconds);
    AddFiles(state, actions, files, target);
}

/// One button over every lane (and the new-track row below them); clicks are hit-tested by hand.
auto TimelinePane::CoverLanesWithButton(const LaneArea& lanes) -> LanePointer
{
    const float height = kLaneHeight * static_cast<float>(lanes.tracks + 1);
    const ImGuiButtonFlags buttons =
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight;

    ImGui::SetCursorScreenPos(ImVec2(lanes.min.x + kHeaderWidth, lanes.min.y));
    ImGui::InvisibleButton("##lane-area", ImVec2(lanes.width, height), buttons);

    const bool hovered = ImGui::IsItemHovered();
    ExplainItemWithOption(help::kLanes);

    return {hovered, ImGui::IsItemActive(), ImGui::IsItemActivated(), ImGui::IsItemDeactivated()};
}

/// Which clip is under the pointer (the last drawn wins where they overlap), and which edge.
auto TimelinePane::FindClipUnderPointer(ShellState& state, const LaneArea& lanes) -> ClipHit
{
    const LaneTarget at = TargetAt(lanes, ImGui::GetIO().MousePos);
    ClipHit hit;

    if (at.track < 0)
        return hit;

    const auto& timeline = state.document->Get().timeline;
    const auto& clips = timeline.tracks[static_cast<size_t>(at.track)].clips;

    for (int c = 0; c < static_cast<int>(clips.size()); ++c)
    {
        const auto& clip = clips[static_cast<size_t>(c)];
        const bool under =
            at.seconds >= clip.start && at.seconds < clip.start + ShownSeconds(state, clip);

        if (!under)
            continue;

        const double grip = kEdgePixels / m_view.pixelsPerSecond;
        const bool trimmable = File(state, clip.path) != nullptr;
        const bool onLeft = trimmable && at.seconds < clip.start + grip;
        const bool onRight =
            trimmable && at.seconds > clip.start + ShownSeconds(state, clip) - grip;

        // Which end is held: -1 the start, 1 the end, 0 neither.
        int edge = 0;

        if (onLeft)
            edge = -1;
        else if (onRight)
            edge = 1;

        hit = {at.track, c, edge};
    }

    return hit;
}

/// Zoom (pinch or Cmd+scroll) at the pointer; scroll sideways through time.
void TimelinePane::ZoomAndScrollLanes(ShellState& state,
                                      const LaneArea& lanes,
                                      const LanePointer& pointer)
{
    const bool overPane = pointer.hovered || ImGui::IsWindowHovered();

    if (!overPane)
        return;

    const ImGuiIO& io = ImGui::GetIO();
    const double x = io.MousePos.x - (lanes.min.x + kHeaderWidth);

    if (state.pinch != 1.f)
        m_view = ZoomAt(m_view, x, state.pinch);

    if (io.KeySuper && io.MouseWheel != 0.f)
        m_view = ZoomAt(m_view, x, std::pow(1.15, io.MouseWheel));

    if (io.MouseWheelH != 0.f)
    {
        const double scrolled = io.MouseWheelH * 40.0 / m_view.pixelsPerSecond;
        m_view.start = std::max(0.0, m_view.start - scrolled);
    }
}

/// A press selects the clip under it and holds it, ready to drag.
void TimelinePane::PickUpClip(ShellState& state, const LaneArea& lanes, const ClipHit& hit)
{
    m_selected.reset();

    if (hit.clip < 0)
        return;

    const auto& timeline = state.document->Get().timeline;
    const auto& clip =
        timeline.tracks[static_cast<size_t>(hit.track)].clips[static_cast<size_t>(hit.clip)];
    const float x = ImGui::GetIO().MousePos.x - (lanes.min.x + kHeaderWidth);

    m_selected = ClipRef{hit.track, clip};
    m_dragging = m_selected;
    m_dragIndex = hit.clip;
    m_edge = hit.edge;
    m_grab = m_view.ToSeconds(x) - clip.start;
    m_dragTo = LaneTarget{hit.track, clip.start};
    m_preview = clip;
    m_dragMoved = false;
}

/// Moves or trims the preview of the held clip to follow the pointer.
void TimelinePane::DragHeldClip(ShellState& state,
                                const LaneArea& lanes,
                                const LanePointer& pointer)
{
    const bool dragging =
        m_dragging && pointer.active && ImGui::IsMouseDragging(ImGuiMouseButton_Left);

    if (!dragging)
        return;

    const ImGuiIO& io = ImGui::GetIO();
    LaneTarget to = TargetAt(lanes, io.MousePos);
    const int under = to.track < 0 ? lanes.tracks - 1 : to.track; // no new tracks by dragging
    to.track = m_edge != 0 ? m_dragging->track : under;

    const auto edges = SnapEdges(state, m_dragging->track, m_dragIndex);
    const double tolerance = io.KeySuper ? 0.0 : kSnapPixels / m_view.pixelsPerSecond;
    m_preview = m_dragging->clip;

    if (m_edge == 0)
    {
        m_preview.start = SnapClipStart(std::max(0.0, to.seconds - m_grab),
                                        ShownSeconds(state, m_preview), edges, 0.0, tolerance);
    }
    else if (const FileInfo* file = File(state, m_preview.path); file != nullptr)
    {
        const double edge = SnapClipStart(to.seconds, 0.0, edges, 0.0, tolerance);
        m_preview = TrimEdgeTo(m_preview, file->seconds, m_edge < 0, edge);
    }

    m_dragTo = to;
    m_dragMoved = true;
}

/// Letting go of the held clip edits the show, if it ended up anywhere else.
void TimelinePane::DropHeldClip(ShellState& state, AppActions& actions, const LanePointer& pointer)
{
    if (!m_dragging || !pointer.released)
        return;

    const bool changed =
        m_dragMoved && (m_dragTo.track != m_dragging->track || !(m_preview == m_dragging->clip));

    if (changed)
        CommitDraggedClip(state, actions);

    m_dragging.reset();
}

/// The dragged clip's move or trim, as one edit.
void TimelinePane::CommitDraggedClip(ShellState& state, AppActions& actions)
{
    auto edited = state.document->Get();
    const int track = m_dragging->track;
    bool done = false;

    if (m_edge == 0)
    {
        done = model::MoveClip(edited.timeline, track, m_dragIndex, m_preview.start,
                               m_dragTo.track) >= 0;
    }
    else
    {
        done = model::TrimClip(edited.timeline, track, m_dragIndex, m_preview.trimIn,
                               m_preview.trimOut) &&
               model::MoveClip(edited.timeline, track, m_dragIndex, m_preview.start) >= 0;
    }

    if (!done)
        return;

    m_selected = ClipRef{m_dragTo.track, m_preview};
    actions.Edit(std::move(edited), m_edge == 0 ? "Move Clip" : "Trim Clip");
}

/// The sideways arrows over an edge that can be trimmed, and while trimming one.
void TimelinePane::ShowTrimCursor(const LanePointer& pointer, const ClipHit& hit) const
{
    const bool overEdge = pointer.hovered && hit.edge != 0 && !m_dragging;
    const bool trimming = m_dragging && m_edge != 0;

    if (overEdge || trimming)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
}

/// A right-click opens the menu of the clip under it, or of the blank spot.
void TimelinePane::OpenLaneMenus(ShellState& state,
                                 const LaneArea& lanes,
                                 const LanePointer& pointer,
                                 const ClipHit& hit)
{
    const bool rightClicked = pointer.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right);

    if (!rightClicked)
        return;

    if (hit.clip < 0)
    {
        m_laneMenu = TargetAt(lanes, ImGui::GetIO().MousePos);
        m_laneMenu.seconds = SnapPoint(state, m_laneMenu.seconds);
        ImGui::OpenPopup("##lane-menu");
        return;
    }

    const auto& timeline = state.document->Get().timeline;
    m_selected = ClipRef{
        hit.track,
        timeline.tracks[static_cast<size_t>(hit.track)].clips[static_cast<size_t>(hit.clip)]};
    m_menuClip = m_selected;
    ImGui::OpenPopup("##clip-menu");
}

/// What the clip under the pointer is, or why it can't be played.
void TimelinePane::ShowClipTip(ShellState& state, const LanePointer& pointer, const ClipHit& hit)
{
    const bool overClip = pointer.hovered && hit.clip >= 0 && !pointer.active;

    if (!overClip)
        return;

    const auto& timeline = state.document->Get().timeline;
    const auto& clip =
        timeline.tracks[static_cast<size_t>(hit.track)].clips[static_cast<size_t>(hit.clip)];
    const bool failed = state.clips != nullptr &&
                        state.clips->StateOf(clip.path) == io::AudioClipCache::State::Failed;

    if (failed)
    {
        ShowTip("%s\n%s", clip.path.filename().string().c_str(),
                state.clips->Error(clip.path).c_str());
        return;
    }

    ShowTip("%s\nDrag to move, or drag an edge to trim (hold Cmd not to "
            "snap).\nRight-click for gain.",
            clip.path.string().c_str());
}

/// Delete or Backspace removes the selected clip. Returns where the selection was before that.
auto TimelinePane::DeleteSelectedClipOnKey(ShellState& state, AppActions& actions) -> ClipHit
{
    const auto& timeline = state.document->Get().timeline;
    const int selected = SelectedIndex(timeline);
    const ClipHit slot{selected >= 0 ? m_selected->track : -1, selected};

    const bool takesKeys = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
                           !ImGui::GetIO().WantTextInput;
    const bool deleteKey = selected >= 0 && takesKeys &&
                           (ImGui::IsKeyPressed(ImGuiKey_Delete, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_Backspace, false));

    if (!deleteKey)
        return slot;

    auto edited = state.document->Get();
    model::DeleteClip(edited.timeline, m_selected->track, selected);
    m_selected.reset();
    actions.Edit(std::move(edited), "Delete Clip");

    return slot;
}

/// The lanes, their clips, the dragged clip, the drop hint and the playhead.
void TimelinePane::DrawLaneClips(ShellState& state, const LaneArea& lanes, const ClipHit& selected)
{
    const float laneLeft = lanes.min.x + kHeaderWidth;
    const float laneRight = laneLeft + lanes.width;
    const float height = kLaneHeight * static_cast<float>(lanes.tracks + 1);
    const ImVec2 corner(laneRight, lanes.min.y + height);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(ImVec2(laneLeft, lanes.min.y), corner, true);

    for (int t = 0; t < lanes.tracks; ++t)
        DrawLane(state, lanes, t, selected);

    if (m_dragging && m_dragMoved)
    {
        const float top = lanes.min.y + m_dragTo.track * kLaneHeight;
        DrawClip(state, m_preview, ImVec2(laneLeft, top), laneLeft, laneRight, true);
    }

    DrawDropHint(lanes);

    const float playhead = laneLeft + static_cast<float>(m_view.ToX(state.timeline->Seconds()));
    draw->AddLine(ImVec2(playhead, lanes.min.y), ImVec2(playhead, lanes.min.y + height),
                  ImGui::GetColorU32(kAmber), 1.5f);
    draw->PopClipRect();
}

/// Track `track`'s lane and clips, all but the one being dragged.
void TimelinePane::DrawLane(ShellState& state,
                            const LaneArea& lanes,
                            int track,
                            const ClipHit& selected)
{
    const float laneLeft = lanes.min.x + kHeaderWidth;
    const float laneRight = laneLeft + lanes.width;
    const float top = lanes.min.y + track * kLaneHeight;
    const auto& timeline = state.document->Get().timeline;

    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(laneLeft, top), ImVec2(laneRight, top + kLaneHeight - 1.f),
        ImGui::GetColorU32(track % 2 == 0 ? ImGuiCol_FrameBg : ImGuiCol_ChildBg));

    const auto& clips = timeline.tracks[static_cast<size_t>(track)].clips;

    for (int c = 0; c < static_cast<int>(clips.size()); ++c)
    {
        const bool dragged =
            m_dragging && m_dragMoved && track == m_dragging->track && c == m_dragIndex;

        if (dragged)
            continue; // drawn where it's going

        const bool isSelected = track == selected.track && c == selected.clip;
        DrawClip(state, clips[static_cast<size_t>(c)], ImVec2(laneLeft, top), laneLeft, laneRight,
                 isSelected);
    }

    if (!timeline.tracks[static_cast<size_t>(track)].inMix)
        DimVisualsOnlyLane(ImVec2(laneLeft, top), laneRight);
}

/// Below the lanes: where a dropped file would start a new track.
void TimelinePane::DrawDropHint(const LaneArea& lanes) const
{
    const float laneLeft = lanes.min.x + kHeaderWidth;
    const float height = kLaneHeight * static_cast<float>(lanes.tracks + 1);
    const ImVec2 corner(laneLeft + lanes.width, lanes.min.y + height);
    const bool empty = lanes.tracks == 0;
    const bool belowLanes = m_hovered && TargetAt(lanes, ImGui::GetIO().MousePos).track < 0 &&
                            ImGui::IsMouseHoveringRect(ImVec2(laneLeft, lanes.min.y), corner);

    if (!empty && !belowLanes)
        return;

    const ImVec2 at(laneLeft + 8.f, lanes.min.y + lanes.tracks * kLaneHeight + 8.f);
    ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(kDim),
                                        empty ? "Drop audio files here to start a track."
                                              : "Drop here for a new track.");
}

/// The menu of a right-click on an empty part of a lane.
void TimelinePane::DrawLaneMenu(ShellState& state, AppActions& actions)
{
    if (!ImGui::BeginPopup("##lane-menu"))
        return;

    const bool onNewTrack = m_laneMenu.track < 0;
    const char* label = onNewTrack ? "Add Audio File on a New Track..." : "Add Audio File...";

    if (ImGui::MenuItem(label))
        ChooseAndAddFiles(state, actions, m_laneMenu);

    ExplainItem(help::kAddFileHere);
    ImGui::EndPopup();
}

void TimelinePane::DimVisualsOnlyLane(ImVec2 min, float laneRight)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec4 shade = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    shade.w = 0.5f;
    draw->AddRectFilled(min, ImVec2(laneRight, min.y + kLaneHeight - 1.f), ImGui::GetColorU32(shade));
    const char* label = "Visuals only: not in the mix";
    const float width = ImGui::CalcTextSize(label).x;
    draw->AddText(ImVec2(laneRight - width - 8.f, min.y + kLaneHeight - ImGui::GetTextLineHeight() - 4.f), ImGui::GetColorU32(kDim), label);
}

void TimelinePane::DrawClip(ShellState& state, const model::Clip& clip, ImVec2 min, float laneLeft, float laneRight, bool selected)
{
    const float x0 = min.x + static_cast<float>(m_view.ToX(clip.start));
    const float x1 = x0 + static_cast<float>(ShownSeconds(state, clip) * m_view.pixelsPerSecond);
    if (x1 < laneLeft || x0 > laneRight)
        return;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 a(x0, min.y + 2.f);
    const ImVec2 b(std::max(x0 + 2.f, x1), min.y + kLaneHeight - 3.f);
    const bool failed = clip.missing || (state.clips != nullptr && state.clips->StateOf(clip.path) == io::AudioClipCache::State::Failed);
    draw->AddRectFilled(a, b, Colour(failed ? kRed : kAccent, selected ? 0.45f : 0.25f), 3.f);
    draw->AddRect(a, b, Colour(failed ? kRed : kAccent, selected ? 1.f : 0.6f), 3.f, 0, selected ? 2.f : 1.f);

    // The waveform: each pixel column's loudest peak, scaled by the clip's gain.
    if (const FileInfo* file = File(state, clip.path); file != nullptr && !file->peaks.empty())
    {
        const double peaksPerSecond = static_cast<double>(file->peaks.size()) / std::max(1e-6, file->seconds);
        const double peaksPerPixel = peaksPerSecond / m_view.pixelsPerSecond;
        const float middle = (a.y + b.y) * 0.5f;
        const float half = (b.y - a.y) * 0.5f - 2.f;
        const ImU32 colour = Colour(kAccent, 0.9f);
        for (float x = std::max(x0, laneLeft); x < std::min(x1, laneRight); x += 1.f)
        {
            const double from = (clip.trimIn + (x - x0) / m_view.pixelsPerSecond) * peaksPerSecond;
            const float peak = std::min(1.f, PeakBetween(file->peaks, from, from + std::max(1.0, peaksPerPixel)) * clip.gain);
            draw->AddLine(ImVec2(x, middle - peak * half), ImVec2(x, middle + peak * half + 1.f), colour);
        }
    }
    const char* status = clip.missing ? "  (missing)" : (File(state, clip.path) == nullptr && !failed ? "  (decoding)" : "");
    const std::string label = clip.path.filename().string() + status;
    draw->PushClipRect(a, b, true);
    draw->AddText(ImVec2(a.x + 4.f, a.y + 1.f), ImGui::GetColorU32(ImGuiCol_Text), label.c_str());
    draw->PopClipRect();
}

void TimelinePane::ClipMenu(ShellState& state, AppActions& actions)
{
    if (!ImGui::BeginPopup("##clip-menu"))
        return;

    const int index = FindMenuClip(state.document->Get().timeline);

    if (index < 0)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    // Copied first: an edit replaces the show.
    const int track = m_menuClip->track;
    DrawClipGain(state, actions, index);

    const bool deleted = ImGui::MenuItem("Delete Clip");
    ExplainItem(help::kDeleteClip);

    if (deleted)
    {
        auto edited = state.document->Get();
        model::DeleteClip(edited.timeline, track, index);
        m_selected.reset();
        actions.Edit(std::move(edited), "Delete Clip");
    }

    ImGui::EndPopup();
}

auto TimelinePane::FindMenuClip(const model::Timeline& timeline) const -> int
{
    const int trackCount = static_cast<int>(timeline.tracks.size());
    const bool hasTrack = m_menuClip && m_menuClip->track >= 0 && m_menuClip->track < trackCount;

    if (!hasTrack)
        return -1;

    const auto& clips = timeline.tracks[static_cast<size_t>(m_menuClip->track)].clips;
    const auto found = std::find(clips.begin(), clips.end(), m_menuClip->clip);

    if (found == clips.end())
        return -1;

    return static_cast<int>(found - clips.begin());
}

void TimelinePane::DrawClipGain(ShellState& state, AppActions& actions, int index)
{
    const int track = m_menuClip->track;
    float gain = m_menuClip->clip.gain;
    ImGui::SetNextItemWidth(180.f);

    if (DrawValueSlider("Gain", gain, 0.f, model::kMaxTimelineGain, "%.2fx"))
    {
        auto edited = state.document->Get();
        auto& clips = edited.timeline.tracks[static_cast<size_t>(track)].clips;
        clips[static_cast<size_t>(index)].gain = gain;
        m_menuClip->clip.gain = gain;

        if (m_selected && m_selected->track == track)
            m_selected->clip.gain = gain;

        actions.Edit(std::move(edited), "Clip Gain", "clip-gain");
    }

    if (ImGui::IsItemDeactivatedAfterEdit())
        actions.EndEdit();

    ExplainItem(help::kClipGain);
}

void TimelinePane::AddFiles(ShellState& state, AppActions& actions, const std::vector<std::filesystem::path>& files, LaneTarget target)
{
    auto edited = state.document->Get();
    auto& timeline = edited.timeline;
    int lane = target.track;
    int added = 0;
    for (const auto& file : files)
    {
        if (!IsTimelineAudio(file))
            continue;
        if (lane < 0 || lane >= static_cast<int>(timeline.tracks.size()))
            lane = model::AddTrack(timeline, file.stem().string());
        model::AddClip(timeline, lane, file, target.seconds);
        lane++; // several files (stems): one per lane, starting together
        added++;
    }
    if (added > 0)
        actions.Edit(std::move(edited), added == 1 ? "Add Clip" : "Add Clips");
    else if (state.messages != nullptr)
        state.messages->Add("The Timeline takes audio files: WAV, AIFF, MP3, M4A, AAC or FLAC.");
}

void TimelinePane::ChooseAndAddFiles(ShellState& state, AppActions& actions, LaneTarget target)
{
    const auto files = ChooseFiles("Add Audio", kTimelineAudioExtensions);
    if (!files.empty())
        AddFiles(state, actions, files, target);
}

auto TimelinePane::SnapEdges(ShellState& state, int skipTrack, int skipClip) -> std::vector<double>
{
    std::vector<double> edges{state.timeline->Seconds()};
    const auto& tracks = state.document->Get().timeline.tracks;
    for (int t = 0; t < static_cast<int>(tracks.size()); ++t)
    {
        const auto& clips = tracks[static_cast<size_t>(t)].clips;
        for (int c = 0; c < static_cast<int>(clips.size()); ++c)
        {
            if (t == skipTrack && c == skipClip)
                continue;
            edges.push_back(clips[static_cast<size_t>(c)].start);
            edges.push_back(clips[static_cast<size_t>(c)].start + ShownSeconds(state, clips[static_cast<size_t>(c)]));
        }
    }
    return edges;
}

auto TimelinePane::SnapPoint(ShellState& state, double seconds) -> double
{
    if (ImGui::GetIO().KeySuper)
        return seconds;
    return SnapClipStart(seconds, 0.0, SnapEdges(state), 0.0, kSnapPixels / m_view.pixelsPerSecond);
}

auto TimelinePane::File(ShellState& state, const std::filesystem::path& path) -> const FileInfo*
{
    if (const auto it = m_files.find(path); it != m_files.end())
        return &it->second;
    if (state.clips == nullptr)
        return nullptr;
    const auto audio = state.clips->Audio(path);
    if (audio.empty())
        return nullptr;
    FileInfo& info = m_files[path];
    info.peaks = BuildPeaks(audio, kFramesPerPeak);
    info.seconds = static_cast<double>(audio.size() / 2) / state.clips->SampleRate();
    return &info;
}

auto TimelinePane::ShownSeconds(ShellState& state, const model::Clip& clip) -> double
{
    const FileInfo* file = File(state, clip.path);
    return file != nullptr ? std::max(0.05, ClipSeconds(clip, file->seconds)) : kUndecodedSeconds;
}

auto TimelinePane::SelectedIndex(const model::Timeline& timeline) -> int
{
    if (!m_selected || m_selected->track < 0 || m_selected->track >= static_cast<int>(timeline.tracks.size()))
    {
        m_selected.reset();
        return -1;
    }
    const auto& clips = timeline.tracks[static_cast<size_t>(m_selected->track)].clips;
    const auto found = std::find(clips.begin(), clips.end(), m_selected->clip);
    if (found == clips.end())
    {
        m_selected.reset();
        return -1;
    }
    return static_cast<int>(found - clips.begin());
}

} // namespace gv::app
