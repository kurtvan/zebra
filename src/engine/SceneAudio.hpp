#pragma once

// What one scene's audio nodes measure and its presets hear: each Envelope and Beat follows, and each
// preset hears, the audio wired into it: the whole range from Audio In, or that audio filtered by every
// Band on the way. Pure (no audio device, no GL), so a scene's wiring is tested on made-up tones; the
// engine keeps one per scene and feeds it each tick.

#include "engine/BandFilter.hpp"
#include "engine/BeatTracker.hpp"
#include "engine/EnvelopeFollower.hpp"
#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gv::engine {

class SceneAudio
{
public:
    /// Feeds `stereo` (this tick's interleaved samples at `sampleRate`) through `graph`'s Bands to its
    /// Envelopes and presets. An Envelope with no audio wired in goes back to 0. Nodes no longer in `graph` are
    /// forgotten. `stereo` must outlive the next Process: PresetAudio may point into it.
    /// Bands and Envelopes whose settings Number wires move use them moved by `signals` (the last values).
    void Process(const model::Graph& graph, std::span<const float> stereo, int sampleRate, const model::SignalValues& signals = {});

    /// What an Audio In with these settings hears this tick (SourceAudio::For).
    using Sources = std::function<std::span<const float>(const model::AudioInParams&)>;
    /// Like the above, but each Audio In hears what `sources` gives for its source. What it gives must outlive
    /// the next Process.
    void Process(const model::Graph& graph, const Sources& sources, int sampleRate, const model::SignalValues& signals = {});

    /// The app's measured audio latency (its p50), for Beat nodes that lead by it; nullopt: none yet.
    void SetAudioLatency(std::optional<double> milliseconds)
    {
        m_audioLatencyMs = milliseconds;
    }

    /// Each Envelope's level and each Beat's number after the last Process, by node id.
    auto Levels() const -> std::map<std::string, float>;

    /// What each preset heard in the last Process, by node id: the input itself, or filtered by the Bands on the
    /// way. Nullopt for a preset with nothing wired into its Audio input: it hears silence. Valid until the next
    /// Process.
    auto PresetAudio() const -> const std::map<std::string, std::optional<std::span<const float>>>&
    {
        return m_presets;
    }

private:
    /// The audio `node` puts out this tick: the input itself for Audio In, filtered for a Band. Nullopt if
    /// nothing reaches it.
    auto AudioOf(const model::Graph& graph, const model::Node* node, int depth) -> std::optional<std::span<const float>>;

    auto FollowEnvelope(const model::Graph& graph, const model::Node& node) -> EnvelopeFollower;
    auto FollowBeat(const model::Graph& graph, const model::Node& node) -> BeatTracker;

    std::map<std::string, EnvelopeFollower> m_followers; //!< By Envelope node id.
    std::map<std::string, BeatTracker> m_beats;          //!< By Beat node id.
    std::map<std::string, float> m_beatValues;           //!< Each Beat's number this tick.
    std::optional<double> m_audioLatencyMs;
    std::map<std::string, BandFilter> m_bands;           //!< By Band node id; each keeps its state across ticks.
    // This tick's.
    const Sources* m_sources{nullptr};
    int m_sampleRate{48000};
    const model::SignalValues* m_signals{nullptr};
    std::map<std::string, BandFilter> m_bandsUsed;
    std::map<std::string, std::vector<float>> m_filtered; //!< Each Band's output, filtered once however many follow it.
    std::map<std::string, std::optional<std::span<const float>>> m_presets;
};

} // namespace gv::engine
