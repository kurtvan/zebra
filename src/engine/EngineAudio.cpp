// The audio and numbers each scene follows: what LFOs and maths nodes read (and the beats LFOs
// count of a Beat's tempo), every scene's Bands and Envelopes, and what each preset's Audio input
// hears this tick (plus the live scene's beat hit).

#include "engine/Engine.hpp"

#include "engine/EngineShared.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace gv::engine {

namespace {

/// How long a live input may hand over nothing before the scenes hear silence instead.
constexpr double kInputPauseSeconds = 0.25;

/// `samples` as a chunk: `pcm` itself when they are its samples, else a copy.
auto ChunkOf(const PcmChunk& pcm, std::span<const float> samples) -> PcmChunk
{
    if (samples.data() == pcm->data())
        return pcm;

    return std::make_shared<const std::vector<float>>(samples.begin(), samples.end());
}

/// `chunk` with `hit` added to it, as far as both go.
auto MixedWithHit(const std::vector<float>& chunk, const std::vector<float>& hit) -> PcmChunk
{
    auto mixed = std::make_shared<std::vector<float>>(chunk);

    for (size_t s = 0; s < mixed->size() && s < hit.size(); ++s)
        (*mixed)[s] += hit[s];

    return mixed;
}

/// What the presets hear this tick, gathered preset by preset (Engine::HeardAudioNow).
struct PresetHearing
{
    const PcmChunk& pcm; //!< This tick's audio (silence without any).
    bool input{false};   //!< There was input audio this tick.
    HeardAudio heard;
    HeardAudio live;  //!< The live scene's, with the hit.
    PcmChunk silence; //!< Shared by every preset with nothing wired; made when first needed.

    /// Preset `key` hears `samples` (nullopt: nothing wired), and `hit` mixed in on the live lane
    /// unless `hit` is null.
    void Hear(const std::string& key,
              const std::optional<std::span<const float>>& samples,
              const std::vector<float>* hit)
    {
        // Nothing wired: silence, so it doesn't go on with the last audio it heard.
        if (!samples)
        {
            if (input)
                heard[key] = Silence();

            return;
        }

        const PcmChunk chunk = ChunkOf(pcm, *samples);

        if (input)
            heard[key] = chunk;

        if (hit != nullptr)
            live[key] = MixedWithHit(*chunk, *hit);
    }

    auto Silence() -> PcmChunk
    {
        if (!silence)
            silence = std::make_shared<const std::vector<float>>(pcm->size(), 0.f);

        return silence;
    }
};

} // namespace

auto Engine::SignalInputsNow(int scene) const -> model::SignalInputs
{
    model::SignalInputs inputs;
    const bool clockRunning = m_clock.receiving && m_clock.running;

    if (clockRunning)
        inputs.beats =
            static_cast<double>(SongPulses(m_clock)) / static_cast<double>(kPulsesPerBeat);

    inputs.seconds = m_now;

    if (!HasScene(scene))
        return inputs;

    const std::string& id = m_performance.scenes[static_cast<size_t>(scene)].id;
    const auto audio = m_sceneAudio.find(id);
    const auto last = m_lastSignals.find(id);
    const auto lfoBeats = m_lfoBeats.find(id);

    if (audio != m_sceneAudio.end())
        inputs.levels = audio->second.Levels();

    if (lfoBeats != m_lfoBeats.end())
        lfoBeats->second.AddLevelsTo(inputs.levels);

    if (last != m_lastSignals.end())
        inputs.previous = last->second;

    m_smoothGlides.AddTo(id, inputs);
    m_speedPlaces.AddTo(id, inputs);
    return inputs;
}

auto Engine::LiveSceneSignals() const -> model::SignalValues
{
    GV_ZONE("Engine: live signals (modulation)");
    const int live = m_pool.LiveScene();

    if (!HasScene(live))
        return {};

    const auto& graph = m_performance.scenes[static_cast<size_t>(live)].graph;
    return model::EvaluateSignals(graph, SignalInputsNow(live));
}

auto Engine::TakeInputAudio(const float* samples, size_t frames, float gain) -> PcmChunk
{
    if (frames == 0)
        return nullptr;

    auto buffer = std::make_shared<std::vector<float>>(samples, samples + frames * 2);
    double sum = 0.0;

    for (auto& value : *buffer)
    {
        value *= gain;
        sum += static_cast<double>(value) * value;
    }

    m_audioLevel = static_cast<float>(std::sqrt(sum / static_cast<double>(buffer->size())));
    m_lastInputAt = m_now;
    return buffer;
}

/// A live input hands its audio over in buffers that needn't match the ticks: a tick between two
/// hears nothing rather than silence, which would cut a gap into the input's audio (a Beat node
/// would hear a slower tempo, and an onset at each gap).
auto Engine::SilenceForTick(const EngineClock& clock) const -> PcmChunk
{
    const bool inputArriving = clock.IsLive() && m_now - m_lastInputAt < kInputPauseSeconds;

    if (inputArriving)
        return std::make_shared<const std::vector<float>>();

    const bool stepped = !clock.IsLive() && clock.Delta() > 0.0;
    const size_t frames = stepped ? static_cast<size_t>(std::llround(clock.Delta() * m_sampleRate))
                                  : static_cast<size_t>(m_sampleRate / 60);

    return std::make_shared<const std::vector<float>>(frames * 2, 0.f);
}

void Engine::FeedAudioToScenes(const std::vector<float>& pcm, const TrackAudio* tracks)
{
    m_sources.Begin(pcm, m_sampleRate, tracks);
    const SceneAudio::Sources sources = [this](const model::AudioInParams& params) {
        return m_sources.For(params);
    };

    // What moves each scene's Band and Envelope settings: its numbers as of the last tick's levels.
    std::vector<model::SignalValues> signals;

    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        const auto& graph = m_performance.scenes[static_cast<size_t>(i)].graph;
        signals.push_back(model::EvaluateSignals(graph, SignalInputsNow(i)));
    }

    std::map<std::string, SceneAudio> kept; // only the scenes still there
    std::map<std::string, model::SignalValues> last;

    for (size_t i = 0; i < m_performance.scenes.size(); ++i)
    {
        const auto& scene = m_performance.scenes[i];
        SceneAudio& audio = kept[scene.id] = std::move(m_sceneAudio[scene.id]);
        audio.SetAudioLatency(m_audioLatencyMs);
        audio.Process(scene.graph, sources, m_sampleRate, signals[i]);
        last[scene.id] = std::move(signals[i]);
    }

    m_sceneAudio = std::move(kept);
    m_lastSignals = std::move(last);
}

void Engine::CountLfoBeats(double seconds)
{
    std::map<std::string, LfoBeatCounter> kept; // only the scenes still there

    for (const auto& scene : m_performance.scenes)
    {
        LfoBeatCounter& counter = kept[scene.id] = std::move(m_lfoBeats[scene.id]);
        const auto signals = m_lastSignals.find(scene.id);

        if (signals != m_lastSignals.end())
            counter.Advance(scene.graph, signals->second, seconds);
    }

    m_lfoBeats = std::move(kept);
}

auto Engine::LiveSceneWith(model::NodeType type) const -> const model::Scene*
{
    const int live = m_pool.LiveScene();

    if (!HasScene(live))
        return nullptr;

    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    const bool hasOne = std::ranges::any_of(
        scene.graph.nodes, [&](const model::Node& node) { return node.type == type; });

    return hasOne ? &scene : nullptr;
}

void Engine::AdvanceSmoothGlides()
{
    const model::Scene* scene = LiveSceneWith(model::NodeType::Smooth);

    if (scene == nullptr) // most shows: don't gather the numbers for nothing
    {
        m_smoothGlides = {};
        return;
    }

    m_smoothGlides.Advance(scene->id, scene->graph, SignalInputsNow(m_pool.LiveScene()));
}

void Engine::AdvanceSpeedPlaces()
{
    const model::Scene* scene = LiveSceneWith(model::NodeType::Speed);

    if (scene == nullptr)
    {
        m_speedPlaces = {};
        return;
    }

    m_speedPlaces.Advance(scene->id, scene->graph, SignalInputsNow(m_pool.LiveScene()));
}

void Engine::StepBeatHitClock()
{
    // Beat hits: a transient on the clock's beats, mixed into what the live scene's presets hear
    // through their wires.
    const int live = m_pool.LiveScene();
    const model::BeatHit* beatHit =
        HasScene(live) ? &m_performance.scenes[static_cast<size_t>(live)].beatHit : nullptr;
    const bool hitsOn = beatHit != nullptr && beatHit->enabled;

    if (!hitsOn)
    {
        m_beatHitClock.Reset();
        m_beatHitSynth.Stop();
        return;
    }

    const bool onBeat = m_beatHitClock.Advance(m_clock, BeatHitInterval(beatHit->every));

    if (onBeat)
        m_beatHitSynth.Trigger(beatHit->sound, beatHit->strength);
}

auto Engine::BeatHitForTick(size_t sampleCount) -> std::vector<float>
{
    StepBeatHitClock();

    if (!m_beatHitSynth.Active())
        return {};

    // Without input audio this frame, the hit goes into a frame's worth of silence.
    std::vector<float> hit(sampleCount, 0.f);
    m_beatHitSynth.MixInto(hit.data(), hit.size() / 2, m_sampleRate);
    return hit;
}

auto Engine::HeardAudioNow(const PcmChunk& pcm, bool input, const std::vector<float>& hit) const
    -> std::pair<HeardAudio, HeardAudio>
{
    PresetHearing hearing{pcm, input};
    const int liveScene = m_pool.LiveScene();

    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(i)];
        const auto audio = m_sceneAudio.find(scene.id);

        if (audio == m_sceneAudio.end())
            continue;

        const bool mixesHit = i == liveScene && !hit.empty();
        const std::vector<float>* sceneHit = mixesHit ? &hit : nullptr;

        for (const auto& [preset, samples] : audio->second.PresetAudio())
            hearing.Hear(AudioKey(scene.id, preset), samples, sceneHit);
    }

    return {std::move(hearing.heard), std::move(hearing.live)};
}

} // namespace gv::engine
