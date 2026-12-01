#pragma once

#include "model/Performance.hpp"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gv::engine {

constexpr double kFrameBudgetMs = 1000.0 / 60.0; //!< A frame slower than this can't reach 60 fps.

/// What's known about one preset file: the library's view of the measurements.
struct PresetMeasurement
{
    std::string path;
    double frameMs{0.0}; //!< Live average if measured live, else the warm-up estimate.
    std::string error;   //!< Load error, if it failed.
};

/// How long one scene entry takes per frame.
struct EntryTiming
{
    double frameMs{0.0}; //!< Live average if `live`, else the warm-up estimate; 0 if unknown.
    bool live{false};
    bool heavy{false}; //!< frameMs over kFrameBudgetMs.
};

/// What the engine learned this session about the scenes' programs, whatever they draw (presets, shaders,
/// videos): each entry's frame time, the errors of the nodes that failed, and, derived from those, the numbers
/// per preset file the library keeps. Pure: no GL.
class Measurements
{
public:
    /// The key of entry `item` (model::Scene::entries) of the scene with id `scene`.
    static auto EntryKey(const std::string& scene, int item) -> std::string;

    /// Entry `entry`'s program was warmed up (when it was prepared), or rendered live for a while (`live`), at
    /// `frameMs` per frame. `preset`: its only preset's file when nothing is chained into it, so the library
    /// counts the time as that preset's; empty otherwise. Returns true when that's over budget for the first time
    /// (warm-ups) or for the first time since EnteredLive (live): worth a warning.
    auto Measured(const std::string& entry, double frameMs, bool live, const std::string& preset = {}) -> bool;
    /// A preset file was warmed up on its own (a throwaway load). True the first time that's over budget.
    auto Warmed(const std::string& preset, double frameMs) -> bool;
    /// True if preset file `preset` was warmed up or measured, or failed to load: it needs no pre-warm.
    auto Known(const std::string& preset) const -> bool
    {
        return m_presets.contains(preset) || m_presetErrors.contains(preset);
    }
    /// A scene went live: each entry warns again once when it's too heavy live.
    void EnteredLive();
    /// Entry `entry`'s frame time. Never measured: `preset`'s (its only preset, as Measured's) if that was.
    auto Timing(const std::string& entry, const std::string& preset = {}) const -> EntryTiming;

    /// Node `node` of scene `scene` failed to load `file` with `error`; an empty error: it loaded.
    void NodeLoaded(const std::string& scene, const std::string& node, const std::string& file, const std::string& error = {});
    /// The ISF shader at `path` compiled (an empty error) or didn't. Shaders compile once per lane, for every scene.
    void ShaderCompiled(const std::string& path, const std::string& error);
    /// Why `node` of the scene with id `scene` doesn't draw (the loader's or the compiler's message), or "".
    auto NodeError(const std::string& scene, const model::Node& node) const -> std::string;
    /// The first error of the nodes entry `item` of `scene` draws from, as "<node label>: <error>", or "".
    auto EntryError(const model::Scene& scene, int item) const -> std::string;

    /// Everything learned about preset files: warm-ups, failed loads and the entries with just that preset.
    auto Presets() const -> std::vector<PresetMeasurement>;

private:
    struct Times
    {
        double warmMs{-1.0}; //!< -1: not warmed up.
        double liveMs{-1.0}; //!< -1: not measured live.
    };
    std::map<std::string, Times> m_entries;                                   //!< By EntryKey.
    std::map<std::string, Times> m_presets;                                   //!< By preset file.
    std::set<std::string> m_heavyLive;                                        //!< Entries warned about since EnteredLive.
    std::map<std::pair<std::string, std::string>, std::string> m_nodeErrors; //!< By scene id and node id.
    std::map<std::string, std::string> m_presetErrors;                        //!< By preset file.
    std::map<std::string, std::string> m_shaderErrors;                        //!< By ISF file.
};

/// What entry `item` of `scene` draws from, in plain words: "2 presets and a shader", "a video", "nothing".
auto EntryContents(const model::Scene& scene, int item) -> std::string;

} // namespace gv::engine
