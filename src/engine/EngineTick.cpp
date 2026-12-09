// One output frame (Tick): lane events in, audio and signals out to every lane. Also running the
// scene pool's commands on the lanes, what the lanes report back, and the end of a cut's handover.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

void Engine::ApplyLaneEvents()
{
    std::deque<LaneEvent> events;
    {
        std::lock_guard<std::mutex> lock(m_eventMutex);
        events.swap(m_events);
    }
    for (const auto& event : events)
        HandleEvent(event);
}

void Engine::Tick(const EngineClock& clock, const float* samples, size_t frames, float gain, const TrackAudio* tracks)
{
    m_now = clock.Seconds();
    ApplyLaneEvents();

    PcmChunk chunk;
    if (frames > 0)
    {
        auto buffer = std::make_shared<std::vector<float>>(samples, samples + frames * 2);
        double sum = 0.0;
        for (auto& value : *buffer)
        {
            value *= gain;
            sum += static_cast<double>(value) * value;
        }
        m_audioLevel = static_cast<float>(std::sqrt(sum / static_cast<double>(buffer->size())));
        chunk = std::move(buffer);
    }

    // Without input audio this frame, the audio nodes follow a frame's worth of silence: a 60th of a second live,
    // the clock's step when stepped.
    const size_t silence = clock.IsLive() || clock.Delta() <= 0.0 ? static_cast<size_t>(m_sampleRate / 60)
                                                                    : static_cast<size_t>(std::llround(clock.Delta() * m_sampleRate));
    const PcmChunk pcm = chunk ? chunk : std::make_shared<const std::vector<float>>(silence * 2, 0.f);
    FollowAudio(*pcm, tracks);
    UpdateSwitchers();
    ReloadChangedShaders();
    if (m_videoProvider != nullptr)
        m_videoProvider->BeginFrame(Needs());

    // Beat hits: a transient on the clock's beats, mixed into what the live scene's presets hear through their wires.
    const int liveScene = m_pool.LiveScene();
    const model::BeatHit* beatHit =
        liveScene >= 0 && liveScene < static_cast<int>(m_performance.scenes.size()) ? &m_performance.scenes[static_cast<size_t>(liveScene)].beatHit : nullptr;
    if (beatHit != nullptr && beatHit->enabled)
    {
        if (m_beatHitClock.Advance(m_clock, BeatHitInterval(beatHit->every)))
            m_beatHitSynth.Trigger(beatHit->sound, beatHit->strength);
    }
    else
    {
        m_beatHitClock.Reset();
        m_beatHitSynth.Stop();
    }
    std::vector<float> hit;
    if (m_beatHitSynth.Active())
    {
        // Without input audio this frame, the hit goes into a frame's worth of silence.
        hit.assign(pcm->size(), 0.f);
        m_beatHitSynth.MixInto(hit.data(), hit.size() / 2, m_sampleRate);
    }
    // Without input audio (live, or the timeline's) and a hit, the presets hear nothing new (they aren't fed silence).
    const auto [heard, liveHeard] = HeardAudioNow(pcm, chunk != nullptr || m_sources.TracksPlaying(), hit);

    // Video for the live scene and, during a handover, the outgoing one; other lanes only take PCM.
    for (int i = 0; i < static_cast<int>(m_lanes.size()); ++i)
    {
        VideoFrame video;
        if (m_videoProvider != nullptr)
        {
            if (i == m_liveLane && liveScene >= 0 && !m_livePlan.sourceNode.empty())
                video = m_videoProvider->FrameFor(m_livePlan.source);
            else if (i == m_handover.lane && m_handover.video)
                video = m_videoProvider->FrameFor(m_handover.video->source);
        }
        model::SignalValues signals;
        if (i == m_liveLane && liveScene >= 0 && liveScene < static_cast<int>(m_performance.scenes.size()))
            signals = model::EvaluateSignals(m_performance.scenes[static_cast<size_t>(liveScene)].graph, SignalInputsNow(liveScene));
        HeardAudio audio = heard;
        if (i == m_liveLane)
        {
            for (const auto& [key, mixed] : liveHeard)
                audio[key] = mixed;
        }
        m_lanes[static_cast<size_t>(i)]->Tick(std::move(audio), m_tick, video, std::move(signals), m_now);
    }

    // Once a scene has been live for half a second, its lane's average render time replaces the
    // (noisy, single-frame) warm-up estimate.
    const int live = m_pool.LiveScene();
    if (live >= 0)
    {
        m_liveTicksByScene[live]++;
    }
    // Measured by the entry on screen, whatever it draws.
    if (m_liveLane >= 0 && live >= 0 && live < static_cast<int>(m_performance.scenes.size()) && m_tick - m_lastActivateTick > 30)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
        const int item = CurrentItem(live);
        const auto& lane = *m_lanes[static_cast<size_t>(m_liveLane)];
        const double ms = std::max(lane.LiveRenderMs(), lane.LiveGpuMs());
        if (m_measurements.Measured(Measurements::EntryKey(scene.id, item), ms, true, LonePreset(scene, item))) // once per entry while live
        {
            GV_LOG_WARN(kLogCategory, "heavy scene live: %.0f ms/frame, can't reach 60 fps: %s (%s)", ms, scene.DisplayName().c_str(),
                        EntryContents(scene, item).c_str());
        }
    }
    m_tick++;
}

void Engine::Execute(std::vector<PoolCommand> commands)
{
    for (size_t i = 0; i < commands.size(); ++i)
    {
        const auto command = commands[i];
        if (command.lane < 0 || command.lane >= static_cast<int>(m_lanes.size()))
        {
            continue;
        }
        Lane& lane = *m_lanes[static_cast<size_t>(command.lane)];
        switch (command.type)
        {
            case PoolCommand::Type::Prepare:
            {
                const auto& scene = m_performance.scenes[static_cast<size_t>(command.scene)];
                const auto presets = scene.Presets();
                const int item = std::clamp(command.item, 0, static_cast<int>(presets.size()) - 1);
                LanePlan plan = PlanFor(command.scene, scene, command.item);
                Preparing& preparing = m_preparing[command.instance];
                preparing = {scene.id, item, {}};
                if (!plan.presetNode.empty())
                    preparing.presets.emplace_back(plan.presetNode, presets[static_cast<size_t>(item)].string());
                for (const auto& step : plan.chain)
                    preparing.presets.emplace_back(step.presetNode, step.presetPath);
                lane.Prepare(command.instance, command.scene, presets[static_cast<size_t>(item)].string(), std::move(plan), command.priority);
            }
                break;
            case PoolCommand::Type::Release:
                if (command.instance == m_liveInstance)
                {
                    // The scene being left: it keeps rendering until the next one's first frame is presented.
                    // (The scene itself may be gone: deleted while live.)
                    m_handoverRelease = {command.lane, command.instance, command.scene, m_liveVideo};
                    break;
                }
                lane.Release(command.instance);
                m_preparing.erase(command.instance);
                break;
            case PoolCommand::Type::Activate: {
                FinishHandover(); // a cut during a handover: the older scene stops now
                if (m_handoverRelease.instance != 0 && m_handoverRelease.lane != command.lane)
                {
                    m_handover = m_handoverRelease; // keeps rendering on its own lane
                }
                else if (m_handoverRelease.instance != 0)
                {
                    // Same lane: it can only render one instance, so no handover.
                    lane.Release(m_handoverRelease.instance);
                }
                m_handoverRelease = {};
                lane.SetLive(command.instance);
                m_lastActivateTick = m_tick;
                m_measurements.EnteredLive();
                m_liveLane = command.lane;
                m_liveInstance = command.instance;
                GV_LOG_INFO(kLogCategory, "scene %d (%s) live on lane %d", command.scene,
                            m_performance.scenes[static_cast<size_t>(command.scene)].DisplayName().c_str(), command.lane);

                // The live lane must only render: move its queued preparation work elsewhere.
                auto [prepares, warms] = lane.CancelQueued();
                for (const auto& [scene, path] : warms)
                {
                    QueueWarm(scene, path, command.lane);
                }
                if (!prepares.empty())
                {
                    auto replanned = m_pool.OnCancelled(prepares);
                    commands.insert(commands.end(), replanned.begin(), replanned.end());
                }
                break;
            }
        }
    }
}

void Engine::HandleEvent(const LaneEvent& event)
{
    if (event.type == LaneEvent::Type::ShaderCompiled)
    {
        m_measurements.ShaderCompiled(event.shaderPath, event.ok ? std::string() : event.error);
        return;
    }
    if (event.type == LaneEvent::Type::Warmed)
    {
        // A preset file loaded on its own.
        if (!event.ok)
            m_measurements.NodeLoaded({}, {}, event.presetPath, event.error);
        else if (m_measurements.Warmed(event.presetPath, event.frameMs))
            GV_LOG_WARN(kLogCategory, "heavy preset (%.0f ms/frame, can't reach 60 fps): %s", event.frameMs, event.presetPath.c_str());
        m_warmDone++;
        if (m_warmDone == m_warmTotal)
        {
            GV_LOG_INFO(kLogCategory, "pre-warm finished (%d presets)", m_warmTotal);
        }
        return;
    }

    // A scene's entry, whatever it draws: measured by entry, its errors on the node that failed.
    if (const auto it = m_preparing.find(event.instance); it != m_preparing.end())
    {
        const Preparing& preparing = it->second;
        if (!event.ok)
        {
            m_measurements.NodeLoaded(preparing.scene, event.node, event.presetPath, event.error);
        }
        else
        {
            for (const auto& [node, file] : preparing.presets)
                m_measurements.NodeLoaded(preparing.scene, node, file);
            const std::string lone = preparing.presets.size() == 1 ? preparing.presets.front().second : std::string();
            const auto scene = std::find_if(m_performance.scenes.begin(), m_performance.scenes.end(),
                                            [&](const model::Scene& s) { return s.id == preparing.scene; });
            if (m_measurements.Measured(Measurements::EntryKey(preparing.scene, preparing.item), event.frameMs, false, lone) &&
                scene != m_performance.scenes.end())
                GV_LOG_WARN(kLogCategory, "heavy scene (%.0f ms/frame, can't reach 60 fps): %s (%s)", event.frameMs,
                            scene->DisplayName().c_str(), EntryContents(*scene, preparing.item).c_str());
        }
        m_preparing.erase(it);
    }
    Execute(m_pool.OnPrepared(event.instance, event.ok));
}

void Engine::FinishHandover()
{
    if (m_handover.instance == 0)
    {
        return;
    }
    Lane& lane = *m_lanes[static_cast<size_t>(m_handover.lane)];
    lane.SetLive(0);
    lane.Release(m_handover.instance);
    m_handover = {};
}

} // namespace gv::engine
