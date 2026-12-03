#pragma once

// The show's timeline: audio tracks of clips, and scene cues. Pure data, the edits the Timeline pane makes, the
// mix the speakers and renders play, and which scene the cues show when. The engine's TimelinePlayer plays it.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace gv::model {

constexpr float kMaxTimelineGain = 4.f; //!< Track volume and clip gain: 0..4 (linear; 1 is as recorded).

/// An audio file placed on a track. Times are in seconds.
struct Clip
{
    std::filesystem::path path;
    double start{0.0};   //!< Where the clip begins on the timeline.
    double trimIn{0.0};  //!< Seconds cut from the start of the file.
    double trimOut{0.0}; //!< Seconds cut from the end of the file.
    float gain{1.f};

    bool missing{false}; //!< Set by the file checks, not serialized.

    auto operator==(const Clip& other) const -> bool
    {
        return path == other.path && start == other.start && trimIn == other.trimIn && trimOut == other.trimOut && gain == other.gain;
    }
};

/// A lane of clips, placed freely: they can overlap or leave gaps. Kept sorted by start time.
struct Track
{
    std::string id;   //!< Stable and unique within the timeline (Audio In nodes can listen to one track).
    std::string name; //!< Display label; empty: the id.
    float volume{1.f};
    bool mute{false};
    bool solo{false};
    bool inMix{true}; //!< Off: a stem, left out of what you hear, the render and "All tracks", but still heard by
                      //!< an Audio In following just this track, so it can drive visuals.
    std::vector<Clip> clips;

    auto operator==(const Track&) const -> bool = default;
};

/// "Show this scene from here on", switching with the scene's transition.
struct SceneCue
{
    double time{0.0}; //!< Seconds.
    std::string sceneId;

    auto operator==(const SceneCue&) const -> bool = default;
};

/// The show's audio tracks and scene cues, for playing and rendering a video.
struct Timeline
{
    std::vector<Track> tracks;
    std::vector<SceneCue> cues; //!< Sorted by time.

    auto Empty() const -> bool
    {
        return tracks.empty() && cues.empty();
    }
    auto FindTrack(const std::string& id) const -> const Track*;

    auto operator==(const Timeline&) const -> bool = default;
};

// --- Edits: pure functions, applied to a copy of the performance and committed with Document::Edit -----------

/// Appends a track with a unique id ("track-1", ...). Returns its index.
auto AddTrack(Timeline& timeline, std::string name = {}) -> int;

/// Removes track `index` and its clips. Returns false if out of range.
auto DeleteTrack(Timeline& timeline, int index) -> bool;

/// Places `file` on track `track` at `start` seconds (clamped to 0). Returns the clip's index, or -1.
auto AddClip(Timeline& timeline, int track, const std::filesystem::path& file, double start) -> int;

/// Moves clip `clip` of track `track` to `start` seconds (clamped to 0), onto track `toTrack` (-1: the same one).
/// Returns its new index in that track, or -1 if anything is out of range.
auto MoveClip(Timeline& timeline, int track, int clip, double start, int toTrack = -1) -> int;

/// Sets how much of the file's start and end a clip leaves out (each clamped to 0). Returns false if out of range.
auto TrimClip(Timeline& timeline, int track, int clip, double trimIn, double trimOut) -> bool;

/// Removes a clip. Returns false if out of range.
auto DeleteClip(Timeline& timeline, int track, int clip) -> bool;

/// Adds a cue for scene `sceneId` at `time` seconds (clamped to 0). Returns its index.
auto AddCue(Timeline& timeline, double time, std::string sceneId) -> int;

/// Moves cue `index` to `time` seconds (clamped to 0). Returns its new index, or -1 if out of range.
auto MoveCue(Timeline& timeline, int index, double time) -> int;

/// Removes cue `index`. Returns false if out of range.
auto DeleteCue(Timeline& timeline, int index) -> bool;

/// Points cue `index` at scene `sceneId`. Returns false if out of range.
auto SetCueScene(Timeline& timeline, int index, std::string sceneId) -> bool;

/// Removes every cue of scene `sceneId` (it's being deleted). Returns how many went.
auto DeleteCuesOf(Timeline& timeline, const std::string& sceneId) -> int;

// --- Following cues -------------------------------------------------------------------------------------------

/// The scene cued at `time`: the last cue at or before it. Empty before the first cue. A render asks this for
/// each frame's time.
auto CuedScene(const Timeline& timeline, double time) -> std::string;

/// The scene of the last cue passed going from `from` to `to` seconds: after `from`, up to and including `to`.
/// Empty if none was.
auto CrossedCueScene(const Timeline& timeline, double from, double to) -> std::string;

/// A playhead that moves on by more than this between frames has jumped (a seek), rather than played through.
constexpr double kCueJumpSeconds = 1.0;

/// Where the playhead was last frame, for FollowCues.
struct CueFollower
{
    bool playing{false};
    double seconds{0.0};
};

/// The scene the cues switch to this frame, or empty for none. Call once a frame with the transport's state.
/// - Paused: never, so performing live with the timeline stopped is unaffected.
/// - Starting to play, or jumping (a seek, looping back): the scene cued at the playhead.
/// - Playing on: the last cue crossed since the last frame, so each cue switches exactly once.
auto FollowCues(const Timeline& timeline, CueFollower& follower, bool playing, double seconds) -> std::string;

// --- Mixing ---------------------------------------------------------------------------------------------------

/// A file's decoded audio: interleaved stereo floats at the mix's sample rate. Empty while it isn't decoded
/// (or can't be), so the clip is silent.
using ClipAudio = std::function<std::span<const float>(const std::filesystem::path&)>;

/// Whether `track` sounds in Mix for `trackId` (empty: the mix as heard), with `anySolo` true when an in-mix
/// track is soloed:
/// - Muted: never, anywhere.
/// - The mix as heard (the speakers, the render, "All tracks"): in-mix tracks, the soloed ones if any are.
/// - One track (an Audio In following it): that track, unless another track is soloed. A track left out of the
///   mix isn't heard, so solo neither silences it nor lets it silence others.
auto TrackSounds(const Track& track, const std::string& trackId, bool anySolo) -> bool;

/// Writes the audio from frame `firstFrame` (at `sampleRate`) into `stereo` (interleaved, two floats per frame),
/// replacing what's there. With `trackId` empty: the mix as heard. Otherwise only that track, so visuals can
/// follow one stem. Which tracks sound: TrackSounds. Clip gains and track volumes apply either way.
void Mix(const Timeline& timeline, int sampleRate, int64_t firstFrame, std::span<float> stereo, const ClipAudio& audio,
         const std::string& trackId = {});

} // namespace gv::model
