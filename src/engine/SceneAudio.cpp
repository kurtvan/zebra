// One scene's audio nodes, tick by tick: Bands filter, Envelopes and Beats follow what's wired into
// them, and presets hear theirs.

#include "engine/SceneAudio.hpp"

#include "common/log.hpp"
#include "engine/BeatPulse.hpp"

#include <algorithm>
#include <cmath>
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
    m_audioLevels.clear();
    m_beatValues.clear();

    std::map<std::string, EnvelopeFollower> followers; // only the nodes still there
    std::map<std::string, BeatTracker> beats;

    for (const auto& node : graph.nodes)
    {
        const bool isPreset = node.type == model::NodeType::MilkdropPreset;
        const bool isEnvelope = node.type == model::NodeType::Envelope &&
                                std::holds_alternative<model::EnvelopeParams>(node.params);
        const bool isBeat = node.type == model::NodeType::Beat &&
                            std::holds_alternative<model::BeatParams>(node.params);

        if (isPreset)
            m_presets[node.id] = AudioOf(graph, graph.Upstream(node.id, model::kPresetAudioInput), 0);

        if (isEnvelope)
            followers[node.id] = FollowEnvelope(graph, node);

        if (isBeat)
            beats[node.id] = FollowBeat(graph, node);
    }

    m_followers = std::move(followers);
    m_beats = std::move(beats);
    std::erase_if(m_locked, [&](const auto& beat) { return !m_beats.contains(beat.first); });
    m_bands = std::move(m_bandsUsed); // a Band nothing follows starts from silence when it's followed again
    m_bandsUsed.clear();
    m_sources = nullptr;
}

auto SceneAudio::FollowEnvelope(const model::Graph& graph, const model::Node& node)
    -> EnvelopeFollower
{
    EnvelopeFollower follower = m_followers[node.id];
    const auto moved = model::ModulatedNode(graph, node, *m_signals);
    const auto audio = AudioOf(graph, graph.Upstream(node.id, 0), 0);

    follower.SetParams(model::ParamsOf<model::EnvelopeParams>(moved));

    if (!audio)
    {
        follower.Reset();
        return follower;
    }

    follower.Process(*audio, m_sampleRate);
    return follower;
}

auto SceneAudio::FollowBeat(const model::Graph& graph, const model::Node& node) -> BeatTracker
{
    BeatTracker tracker = std::move(m_beats[node.id]);
    const auto audio = AudioOf(graph, graph.Upstream(node.id, 0), 0);

    if (!audio)
    {
        tracker.Reset();
        m_locked.erase(node.id);
        NoteBeatValues(node, {}, BeatState{});
        return tracker;
    }

    const auto moved = model::ModulatedNode(graph, node, *m_signals);
    const auto& params = model::ParamsOf<model::BeatParams>(moved);
    const auto ownLeadMs = params.measuredLead ? std::nullopt : std::optional(params.leadMs);

    tracker.Listen(*audio, m_sampleRate);

    const BeatState state = tracker.StateAhead(LeadSeconds(ownLeadMs, m_audioLatencyMs));
    NoteLockChange(node, tracker, state);
    NoteBeatValues(node, params, state);
    return tracker;
}

void SceneAudio::NoteBeatValues(const model::Node& node,
                                const model::BeatParams& params,
                                const BeatState& state)
{
    const PulseSettings pulse{params.shape, params.decayBeats, params.followStrength};

    m_beatValues[model::SignalKey(node.id, model::kBeatPulseOutput)] = PulseValue(pulse, state);
    m_beatValues[model::SignalKey(node.id, model::kBeatPhaseOutput)] =
        static_cast<float>(state.phase);
    m_beatValues[model::SignalKey(node.id, model::kBeatTempoOutput)] = TempoValue(state);
    m_beatValues[model::SignalKey(node.id, model::kBeatBpmLevel)] = static_cast<float>(state.bpm);
    m_beatValues[model::SignalKey(node.id, model::kBeatLockedLevel)] = state.locked ? 1.f : 0.f;
}

void SceneAudio::NoteLockChange(const model::Node& node,
                                const BeatTracker& tracker,
                                const BeatState& state)
{
    bool& wasLocked = m_locked[node.id];

    if (state.locked == wasLocked)
        return;

    wasLocked = state.locked;

    if (state.locked)
    {
        GV_LOG_INFO("beat", "%s locked at %.1f BPM after %.1f s of audio", node.id.c_str(),
                    state.bpm, tracker.SecondsHeard());
        return;
    }

    GV_LOG_INFO("beat", "%s lost the beat after %.1f s of audio; holding %.1f BPM", node.id.c_str(),
                tracker.SecondsHeard(), state.bpm);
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
    levels.insert(m_beatValues.begin(), m_beatValues.end());

    for (const auto& [id, follower] : m_followers)
        levels[id] = follower.Level();

    return levels;
}

} // namespace gv::engine
