#pragma once

#include "model/Graph.hpp"
#include "model/Timeline.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gv::model {

constexpr int kCurrentFormatVersion = 7; //!< 7: video source nodes name their file; no video pool. 6: the timeline (audio tracks and scene cues). 5: start, speed and fit are on each video source node. 4: presets hear only the audio wired to them. 3: scenes are node graphs. 2: video files live in a shared pool (Performance::videos).
constexpr int kMaxScenes = 128; //!< One MIDI CC (CC 20) on one channel.
constexpr int kMinCanvasSize = 320;  //!< Canvas width and height, in pixels (even numbers only).
constexpr int kMaxCanvasSize = 7680;

/// The show's output size: the screen's, or a fixed size every scene renders at.
struct Canvas
{
    bool matchScreen{true}; //!< The screen the window is on, capped at a 1080p-class width (the app's kMaxRenderWidth).
    int width{1920};        //!< Fixed sizes: kMinCanvasSize..kMaxCanvasSize, even. Kept while matchScreen is on.
    int height{1080};

    auto operator==(const Canvas&) const -> bool = default;
};

/// Which MIDI clock beats get a beat hit.
enum class BeatHitEvery
{
    Beat,     //!< Every beat.
    TwoBeats, //!< Every second beat (beats 1 and 3 of a bar on the song grid).
    Bar,      //!< The first beat of each bar (4/4).
};

/// The synthetic transient a beat hit adds to the audio.
enum class BeatHitSound
{
    Kick,  //!< A low thump: drives bass.
    Snare, //!< A noisy snap: drives mid and treble.
    Burst, //!< A short broadband click: drives every band.
};

/// Adds a synthetic transient to the live scene's audio on the MIDI clock's beats, to strengthen the
/// visuals' reaction. Only while the clock is running; the visuals hear it, nothing is played.
struct BeatHit
{
    bool enabled{false};
    BeatHitEvery every{BeatHitEvery::Beat};
    BeatHitSound sound{BeatHitSound::Kick};
    float strength{0.5f}; //!< 0..1, peak level relative to full scale.

    auto operator==(const BeatHit&) const -> bool = default;
};

/// One thing a scene can show: what reaches the viewport through one input of the switcher feeding it, or
/// straight in. It may hold presets, ISF shaders, videos or any other picture source.
struct SceneEntry
{
    std::string node;           //!< Its Milkdrop preset node; empty without one (or when nothing reaches the viewport).
    std::filesystem::path path; //!< That preset's file; empty without a preset (or with no file chosen).
    int input{-1};              //!< Its input on the viewport's switcher; -1 without one.
    std::vector<std::string> nodes; //!< Every node it draws from, upstream of the viewport (not the switcher's other inputs).

    auto operator==(const SceneEntry&) const -> bool = default;
};

struct Scene
{
    std::string id;   //!< Stable and unique within the performance.
    std::string name; //!< Display label; may be empty (the UI falls back to id).
    Graph graph;      //!< What the scene shows.
    BeatHit beatHit;
    int cc20Value{0}; //!< 0..127, unique within the performance. Doesn't change when scenes are reordered.

    /// Derived from `graph` by Refresh(), not serialized: what the viewport can show, in the order of the
    /// switcher feeding it (its inputs with a preset wired in), or the one picture wired straight in. Never empty.
    /// The engine prepares a scene one entry at a time, starting with StartEntry.
    std::vector<SceneEntry> entries{SceneEntry{}};
    std::string viewportSwitcher; //!< The switcher feeding the viewport, when it has a preset wired in.

    /// Set by the loader / file checks, not serialized.
    /// Per entry: the files it draws from that aren't there (Graph::missingFiles has all of them).
    std::vector<std::vector<std::filesystem::path>> missingFiles;
    /// Per entry: it can't do without one of those (DrawsFromMissingFile), so its Switcher skips it.
    std::vector<bool> isIncomplete;

    /// Recomputes entries and viewportSwitcher from `graph`. Called by the loader, CheckFiles and the edit
    /// helpers, so every scene the document holds is up to date.
    void Refresh();

    /// True if a switcher feeds the viewport: the scene switches between entries.
    auto SwitchesEntries() const -> bool
    {
        return !viewportSwitcher.empty();
    }

    /// True if a file entry `entry` needs isn't there: a Switcher skips it, and it shows what's left
    /// without it. (A file behind one input of another Switcher isn't needed.)
    auto Missing(size_t entry) const -> bool
    {
        return entry < isIncomplete.size() && isIncomplete[entry];
    }

    /// The entry the scene starts on: the first with a preset chosen and all its files. Without
    /// one, the first with all its files, or the first one if none has.
    auto StartEntry() const -> int
    {
        int firstComplete = -1;

        for (size_t entry = 0; entry < entries.size(); ++entry)
        {
            if (Missing(entry))
                continue;

            if (!entries[entry].path.empty())
                return static_cast<int>(entry);

            if (firstComplete < 0)
                firstComplete = static_cast<int>(entry);
        }

        return std::max(firstComplete, 0);
    }

    /// The presets' files, by entry (empty for an entry with no preset).
    auto Presets() const -> std::vector<std::filesystem::path>
    {
        std::vector<std::filesystem::path> paths;
        for (const auto& entry : entries)
            paths.push_back(entry.path);
        return paths;
    }

    /// The preset shown when the scene starts; empty without one.
    auto FirstPreset() const -> const std::filesystem::path&
    {
        return entries.front().path;
    }

    /// The entry on input `input` of the viewport's switcher, or -1.
    auto EntryOfInput(int input) const -> int
    {
        for (size_t i = 0; i < entries.size(); ++i)
        {
            if (entries[i].input == input && !viewportSwitcher.empty())
                return static_cast<int>(i);
        }
        return -1;
    }

    auto DisplayName() const -> const std::string&
    {
        return name.empty() ? id : name;
    }
};

struct Performance
{
    int version{kCurrentFormatVersion};
    std::string name;
    Canvas canvas;
    std::vector<Scene> scenes;
    Timeline timeline; //!< Empty in shows from format 5 and earlier.

    /// Every video file the scenes' video source nodes play, each once, in the order they're first used.
    auto VideoFiles() const -> std::vector<std::filesystem::path>;

    /// Index of the scene triggered by CC 20 value `value`, if any.
    auto SceneForCc20(int value) const -> std::optional<size_t>;

    /// Index of the scene with id `id`, or -1 (a cue for a deleted scene, for one).
    auto SceneIndex(const std::string& id) const -> int;

    /// Lowest CC 20 value not used by any scene, if any is free.
    auto FreeCc20Value() const -> std::optional<int>;
};

} // namespace gv::model
