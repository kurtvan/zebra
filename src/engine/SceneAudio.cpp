#include "engine/SceneAudio.hpp"

#include <algorithm>
#include <cmath>
#include <variant>

namespace gv::engine {

void SceneAudio::Process(const model::Graph& graph, std::span<const float> stereo, int sampleRate, const model::SignalValues& signals)
{
    Process(graph, Sources([stereo](const model::AudioInParams&) { return stereo; }), sampleRate, signals);
}

void SceneAudio::Process(const model::Graph& graph, const Sources& sources, int sampleRate, const model::SignalValues& signals)
{
    m_sources = &sources;
    m_sampleRate = sampleRate;
    m_signals = &signals;
    m_bandsUsed.clear();
    m_filtered.clear();
    m_presets.clear();
    m_audioLevels.clear();
    std::map<std::string, EnvelopeFollower> followers; // only the Envelopes still there
    for (const auto& node : graph.nodes)
    {
        if (node.type == model::NodeType::MilkdropPreset)
            m_presets[node.id] = AudioOf(graph, graph.Upstream(node.id, model::kPresetAudioInput), 0);
        if (node.type != model::NodeType::Envelope || !std::holds_alternative<model::EnvelopeParams>(node.params))
            continue;
        EnvelopeFollower follower = m_followers[node.id];
        follower.SetParams(model::ParamsOf<model::EnvelopeParams>(model::ModulatedNode(graph, node, signals)));
        if (const auto audio = AudioOf(graph, graph.Upstream(node.id, 0), 0))
            follower.Process(*audio, sampleRate);
        else
            follower.Reset();
        followers[node.id] = follower;
    }
    m_followers = std::move(followers);
    m_bands = std::move(m_bandsUsed); // a Band nothing follows starts from silence when it's followed again
    m_bandsUsed.clear();
    m_sources = nullptr;
}

auto SceneAudio::AudioOf(const model::Graph& graph, const model::Node* node, int depth) -> std::optional<std::span<const float>>
{
    if (node == nullptr || depth > static_cast<int>(graph.nodes.size()))
        return std::nullopt; // nothing wired in, or a loop (ValidateGraph refuses those)
    if (node->type == model::NodeType::AudioIn && std::holds_alternative<model::AudioInParams>(node->params))
    {
        const auto heard = (*m_sources)(model::ParamsOf<model::AudioInParams>(*node));
        NoteLevel(*node, heard);
        return heard;
    }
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
    NoteLevel(*node, out);
    return std::span<const float>(out);
}

void SceneAudio::NoteLevel(const model::Node& node, std::span<const float> audio)
{
    if (m_audioLevels.contains(node.id))
        return;

    double sum = 0.0;
    for (const float sample : audio)
        sum += static_cast<double>(sample) * sample;

    const double mean = audio.empty() ? 0.0 : sum / static_cast<double>(audio.size());
    m_audioLevels[node.id] = static_cast<float>(std::sqrt(mean));
}

auto SceneAudio::Levels() const -> std::map<std::string, float>
{
    std::map<std::string, float> levels = m_audioLevels;
    for (const auto& [id, follower] : m_followers)
        levels[id] = follower.Level();
    return levels;
}

} // namespace gv::engine
