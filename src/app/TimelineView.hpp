#pragma once

// The Timeline pane's arithmetic, with no ImGui: where a time is on screen, where a drop lands, how a moved clip
// snaps, which cue marker is under the pointer, and the waveform's peaks. Pixels are measured from the left (or
// top) of the lanes.

#include "model/Timeline.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace gv::app {

constexpr double kTimelineMinZoom = 2.0;    //!< Fewest pixels per second (about 10 minutes on a wide pane).
constexpr double kTimelineMaxZoom = 2000.0; //!< Most pixels per second.

/// The part of the timeline the pane shows.
struct TimelineView
{
    double start{0.0};            //!< Seconds at the left edge (never below 0).
    double pixelsPerSecond{40.0}; //!< The zoom.

    auto ToX(double seconds) const -> double
    {
        return (seconds - start) * pixelsPerSecond;
    }
    auto ToSeconds(double x) const -> double
    {
        return start + x / pixelsPerSecond;
    }
};

/// `view` zoomed by `factor` (above 1 zooms in) around `x`, whose time stays where it is unless that would show
/// time before 0. The zoom is clamped to kTimelineMinZoom..kTimelineMaxZoom.
inline auto ZoomAt(TimelineView view, double x, double factor) -> TimelineView
{
    const double under = view.ToSeconds(x);
    view.pixelsPerSecond = std::clamp(view.pixelsPerSecond * factor, kTimelineMinZoom, kTimelineMaxZoom);
    view.start = std::max(0.0, under - x / view.pixelsPerSecond);
    return view;
}

/// The ruler's spacing between labelled ticks, in seconds: the smallest round step at least `minPixels` apart.
inline auto RulerStep(double pixelsPerSecond, double minPixels = 64.0) -> double
{
    constexpr double kSteps[] = {0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800};
    for (const double step : kSteps)
    {
        if (step * pixelsPerSecond >= minPixels)
            return step;
    }
    return kSteps[std::size(kSteps) - 1];
}

/// "1:05", or "1:05.5" when `step` (the ruler's) is under a second.
inline auto FormatTime(double seconds, double step = 1.0) -> std::string
{
    seconds = std::max(0.0, seconds);
    char text[32];
    const int minutes = static_cast<int>(seconds / 60.0);
    if (step < 1.0)
        std::snprintf(text, sizeof(text), "%d:%04.1f", minutes, seconds - minutes * 60.0);
    else
        std::snprintf(text, sizeof(text), "%d:%02d", minutes, static_cast<int>(std::round(seconds - minutes * 60.0)) % 60);
    return text;
}

/// How long `clip` plays, given its file lasts `fileSeconds`.
inline auto ClipSeconds(const model::Clip& clip, double fileSeconds) -> double
{
    return std::max(0.0, fileSeconds - clip.trimIn - clip.trimOut);
}

/// `clip` with one edge dragged to `seconds` on the timeline, its file lasting `fileSeconds`. The left edge moves
/// the start and trims the file's start with it, so the audio stays in place; the right edge trims the end.
/// Edges stop at the file's own ends (and at 0), and the clip keeps at least `minSeconds`.
inline auto TrimEdgeTo(model::Clip clip, double fileSeconds, bool left, double seconds, double minSeconds = 0.05) -> model::Clip
{
    if (left)
    {
        const double fileStart = clip.start - clip.trimIn; // where the untrimmed file would start
        const double end = clip.start + ClipSeconds(clip, fileSeconds);
        const double start = std::max({0.0, fileStart, std::min(seconds, end - minSeconds)});
        clip.trimIn = start - fileStart;
        clip.start = start;
    }
    else
    {
        const double fileEnd = clip.start - clip.trimIn + fileSeconds;
        clip.trimOut = fileEnd - std::min(fileEnd, std::max(seconds, clip.start + minSeconds));
    }
    return clip;
}

/// Where something dropped or dragged at (`x`, `y`) lands: a track and a time.
struct LaneTarget
{
    int track{-1};       //!< Index of the lane under it; -1 when below the last one (a new track).
    double seconds{0.0}; //!< At least 0.

    auto operator==(const LaneTarget&) const -> bool = default;
};

/// The lane and time at (`x`, `y`), with `y` from the top of the first of `trackCount` lanes, each `laneHeight`
/// tall. Above the first lane counts as the first; below the last, as a new track.
inline auto LaneAt(const TimelineView& view, double x, double y, double laneHeight, int trackCount) -> LaneTarget
{
    LaneTarget target;
    target.seconds = std::max(0.0, view.ToSeconds(x));
    const int lane = y < 0.0 ? 0 : static_cast<int>(y / laneHeight);
    target.track = lane < trackCount ? lane : -1;
    return target;
}

/// A clip moved to start at `start` and lasting `length` seconds, snapped: whichever of its start or end is
/// nearest (within `tolerance` seconds) to one of `edges` (other clips' starts and ends, the playhead), to a beat
/// at `bpm` (beats from 0), or, with no BPM, to a whole second. Returns the snapped start (at least 0).
inline auto SnapClipStart(double start, double length, std::span<const double> edges, double bpm, double tolerance) -> double
{
    double best = tolerance;
    double snapped = start;
    const auto consider = [&](double target, double offset) // offset: from the clip's start to the point snapping
    {
        const double distance = std::abs(target - (start + offset));
        if (distance <= best)
        {
            best = distance;
            snapped = target - offset;
        }
    };
    const double grid = bpm > 0.0 ? 60.0 / bpm : 1.0;
    for (const double offset : {0.0, length})
    {
        consider(std::round((start + offset) / grid) * grid, offset);
        for (const double edge : edges)
            consider(edge, offset);
    }
    return std::max(0.0, snapped);
}

/// The cue whose marker is under `x`, or -1. A marker reaches from `grip` pixels before its cue's time to `reach`
/// pixels after it (its flag and label); where markers overlap, the later cue's is on top.
inline auto CueAt(const TimelineView& view, std::span<const model::SceneCue> cues, double x, double grip = 6.0, double reach = 90.0) -> int
{
    int found = -1;
    for (int i = 0; i < static_cast<int>(cues.size()); ++i)
    {
        const double cueX = view.ToX(cues[static_cast<size_t>(i)].time);
        if (x >= cueX - grip && x <= cueX + reach)
            found = i;
    }
    return found;
}

/// A waveform summary of `stereo` (interleaved): the loudest sample of either channel in each run of
/// `framesPerPeak` frames.
inline auto BuildPeaks(std::span<const float> stereo, int framesPerPeak) -> std::vector<float>
{
    std::vector<float> peaks;
    const size_t step = static_cast<size_t>(std::max(1, framesPerPeak)) * 2;
    peaks.reserve(stereo.size() / step + 1);
    for (size_t i = 0; i < stereo.size(); i += step)
    {
        float peak = 0.f;
        for (size_t j = i; j < std::min(stereo.size(), i + step); ++j)
            peak = std::max(peak, std::abs(stereo[j]));
        peaks.push_back(peak);
    }
    return peaks;
}

/// The loudest of `peaks` from index `from` up to `to` (fractions round outward), or 0 outside them.
inline auto PeakBetween(std::span<const float> peaks, double from, double to) -> float
{
    const auto first = static_cast<long long>(std::max(0.0, std::floor(from)));
    const auto last = std::min(static_cast<long long>(peaks.size()), static_cast<long long>(std::ceil(to)));
    float peak = 0.f;
    for (long long i = first; i < last; ++i)
        peak = std::max(peak, peaks[static_cast<size_t>(i)]);
    return peak;
}

/// The audio files the timeline plays, by extension (lower case, no dot).
inline const std::vector<std::string> kTimelineAudioExtensions = {"wav", "aif", "aiff", "mp3", "m4a", "aac", "flac", "caf"};

/// True if `file` is audio the timeline plays (by extension).
inline auto IsTimelineAudio(const std::filesystem::path& file) -> bool
{
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return !extension.empty() && std::find(kTimelineAudioExtensions.begin(), kTimelineAudioExtensions.end(), extension.substr(1)) != kTimelineAudioExtensions.end();
}

/// Space plays and pauses the timeline from anywhere in the app, except while a text field takes the keys.
inline auto SpaceTogglesPlay(bool spacePressed, bool typingText) -> bool
{
    return spacePressed && !typingText;
}

} // namespace gv::app
