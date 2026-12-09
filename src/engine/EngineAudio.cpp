// The audio and numbers each scene follows: what LFOs and maths nodes read, every scene's Bands and
// Envelopes, and what each preset's Audio input hears this tick (plus the live scene's beat hit).

#include "engine/Engine.hpp"

#include "engine/BeatGrid.hpp"

namespace gv::engine {

auto Engine::SignalInputsNow(int scene) const -> model::SignalInputs
{
    model::SignalInputs inputs;
    if (m_clock.receiving && m_clock.running)
        inputs.beats = static_cast<double>(m_clock.positionKnown ? m_clock.songPulses : m_clock.totalPulses) / static_cast<double>(kPulsesPerBeat);
    inputs.seconds = m_now;
    if (scene >= 0 && scene < static_cast<int>(m_performance.scenes.size()))
    {
        if (const auto it = m_sceneAudio.find(m_performance.scenes[static_cast<size_t>(scene)].id); it != m_sceneAudio.end())
            inputs.levels = it->second.Levels();
        if (const auto it = m_lastSignals.find(m_performance.scenes[static_cast<size_t>(scene)].id); it != m_lastSignals.end())
            inputs.previous = it->second;
    }
    return inputs;
}

void Engine::FollowAudio(const std::vector<float>& pcm, const TrackAudio* tracks)
{
    m_sources.Begin(pcm, m_sampleRate, tracks);
    const SceneAudio::Sources sources = [this](const model::AudioInParams& params) { return m_sources.For(params); };
    // What moves each scene's Band and Envelope settings: its numbers as of the last tick's levels.
    std::vector<model::SignalValues> signals;
    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
        signals.push_back(model::EvaluateSignals(m_performance.scenes[static_cast<size_t>(i)].graph, SignalInputsNow(i)));
    std::map<std::string, SceneAudio> kept; // only the scenes still there
    std::map<std::string, model::SignalValues> last;
    for (size_t i = 0; i < m_performance.scenes.size(); ++i)
    {
        const auto& scene = m_performance.scenes[i];
        SceneAudio& audio = kept[scene.id] = std::move(m_sceneAudio[scene.id]);
        audio.Process(scene.graph, sources, m_sampleRate, signals[i]);
        last[scene.id] = std::move(signals[i]);
    }
    m_sceneAudio = std::move(kept);
    m_lastSignals = std::move(last);
}

auto Engine::HeardAudioNow(const PcmChunk& pcm, bool input, const std::vector<float>& hit) const -> std::pair<HeardAudio, HeardAudio>
{
    HeardAudio heard;
    HeardAudio live; // the live scene's, with the hit
    const int liveScene = m_pool.LiveScene();
    PcmChunk silence;
    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(i)];
        const auto audio = m_sceneAudio.find(scene.id);
        if (audio == m_sceneAudio.end())
            continue;
        for (const auto& [preset, samples] : audio->second.PresetAudio())
        {
            const std::string key = AudioKey(scene.id, preset);
            if (!samples)
            {
                // Nothing wired: silence, so it doesn't go on with the last audio it heard.
                if (input)
                    heard[key] = silence ? silence : (silence = std::make_shared<const std::vector<float>>(pcm->size(), 0.f));
                continue;
            }
            const PcmChunk chunk = samples->data() == pcm->data() ? pcm : std::make_shared<const std::vector<float>>(samples->begin(), samples->end());
            if (input)
                heard[key] = chunk;
            if (i == liveScene && !hit.empty())
            {
                auto mixed = std::make_shared<std::vector<float>>(*chunk);
                for (size_t s = 0; s < mixed->size() && s < hit.size(); ++s)
                    (*mixed)[s] += hit[s];
                live[key] = std::move(mixed);
            }
        }
    }
    return {std::move(heard), std::move(live)};
}

} // namespace gv::engine
