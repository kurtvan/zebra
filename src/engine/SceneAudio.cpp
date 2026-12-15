// One scene's audio nodes, tick by tick: Bands filter, Envelopes and Beats follow what's wired into
// them, and presets hear theirs.

#include "engine/SceneAudio.hpp"

#include "engine/BeatPulse.hpp"

#include <algorithm>
#include <variant>

namespace gv::engine {

void SceneAudio::Process(const model::Graph& graph, std::span<const float> stereo, int sampleRate, const model::SignalValues& signals)
{
    Process(graph, Sources([stereo](const model::AudioInParams&) { return stereo; }), sampleRate, signals);
}

void SceneAudio::Process(const model::Graph& graph,
                         const Sources& sources,
                         int sampleRate,
                         const model::SignalValues& signals)
{
    m_sources = &sources;
    m_sampleRate = sampleRate;
    m_signals = &signals;
    m_bandsUsed.clear();
    m_filtered.clear();
    m_presets.clear();

    std::map<std::string, EnvelopeFollower> followers; // only the nodes still there
    std::map<std::string, BeatTracker> beats;
    m_beatValues.clear();

    for (const auto& node : graph.nodes)
    {
        if (node.type == model::NodeType::MilkdropPreset)
            m_presets[node.id] = AudioOf(graph, graph.Upstream(node.id, model::kPresetAudioInput), 0);

        const bool isEnvelope = node.type == model::NodeType::Envelope &&
                                std::holds_alternative<model::EnvelopeParams>(node.params);
        const bool isBeat = node.type == model::NodeType::Beat &&
                            std::holds_alternative<model::BeatParams>(node.params);

        if (isEnvelope)
            followers[node.id] = FollowEnvelope(graph, node);

        if (isBeat)
            beats[node.id] = FollowBeat(graph, node);
    }

    m_followers = std::move(followers);
    m_beats = std::move(beats);
    m_bands = std::move(m_bandsUsed); // a Band nothing follows starts from silence when it's followed again
    m_bandsUsed.clear();
    m_sources = nullptr;
}

/// The Envelope `node`'s follower, having heard this tick's audio wired into it.
auto SceneAudio::FollowEnvelope(const model::Graph& graph, const model::Node& node)
    -> EnvelopeFollower
{
    EnvelopeFollower follower = m_followers[node.id];
    const auto params =
        model::ParamsOf<model::EnvelopeParams>(model::ModulatedNode(graph, node, *m_signals));
    const auto audio = AudioOf(graph, graph.Upstream(node.id, 0), 0);

    follower.SetParams(params);

    if (!audio)
    {
        follower.Reset();
        return follower;
    }

    follower.Process(*audio, m_sampleRate);
    return follower;
}

/// The Beat `node`'s tracker, having heard this tick's audio wired into it, with its number noted.
auto SceneAudio::FollowBeat(const model::Graph& graph, const model::Node& node) -> BeatTracker
{
    BeatTracker tracker = std::move(m_beats[node.id]);
    const auto params =
        model::ParamsOf<model::BeatParams>(model::ModulatedNode(graph, node, *m_signals));
    const auto audio = AudioOf(graph, graph.Upstream(node.id, 0), 0);

    if (!audio)
    {
        tracker.Reset();
        m_beatValues[node.id] = 0.f;
        return tracker;
    }

    tracker.Listen(*audio, m_sampleRate);

    const BeatState state = tracker.StateAhead(LeadSeconds(params, m_audioLatencyMs));
    m_beatValues[node.id] = BeatOutputValue(params, state);
    return tracker;
}

auto SceneAudio::AudioOf(const model::Graph& graph, const model::Node* node, int depth) -> std::optional<std::span<const float>>
{
    if (node == nullptr || depth > static_cast<int>(graph.nodes.size()))
        return std::nullopt; // nothing wired in, or a loop (ValidateGraph refuses those)
    if (node->type == model::NodeType::AudioIn && std::holds_alternative<model::AudioInParams>(node->params))
        return (*m_sources)(model::ParamsOf<model::AudioInParams>(*node));
    if (node->type != model::NodeType::Band || !std::holds_alternative<model::BandParams>(node->params))
        return std::nullopt;
    if (const auto it = m_filtered.find(node->id); it != m_filtered.end())
        return std::span<const float>(it->second);
    const auto upstream = AudioOf(graph, graph.Upstream(node->id, 0), depth + 1);
    if (!upstream)
        return std::nullopt;
    BandFilter& filter = m_bandsUsed[node->id] = m_bands[node->id];
    const auto params = model::ParamsOf<model::BandParams>(model::ModulatedNode(graph, *node, *m_signals));
    filter.SetRange(std::min(params.low, params.high), std::max(params.low, params.high), m_sampleRate);
    std::vector<float>& out = m_filtered[node->id];
    filter.Process(*upstream, out);
    return std::span<const float>(out);
}

auto SceneAudio::Levels() const -> std::map<std::string, float>
{
    std::map<std::string, float> levels = m_beatValues;

    for (const auto& [id, follower] : m_followers)
        levels[id] = follower.Level();

    return levels;
}

} // namespace gv::engine
