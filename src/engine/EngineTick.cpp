// One output frame (Tick): lane events in, audio and signals out to every lane. Also running the
// scene pool's commands on the lanes, what the lanes report back, and the end of a cut's handover.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"

#include <algorithm>

namespace gv::engine {

void Engine::Tick(const EngineClock& clock,
                  const float* samples,
                  size_t frames,
                  float gain,
                  const TrackAudio* tracks,
                  std::uint64_t samplesArrivedNs)
{
    m_now = clock.Seconds();
    profiler::RunInZone("Engine: lane events", [this] { ApplyLaneEvents(); });

    const PcmChunk input = TakeInputAudio(samples, frames, gain);
    m_tickStamps = {profiler::NowNs(), input ? samplesArrivedNs : 0};
    const PcmChunk pcm = input ? input : SilenceForTick(clock);
    profiler::RunInZone("Engine: audio to scenes", [&] { FeedAudioToScenes(*pcm, tracks); });
    CountLfoBeats(clock.Delta());
    profiler::RunInZone("Engine: switchers", [this] { StepLiveSwitchers(); });
    profiler::RunInZone("Engine: reload changed shaders", [this] { ReloadChangedShaders(); });
    profiler::RunInZone("Engine: video sources", [this] { ChooseVideosToPlay(); });

    const std::vector<float> hit = BeatHitForTick(pcm->size());
    // Without input audio (live, or the timeline's) and a hit, the presets hear nothing new (they
    // aren't fed silence).
    const bool heardInput = input != nullptr || m_sources.TracksPlaying();
    const auto [heard, liveHeard] = HeardAudioNow(pcm, heardInput, hit);
    profiler::RunInZone("Engine: hand ticks to lanes", [&] { TickLanes(heard, liveHeard); });

    MeasureLiveEntry();
    ReportCostliestNodes();
    m_tick++;
}

/// Tells the video sources which videos play, wait or stop this tick.
void Engine::ChooseVideosToPlay()
{
    if (m_videoProvider == nullptr)
        return;

    m_videoProvider->BeginFrame(VideoNeedsNow());
}

void Engine::TickLanes(const HeardAudio& heard, const HeardAudio& liveHeard)
{
    for (int i = 0; i < static_cast<int>(m_lanes.size()); ++i)
    {
        const bool isLiveLane = i == m_liveLane;
        const bool fadesOut = m_handover.fades && i == m_handover.lane;
        const bool showsLiveScene = isLiveLane || fadesOut;
        const VideoFrame video = VideoFrameForLane(i);
        HeardAudio audio = heard;

        if (showsLiveScene)
        {
            for (const auto& [key, mixed] : liveHeard)
                audio[key] = mixed;
        }

        Lane& lane = *m_lanes[static_cast<size_t>(i)];
        lane.Tick(std::move(audio), m_tick, video, SignalsForLane(i), m_now, m_tickStamps,
                  FadingVideoFrameForLane(i));
    }
}

auto Engine::SignalsForLane(int lane) const -> model::SignalValues
{
    const bool isOutgoing = m_handover.instance != 0 && lane == m_handover.lane;
    const bool showsLiveScene = lane == m_liveLane || (isOutgoing && m_handover.fades);

    if (showsLiveScene)
    {
        model::SignalValues signals = LiveSceneSignals();
        AddFadeSignals(signals);
        return signals;
    }

    // A scene that was left: its switchers have stopped, so a fade in it stays where it was.
    return isOutgoing ? m_handover.fadeSignals : model::SignalValues{};
}

auto Engine::VideoFrameForLane(int lane) -> VideoFrame
{
    // Video for the live scene and, during a handover, the outgoing one; other lanes only take PCM.
    if (m_videoProvider == nullptr)
        return {};

    const bool liveShowsVideo =
        lane == m_liveLane && m_pool.LiveScene() >= 0 && !m_liveProgram.sourceNode.empty();

    if (liveShowsVideo)
        return TakeLiveVideoFrame(m_liveProgram.source);

    const bool outgoingShowsVideo = lane == m_handover.lane && m_handover.video.has_value();

    if (outgoingShowsVideo)
        return m_videoProvider->FrameFor(m_handover.video->source);

    return {};
}

auto Engine::FadingVideoFrameForLane(int lane) -> VideoFrame
{
    const bool isOutgoing = m_handover.instance != 0 && lane == m_handover.lane;
    const bool isOnScreen = lane == m_liveLane || isOutgoing;

    if (m_videoProvider == nullptr || !isOnScreen)
        return {};

    const std::optional<VideoUse>& video = isOutgoing ? m_handover.fadingVideo : m_fadingVideo;
    return video ? m_videoProvider->FrameFor(video->source) : VideoFrame{};
}

void Engine::RunPoolCommands(std::vector<PoolCommand> commands)
{
    // Activating can add commands to the end, so this walks by index.
    for (size_t i = 0; i < commands.size(); ++i)
    {
        const auto command = commands[i];
        const bool laneExists =
            command.lane >= 0 && command.lane < static_cast<int>(m_lanes.size());

        if (!laneExists)
            continue;

        switch (command.type)
        {
            case PoolCommand::Type::Prepare:
                PrepareOnLane(command);
                break;

            case PoolCommand::Type::Release:
                ReleaseFromLane(command);
                break;

            case PoolCommand::Type::Activate: {
                const auto replanned = ActivateOnLane(command);
                commands.insert(commands.end(), replanned.begin(), replanned.end());
                break;
            }
        }
    }
}

void Engine::PrepareOnLane(const PoolCommand& command)
{
    const auto& scene = m_performance.scenes[static_cast<size_t>(command.scene)];
    const auto presets = scene.Presets();
    const int item = std::clamp(command.item, 0, static_cast<int>(presets.size()) - 1);
    const std::string presetPath = presets[static_cast<size_t>(item)].string();
    LanePlan plan = PlanFor(command.scene, scene, command.item);

    Preparing& preparing = m_preparing[command.instance];
    preparing = {scene.id, item, {}};

    if (!plan.presetNode.empty())
        preparing.presets.emplace_back(plan.presetNode, presetPath);

    for (const auto& step : plan.chain)
        preparing.presets.emplace_back(step.presetNode, step.presetPath);

    Lane& lane = *m_lanes[static_cast<size_t>(command.lane)];
    lane.Prepare(command.instance, command.scene, presetPath, std::move(plan), command.priority);
}

void Engine::ReleaseFromLane(const PoolCommand& command)
{
    if (command.instance == m_liveInstance)
    {
        // The scene being left: it keeps rendering until the next one's first frame is presented.
        // (The scene itself may be gone: deleted while live.)
        m_handoverRelease = {.lane = command.lane,
                             .instance = command.instance,
                             .scene = command.scene,
                             .video = m_liveVideo,
                             .fadingVideo = m_fadingVideo};
        AddFadeSignals(m_handoverRelease.fadeSignals);
        return;
    }

    m_lanes[static_cast<size_t>(command.lane)]->Release(command.instance);
    m_preparing.erase(command.instance);
}

auto Engine::ActivateOnLane(const PoolCommand& command) -> std::vector<PoolCommand>
{
    FinishHandover(); // a cut during a handover: the older scene stops now
    HandOverOutgoingScene(command.lane);

    m_lanes[static_cast<size_t>(command.lane)]->SetLive(command.instance);
    m_lastActivateTick = m_tick;
    m_measurements.EnteredLive();
    m_liveLane = command.lane;
    m_liveInstance = command.instance;
    GV_LOG_INFO(kLogCategory, "scene %d (%s) live on lane %d", command.scene,
                m_performance.scenes[static_cast<size_t>(command.scene)].DisplayName().c_str(),
                command.lane);

    return MovePreparationOffLane(command.lane);
}

void Engine::HandOverOutgoingScene(int lane)
{
    const LaneInstance outgoing = std::exchange(m_handoverRelease, LaneInstance{});

    if (outgoing.instance == 0)
        return;

    if (outgoing.lane != lane)
    {
        m_handover = outgoing; // keeps rendering on its own lane
        return;
    }

    // Same lane: it can only render one instance, so no handover.
    m_lanes[static_cast<size_t>(lane)]->Release(outgoing.instance);
}

auto Engine::MovePreparationOffLane(int lane) -> std::vector<PoolCommand>
{
    auto [prepares, warms] = m_lanes[static_cast<size_t>(lane)]->CancelQueued();

    for (const auto& [scene, path] : warms)
        QueueWarm(scene, path, lane);

    if (prepares.empty())
        return {};

    return m_pool.OnCancelled(prepares);
}

void Engine::ApplyLaneEvents()
{
    std::deque<LaneEvent> events;

    {
        std::lock_guard<std::mutex> lock(m_eventMutex);
        events.swap(m_events);
    }

    for (const auto& event : events)
        ApplyLaneEvent(event);
}

void Engine::ApplyLaneEvent(const LaneEvent& event)
{
    if (event.type == LaneEvent::Type::ShaderCompiled)
    {
        const std::string error = event.ok ? std::string() : event.error;
        m_measurements.ShaderCompiled(event.shaderPath, error);
        return;
    }

    if (event.type == LaneEvent::Type::Warmed)
    {
        CountWarmedPreset(event);
        return;
    }

    MeasurePreparedEntry(event);
    RunPoolCommands(m_pool.OnPrepared(event.instance, event.ok));
}

void Engine::CountWarmedPreset(const LaneEvent& event)
{
    // A preset file loaded on its own.
    if (event.ok)
        MeasureWarmedPreset(event);
    else
        m_measurements.NodeLoaded({}, {}, event.presetPath, event.error);

    m_warmDone++;
    const bool allWarmed = m_warmDone == m_warmTotal;

    if (allWarmed)
        GV_LOG_INFO(kLogCategory, "pre-warm finished (%d presets)", m_warmTotal);
}

void Engine::FinishHandover()
{
    if (m_handover.instance == 0)
        return;

    if (m_handover.fades)
        m_pool.AvoidLane(-1);

    Lane& lane = *m_lanes[static_cast<size_t>(m_handover.lane)];
    lane.SetLive(0);
    lane.Release(m_handover.instance);
    m_handover = {};
}

} // namespace gv::engine
