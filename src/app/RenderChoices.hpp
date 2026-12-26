#pragma once

// File > Render Video…'s choices and progress, with no ImGui: the render dialog (RenderDialog.cpp)
// edits them and the App turns them into a render. Also the dialog's arithmetic: which part of the
// timeline to render, which tracks the sound leaves out, how long a render has left, and what
// settings.json remembers of the choices.

#include "app/Settings.hpp"
#include "model/MissingFiles.hpp"
#include "model/Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace gv::app {

constexpr double kDefaultRenderSeconds = 30.0; //!< A render's Length when the timeline is empty.

enum class RenderCodec
{
    H264,
    Hevc,
};

enum class RenderQuality
{
    Good,
    High,
    Best,
};

/// What the render dialog asks for.
struct RenderChoices
{
    double seconds{kDefaultRenderSeconds}; //!< Length from the timeline's start (whole timeline only).
    bool loopRegion{false};                //!< Render the loop region instead of `seconds` from the start.
    int fps{30};
    RenderCodec codec{RenderCodec::H264};
    RenderQuality quality{RenderQuality::High};
};

/// How the last render ended, for the dialog's last page.
struct RenderOutcome
{
    std::filesystem::path file; //!< Where it was saved (or would have been).
    std::string error;          //!< Why it wasn't saved; empty when it was.
    bool cancelled{false};      //!< The artist stopped it; its file is deleted.
};

/// "h264" or "hevc", as settings.json keeps it.
inline auto RenderCodecName(RenderCodec codec) -> std::string
{
    if (codec == RenderCodec::Hevc)
        return "hevc";

    return "h264";
}

/// "good", "high" or "best", as settings.json keeps it.
inline auto RenderQualityName(RenderQuality quality) -> std::string
{
    switch (quality)
    {
        case RenderQuality::Good:
            return "good";
        case RenderQuality::Best:
            return "best";
        case RenderQuality::High:
            break;
    }
    return "high";
}

/// The dialog's choices as the last render left them, with `seconds` as the Length. Anything
/// unknown in `remembered` falls back to the default.
inline auto RememberedChoices(const RememberedRender& remembered, double seconds) -> RenderChoices
{
    RenderChoices choices;
    choices.seconds = seconds;
    choices.fps = remembered.fps == 60 ? 60 : 30;

    for (const auto codec : {RenderCodec::H264, RenderCodec::Hevc})
    {
        if (RenderCodecName(codec) == remembered.codec)
            choices.codec = codec;
    }

    for (const auto quality : {RenderQuality::Good, RenderQuality::High, RenderQuality::Best})
    {
        if (RenderQualityName(quality) == remembered.quality)
            choices.quality = quality;
    }

    return choices;
}

/// What settings.json keeps of a render's `choices`, saved in `folder`.
inline auto RememberRender(const RenderChoices& choices, const std::filesystem::path& folder)
    -> RememberedRender
{
    return {
        .fps = choices.fps,
        .codec = RenderCodecName(choices.codec),
        .quality = RenderQualityName(choices.quality),
        .folder = folder,
    };
}

/// Where a render starts on the timeline and how long it lasts, in seconds.
struct RenderSpan
{
    double start{0.0};
    double seconds{kDefaultRenderSeconds};
};

/// A render's Length before the artist changes it: the timeline's (where its last clip ends), or 30 s if empty.
inline auto DefaultRenderSeconds(double timelineEndSeconds) -> double
{
    return timelineEndSeconds > 0.0 ? timelineEndSeconds : kDefaultRenderSeconds;
}

/// The part of the timeline to render: the loop region (`loopStart`..`loopEnd`) when chosen and set, else
/// Length seconds from the start.
inline auto ChosenRenderSpan(const RenderChoices& choices, double loopStart, double loopEnd) -> RenderSpan
{
    if (choices.loopRegion && loopEnd > loopStart)
        return {loopStart, loopEnd - loopStart};
    return {0.0, std::max(1.0 / std::max(1, choices.fps), choices.seconds)};
}

/// Each track the video's sound leaves out, with why: "Drums (muted)", "Stems (In mix off)", "Pad (another
/// track is solo)".
inline auto TracksLeftOutOfRender(const model::Timeline& timeline) -> std::vector<std::string>
{
    const bool anySolo = std::any_of(timeline.tracks.begin(), timeline.tracks.end(), [](const model::Track& t) { return t.solo && t.inMix; });
    std::vector<std::string> leftOut;
    for (const auto& track : timeline.tracks)
    {
        if (model::TrackSounds(track, {}, anySolo))
            continue;
        const std::string why = track.mute ? "muted" : !track.inMix ? "In mix off" : "another track is solo";
        leftOut.push_back((track.name.empty() ? track.id : track.name) + " (" + why + ")");
    }
    return leftOut;
}

/// The missing files of the scenes a render may show: `firstScene` and those the timeline cues.
inline auto FilesMissingInRender(const model::Performance& performance, int firstScene)
    -> std::vector<std::filesystem::path>
{
    std::set<int> shown{firstScene};

    for (const auto& cue : performance.timeline.cues)
        shown.insert(performance.SceneIndex(cue.sceneId));

    std::vector<std::filesystem::path> files;

    for (const int scene : shown)
    {
        if (scene < 0 || scene >= static_cast<int>(performance.scenes.size()))
            continue;

        for (auto& file : model::MissingFilesOf(performance.scenes[static_cast<size_t>(scene)]))
        {
            if (std::ranges::find(files, file) == files.end())
                files.push_back(std::move(file));
        }
    }

    return files;
}

/// How far a render has got.
struct RenderProgress
{
    long long framesDone{0};
    long long frameCount{1};
    double secondsElapsed{0.0}; //!< Since the first frame.

    auto Fraction() const -> float
    {
        return frameCount > 0 ? static_cast<float>(static_cast<double>(framesDone) / static_cast<double>(frameCount)) : 0.f;
    }
};

/// "About 1 min 5 s left", from the pace so far; "Working out the time left…" until a few frames are done.
inline auto RenderTimeLeftText(const RenderProgress& progress) -> std::string
{
    constexpr long long kFramesBeforeGuessing = 5;
    if (progress.framesDone < kFramesBeforeGuessing || progress.secondsElapsed <= 0.0)
        return "Working out the time left…";
    const double perFrame = progress.secondsElapsed / static_cast<double>(progress.framesDone);
    const auto left = static_cast<long long>(std::ceil(perFrame * static_cast<double>(std::max(0LL, progress.frameCount - progress.framesDone))));
    if (left < 60)
        return "About " + std::to_string(left) + " s left";
    return "About " + std::to_string(left / 60) + " min " + std::to_string(left % 60) + " s left";
}

} // namespace gv::app
