// The timeline's pure edits, cue following and mixing (see Timeline.hpp).

#include "model/Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gv::model {

namespace {

auto InRange(const auto& items, int index) -> bool
{
    return index >= 0 && static_cast<size_t>(index) < items.size();
}

/// Inserts `item` after the elements that don't sort after it (so equal times keep their order). Returns its index.
template <class T, class Before>
auto InsertSorted(std::vector<T>& items, T item, Before before) -> int
{
    const auto it = std::upper_bound(items.begin(), items.end(), item, before);
    return static_cast<int>(items.insert(it, std::move(item)) - items.begin());
}

auto ClipBefore(const Clip& a, const Clip& b) -> bool
{
    return a.start < b.start;
}

auto CueBefore(const SceneCue& a, const SceneCue& b) -> bool
{
    return a.time < b.time;
}

auto ToFrames(double seconds, int sampleRate) -> int64_t
{
    return std::llround(seconds * sampleRate);
}

/// Adds `clip`'s audio (`pcm`, the whole file) to `stereo`, which starts at timeline frame `firstFrame`, scaled by
/// `gain`.
void MixClip(const Clip& clip, float gain, int sampleRate, int64_t firstFrame, std::span<float> stereo, std::span<const float> pcm)
{
    const int64_t frames = static_cast<int64_t>(stereo.size() / 2);
    const int64_t fileFrames = static_cast<int64_t>(pcm.size() / 2);
    const int64_t in = std::clamp<int64_t>(ToFrames(clip.trimIn, sampleRate), 0, fileFrames);
    const int64_t out = std::clamp<int64_t>(fileFrames - ToFrames(clip.trimOut, sampleRate), in, fileFrames);
    const int64_t clipStart = ToFrames(clip.start, sampleRate); // timeline frame of file frame `in`
    // The span of this block the clip covers, in block frames.
    const int64_t from = std::max<int64_t>(0, clipStart - firstFrame);
    const int64_t to = std::min<int64_t>(frames, clipStart + (out - in) - firstFrame);
    for (int64_t f = from; f < to; ++f)
    {
        const size_t source = static_cast<size_t>(in + firstFrame + f - clipStart) * 2;
        stereo[static_cast<size_t>(f) * 2] += pcm[source] * gain;
        stereo[static_cast<size_t>(f) * 2 + 1] += pcm[source + 1] * gain;
    }
}

} // namespace

auto Timeline::FindTrack(const std::string& id) const -> const Track*
{
    for (const auto& track : tracks)
    {
        if (track.id == id)
            return &track;
    }
    return nullptr;
}

auto AddTrack(Timeline& timeline, std::string name) -> int
{
    Track track;
    for (int n = 1; track.id.empty() || timeline.FindTrack(track.id) != nullptr; ++n)
        track.id = "track-" + std::to_string(n);
    track.name = std::move(name);
    timeline.tracks.push_back(std::move(track));
    return static_cast<int>(timeline.tracks.size()) - 1;
}

auto DeleteTrack(Timeline& timeline, int index) -> bool
{
    if (!InRange(timeline.tracks, index))
        return false;
    timeline.tracks.erase(timeline.tracks.begin() + index);
    return true;
}

auto AddClip(Timeline& timeline, int track, const std::filesystem::path& file, double start) -> int
{
    if (!InRange(timeline.tracks, track))
        return -1;
    Clip clip;
    clip.path = file;
    clip.start = std::max(0.0, start);
    return InsertSorted(timeline.tracks[static_cast<size_t>(track)].clips, std::move(clip), ClipBefore);
}

auto MoveClip(Timeline& timeline, int track, int clip, double start, int toTrack) -> int
{
    if (toTrack < 0)
        toTrack = track;
    if (!InRange(timeline.tracks, track) || !InRange(timeline.tracks, toTrack))
        return -1;
    auto& from = timeline.tracks[static_cast<size_t>(track)].clips;
    if (!InRange(from, clip))
        return -1;
    Clip moved = std::move(from[static_cast<size_t>(clip)]);
    from.erase(from.begin() + clip);
    moved.start = std::max(0.0, start);
    return InsertSorted(timeline.tracks[static_cast<size_t>(toTrack)].clips, std::move(moved), ClipBefore);
}

auto TrimClip(Timeline& timeline, int track, int clip, double trimIn, double trimOut) -> bool
{
    if (!InRange(timeline.tracks, track) || !InRange(timeline.tracks[static_cast<size_t>(track)].clips, clip))
        return false;
    auto& trimmed = timeline.tracks[static_cast<size_t>(track)].clips[static_cast<size_t>(clip)];
    trimmed.trimIn = std::max(0.0, trimIn);
    trimmed.trimOut = std::max(0.0, trimOut);
    return true;
}

auto DeleteClip(Timeline& timeline, int track, int clip) -> bool
{
    if (!InRange(timeline.tracks, track) || !InRange(timeline.tracks[static_cast<size_t>(track)].clips, clip))
        return false;
    auto& clips = timeline.tracks[static_cast<size_t>(track)].clips;
    clips.erase(clips.begin() + clip);
    return true;
}

auto AddCue(Timeline& timeline, double time, std::string sceneId) -> int
{
    return InsertSorted(timeline.cues, SceneCue{std::max(0.0, time), std::move(sceneId)}, CueBefore);
}

auto MoveCue(Timeline& timeline, int index, double time) -> int
{
    if (!InRange(timeline.cues, index))
        return -1;
    SceneCue cue = std::move(timeline.cues[static_cast<size_t>(index)]);
    timeline.cues.erase(timeline.cues.begin() + index);
    cue.time = std::max(0.0, time);
    return InsertSorted(timeline.cues, std::move(cue), CueBefore);
}

auto DeleteCue(Timeline& timeline, int index) -> bool
{
    if (!InRange(timeline.cues, index))
        return false;
    timeline.cues.erase(timeline.cues.begin() + index);
    return true;
}

auto SetCueScene(Timeline& timeline, int index, std::string sceneId) -> bool
{
    if (!InRange(timeline.cues, index))
        return false;
    timeline.cues[static_cast<size_t>(index)].sceneId = std::move(sceneId);
    return true;
}

auto DeleteCuesOf(Timeline& timeline, const std::string& sceneId) -> int
{
    return static_cast<int>(std::erase_if(timeline.cues, [&](const SceneCue& cue) { return cue.sceneId == sceneId; }));
}

auto CuedScene(const Timeline& timeline, double time) -> std::string
{
    std::string scene;
    for (const auto& cue : timeline.cues)
    {
        if (cue.time > time)
            break;
        scene = cue.sceneId;
    }
    return scene;
}

auto CrossedCueScene(const Timeline& timeline, double from, double to) -> std::string
{
    std::string scene;
    for (const auto& cue : timeline.cues)
    {
        if (cue.time > to)
            break;
        if (cue.time > from)
            scene = cue.sceneId;
    }
    return scene;
}

auto FollowCues(const Timeline& timeline, CueFollower& follower, bool playing, double seconds) -> std::string
{
    const CueFollower last = std::exchange(follower, CueFollower{playing, seconds});
    if (!playing)
        return {};
    const bool playedOn = last.playing && seconds >= last.seconds && seconds - last.seconds <= kCueJumpSeconds;
    return playedOn ? CrossedCueScene(timeline, last.seconds, seconds) : CuedScene(timeline, seconds);
}

void Mix(const Timeline& timeline, int sampleRate, int64_t firstFrame, std::span<float> stereo, const ClipAudio& audio,
         const std::string& trackId)
{
    std::fill(stereo.begin(), stereo.end(), 0.f);
    if (sampleRate <= 0)
        return;
    const bool anySolo = std::any_of(timeline.tracks.begin(), timeline.tracks.end(), [](const Track& t) { return t.solo && t.inMix; });
    for (const auto& track : timeline.tracks)
    {
        if (!TrackSounds(track, trackId, anySolo))
            continue;
        for (const auto& clip : track.clips)
            MixClip(clip, clip.gain * track.volume, sampleRate, firstFrame, stereo, audio ? audio(clip.path) : std::span<const float>{});
    }
}

auto TrackSounds(const Track& track, const std::string& trackId, bool anySolo) -> bool
{
    if (track.mute)
        return false;
    if (trackId.empty())
        return track.inMix && (!anySolo || track.solo);
    return track.id == trackId && (!track.inMix || !anySolo || track.solo);
}

} // namespace gv::model
