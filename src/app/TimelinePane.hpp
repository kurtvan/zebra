#pragma once

// The Timeline pane: where the show's audio tracks and scene cues are arranged and played. Drawn by the Shell;
// its arithmetic lives in TimelineView.hpp, its scene cues in TimelineCues.cpp.

#include "app/TimelineView.hpp"
#include "model/Timeline.hpp"

#include <imgui.h>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace gv::app {

class AppActions;
struct ShellState;

inline constexpr const char* kTimelineWindow = "Timeline";

/// The Timeline pane: the transport, a time ruler to scrub, a row of scene cues, and a lane per track with its
/// clips' waveforms. Audio files dropped on it become clips; clips and cues move by dragging (snapping unless Cmd
/// is held), and their right-click menus change or delete them. Every edit goes through the model's timeline
/// functions.
class TimelinePane
{
public:
    void Draw(ShellState& state, AppActions& actions);

    /// Space plays and pauses the timeline from anywhere in the app, unless a text field takes the keys. Call
    /// once a frame, whether or not the pane is shown. It owns Space then, so keyboard navigation doesn't also
    /// press the focused button.
    static void HandleSpace(ShellState& state, AppActions& actions);

    /// The pointer was over the pane last frame, so files dropped now are the pane's (the Shell leaves them).
    auto Hovered() const -> bool
    {
        return m_hovered;
    }

private:
    /// A clip, found again by its track and contents: indices change as clips move, contents only when edited.
    /// (Two identical clips on one track, exactly on top of each other, are interchangeable anyway.)
    struct ClipRef
    {
        int track{-1};
        model::Clip clip;
    };
    /// A decoded file's waveform and length.
    struct FileInfo
    {
        std::vector<float> peaks;
        double seconds{0.0};
    };

    /// Where the lanes are: `min` is the top left of the track headers, the lanes `width` wide.
    struct LaneArea {
        ImVec2 min;
        float width{0.f};
        int tracks{0};
    };
    /// What the mouse is doing with the lanes' button this frame.
    struct LanePointer {
        bool hovered{false};
        bool active{false};
        bool activated{false};
        bool released{false};
    };
    /// A clip by its place this frame, or -1s for none.
    struct ClipHit {
        int track{-1};
        int clip{-1};
        int edge{0}; //!< -1, 1: on its left or right edge.
    };

    static constexpr float kHeaderWidth = 170.f; //!< The track names and controls, left of the lanes.
    static constexpr float kRulerHeight = 22.f;
    static constexpr float kCueRowHeight = 20.f; //!< The scene cues, under the ruler.

    void DrawToolbar(ShellState& state, AppActions& actions);
    // --- Scene cues (TimelineCues.cpp) ---
    /// The toolbar's button that cues the selected scene at the playhead.
    void DrawAddCueButton(ShellState& state, AppActions& actions);
    /// The row of cue markers whose top left (of its header) is `min`, the lanes `width` wide.
    void DrawCues(ShellState& state, AppActions& actions, ImVec2 min, float width);
    /// Picks up, drags and drops cue markers (`hit`: the one under the pointer), and seeks from a blank spot.
    void DragCue(ShellState& state, AppActions& actions, int hit, double seconds);
    /// A scene dragged from the Scenes list and dropped on the ruler or the cue row is cued there.
    void AcceptSceneDrop(ShellState& state, AppActions& actions, ImVec2 rowMin, ImVec2 rowMax);
    void DrawCueMarkers(ShellState& state, ImVec2 rowMin, ImVec2 rowMax);
    /// The right-click menu of a cue (pick its scene, delete it) or of a blank spot (add one there).
    void CueMenu(ShellState& state, AppActions& actions);
    void DrawChangeCueItems(ShellState& state, AppActions& actions);
    void DrawNewCueItems(ShellState& state, AppActions& actions);

    void DrawRuler(ShellState& state, ImVec2 min, float width);
    void DrawTrackHeader(ShellState& state, AppActions& actions, int track, ImVec2 min);
    /// Mute, solo, in the mix, and the volume, on one row at the cursor.
    void DrawTrackToggles(ShellState& state, AppActions& actions, int track);
    void DrawTrackMenu(ShellState& state, AppActions& actions, int track, ImVec2 min);
    /// The track's Mix button: in what you hear, or a stem that only drives visuals.
    static void DrawMixToggle(ShellState& state, AppActions& actions, int track);
    /// The track's volume slider, `width` wide.
    static void DrawTrackVolume(ShellState& state, AppActions& actions, int track, float width);
    /// Commits `change` to track `track` as one edit (coalesced by `coalesce` plus the track's id, if given).
    static void EditTrack(ShellState& state, AppActions& actions, int track, const char* label, const char* coalesce,
                          const std::function<void(model::Track&)>& change);
    /// Shades a lane (top left `min`) whose track is left out of the mix, and says so.
    static void DimVisualsOnlyLane(ImVec2 min, float laneRight);
    void DrawLanes(ShellState& state, AppActions& actions, ImVec2 min, float width);
    auto TargetAt(const LaneArea& lanes, ImVec2 at) const -> LaneTarget;
    void AddDroppedFiles(ShellState& state, AppActions& actions, const LaneArea& lanes);
    static auto CoverLanesWithButton(const LaneArea& lanes) -> LanePointer;
    auto FindClipUnderPointer(ShellState& state, const LaneArea& lanes) -> ClipHit;
    void ZoomAndScrollLanes(ShellState& state, const LaneArea& lanes, const LanePointer& pointer);
    void PickUpClip(ShellState& state, const LaneArea& lanes, const ClipHit& hit);
    void DragHeldClip(ShellState& state, const LaneArea& lanes, const LanePointer& pointer);
    void DropHeldClip(ShellState& state, AppActions& actions, const LanePointer& pointer);
    void CommitDraggedClip(ShellState& state, AppActions& actions);
    void ShowTrimCursor(const LanePointer& pointer, const ClipHit& hit) const;
    void OpenLaneMenus(ShellState& state,
                       const LaneArea& lanes,
                       const LanePointer& pointer,
                       const ClipHit& hit);
    static void ShowClipTip(ShellState& state, const LanePointer& pointer, const ClipHit& hit);
    auto DeleteSelectedClipOnKey(ShellState& state, AppActions& actions) -> ClipHit;
    void DrawLaneClips(ShellState& state, const LaneArea& lanes, const ClipHit& selected);
    void DrawLane(ShellState& state, const LaneArea& lanes, int track, const ClipHit& selected);
    void DrawDropHint(const LaneArea& lanes) const;
    void DrawClip(ShellState& state, const model::Clip& clip, ImVec2 min, float laneLeft, float laneRight, bool selected);
    void ClipMenu(ShellState& state, AppActions& actions);
    void DrawLaneMenu(ShellState& state, AppActions& actions);
    /// Where the menu's clip sits on its track, or -1 once it's gone.
    auto FindMenuClip(const model::Timeline& timeline) const -> int;
    /// The gain slider of the menu's clip, number `index` on its track.
    void DrawClipGain(ShellState& state, AppActions& actions, int index);
    /// Puts `files` (the audio ones) on the timeline at `target`: the first on its lane, the rest on the lanes
    /// below, adding tracks as needed. Finder drops come here; the Library's audio drags should too, once it
    /// indexes audio files.
    void AddFiles(ShellState& state, AppActions& actions, const std::vector<std::filesystem::path>& files, LaneTarget target);
    /// Asks for audio files (several: one per lane) and adds them at `target`.
    void ChooseAndAddFiles(ShellState& state, AppActions& actions, LaneTarget target);
    /// What a time snaps to: the playhead and every clip's edges, except clip `skipClip` of track `skipTrack`.
    auto SnapEdges(ShellState& state, int skipTrack = -1, int skipClip = -1) -> std::vector<double>;
    /// `seconds` snapped like a clip edge (to SnapEdges and whole seconds), unless Cmd is held.
    auto SnapPoint(ShellState& state, double seconds) -> double;
    /// The file's waveform, once it's decoded (built the first time it's asked for).
    auto File(ShellState& state, const std::filesystem::path& path) -> const FileInfo*;
    /// How long `clip` plays on screen: its trimmed length, or a placeholder while its file isn't decoded.
    auto ShownSeconds(ShellState& state, const model::Clip& clip) -> double;
    /// The selected clip's index in its track, or -1 (and the selection is dropped) if it's gone.
    auto SelectedIndex(const model::Timeline& timeline) -> int;

    TimelineView m_view;
    bool m_hovered{false};
    std::optional<ClipRef> m_selected;
    std::map<std::filesystem::path, FileInfo> m_files;

    // A clip being moved or trimmed: it's drawn as it would be (m_preview, on m_dragTo.track) and edited on release.
    std::optional<ClipRef> m_dragging;
    int m_dragIndex{-1};
    int m_edge{0};      //!< 0: moving; -1, 1: trimming the left or right edge.
    double m_grab{0.0}; //!< Seconds from the clip's start to where it was picked up.
    LaneTarget m_dragTo;
    model::Clip m_preview;
    bool m_dragMoved{false};

    int m_cueDragging{-1}; //!< The cue being moved; drawn at m_cueDragTo and moved on release.
    double m_cueDragTo{0.0};
    double m_cueGrab{0.0}; //!< Seconds from the cue to where it was picked up.
    bool m_cueMoved{false};
    int m_cueMenu{-1};            //!< The cue whose right-click menu is open; -1: a blank spot's.
    double m_cueMenuSeconds{0.0}; //!< Where that blank spot is.

    std::optional<ClipRef> m_menuClip; //!< The clip whose right-click menu is open.
    LaneTarget m_laneMenu;             //!< Where a blank spot of a lane was right-clicked.
};

} // namespace gv::app
