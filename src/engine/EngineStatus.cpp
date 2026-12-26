// What the Engine measures and tells the UI: frame times of presets and scene entries (kept in
// Measurements), held frames, each scene's state and switcher countdown, node errors and Stats.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"
#include "model/MissingFiles.hpp"

#include <algorithm>

namespace gv::engine {

void Engine::MeasureLiveEntry()
{
    const int live = m_pool.LiveScene();

    if (live >= 0)
        m_liveTicksByScene[live]++;

    // Once a scene has been live for half a second, its lane's average render time replaces the
    // (noisy, single-frame) warm-up estimate. Measured by the entry on screen, whatever it draws.
    const bool settled = m_tick - m_lastActivateTick > 30;
    const bool measurable = m_liveLane >= 0 && HasScene(live) && settled;

    if (!measurable)
        return;

    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    const int item = CurrentItem(live);
    const auto& lane = *m_lanes[static_cast<size_t>(m_liveLane)];
    const double ms = std::max(lane.LiveRenderMs(), lane.LiveGpuMs());
    const auto key = Measurements::EntryKey(scene.id, item);
    const bool heavy = m_measurements.Measured(key, ms, true, LonePreset(scene, item));

    if (!heavy) // once per entry while live
        return;

    const std::string costliest = CostliestLiveNode();
    GV_LOG_WARN(kLogCategory, "heavy scene live: %.0f ms/frame, can't reach 60 fps: %s (%s)%s%s",
                ms, scene.DisplayName().c_str(), EntryContents(scene, item).c_str(),
                costliest.empty() ? "" : "; costliest node: ", costliest.c_str());
}

void Engine::CountHeldTick()
{
    m_heldTicks++;

    const bool waitingForScene = m_pool.PendingScene() >= 0;
    const bool nearCut = m_tick - m_lastActivateTick < 30;

    if (waitingForScene)
        m_heldWaitingTicks++;
    else if (nearCut)
        m_heldNearCutTicks++;

    m_heldByScene[m_pool.LiveScene()]++;
}

void Engine::MeasureWarmedPreset(const LaneEvent& event)
{
    const bool heavy = m_measurements.Warmed(event.presetPath, event.frameMs);

    if (!heavy)
        return;

    GV_LOG_WARN(kLogCategory, "heavy preset (%.0f ms/frame, can't reach 60 fps): %s", event.frameMs,
                event.presetPath.c_str());
}

void Engine::MeasurePreparedEntry(const LaneEvent& event)
{
    const auto it = m_preparing.find(event.instance);

    if (it == m_preparing.end())
        return;

    const Preparing preparing = std::move(it->second);
    m_preparing.erase(it);

    if (!event.ok)
    {
        m_measurements.NodeLoaded(preparing.scene, event.node, event.presetPath, event.error);
        return;
    }

    for (const auto& [node, file] : preparing.presets)
        m_measurements.NodeLoaded(preparing.scene, node, file);

    const bool onePreset = preparing.presets.size() == 1;
    const std::string lone = onePreset ? preparing.presets.front().second : std::string();
    const auto key = Measurements::EntryKey(preparing.scene, preparing.item);
    const bool heavy = m_measurements.Measured(key, event.frameMs, false, lone);
    auto isPreparedScene = [&](const model::Scene& s) { return s.id == preparing.scene; };
    const auto scene =
        std::find_if(m_performance.scenes.begin(), m_performance.scenes.end(), isPreparedScene);

    if (!heavy || scene == m_performance.scenes.end())
        return;

    GV_LOG_WARN(kLogCategory, "heavy scene (%.0f ms/frame, can't reach 60 fps): %s (%s)",
                event.frameMs, scene->DisplayName().c_str(),
                EntryContents(*scene, preparing.item).c_str());
}

auto Engine::Scene(int index) const -> SceneInfo
{
    SceneInfo info;
    const auto status = m_pool.StatusOf(index);
    info.state = status.state;
    info.lane = status.lane;

    if (!HasScene(index))
        return info;

    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
    const int item = CurrentItem(index);
    const auto key = Measurements::EntryKey(scene.id, item);
    const EntryTiming timing = m_measurements.Timing(key, LonePreset(scene, item));
    info.frameMs = timing.frameMs;
    info.measuredLive = timing.live;
    info.heavy = timing.heavy;
    info.contents = EntryContents(scene, item);
    info.error = m_measurements.EntryError(scene, item);

    AddSwitcherCountdown(info, index, scene);
    info.droppedFraction = DroppedFraction(index);
    return info;
}

void Engine::AddSwitcherCountdown(SceneInfo& info, int index, const model::Scene& scene) const
{
    if (!scene.SwitchesEntries())
        return;

    const auto running = Switcher(index, scene.viewportSwitcher);

    if (!running)
        return;

    info.playlistItem = m_pool.LiveItem();
    info.secondsToNextItem = running->secondsToNext;
    info.beatsToNextItem = running->beatsToNext;
    info.waitingForClock = running->waitingForClock;
}

auto Engine::DroppedFraction(int index) const -> double
{
    const auto ticks = m_liveTicksByScene.find(index);
    const bool liveForASecond = ticks != m_liveTicksByScene.end() && ticks->second > 60;

    if (!liveForASecond)
        return -1.0;

    const auto held = m_heldByScene.find(index);

    if (held == m_heldByScene.end())
        return 0.0;

    return static_cast<double>(held->second) / static_cast<double>(ticks->second);
}

auto Engine::NodeError(int index, const model::Node& node) const -> std::string
{
    if (!HasScene(index))
        return {};

    if (node.type == model::NodeType::Image)
        return m_images->ErrorFor(model::ParamsOf<model::ImageParams>(node).path);

    if (node.type == model::NodeType::Text)
        return FontProblem(model::ParamsOf<model::TextParams>(node).font);

    return m_measurements.NodeError(m_performance.scenes[static_cast<size_t>(index)].id, node);
}

auto Engine::ParticlesAlive(int index, const std::string& node) const -> std::optional<int>
{
    const bool isLive = HasScene(index) && index == m_pool.LiveScene() && m_liveLane >= 0;

    if (!isLive)
        return std::nullopt;

    return m_lanes[static_cast<size_t>(m_liveLane)]->ParticlesAlive(node);
}

auto Engine::GetStats() const -> Stats
{
    Stats stats;
    stats.ticks = m_tick;
    stats.presentedFrames = m_presentedFrames;
    stats.heldTicks = m_heldTicks;
    stats.heldWaitingTicks = m_heldWaitingTicks;
    stats.heldNearCutTicks = m_heldNearCutTicks;
    stats.heldByScene = m_heldByScene;
    stats.warmDone = m_warmDone;
    stats.warmTotal = m_warmTotal;
    stats.audioLevel = m_audioLevel;

    for (const auto& lane : m_lanes)
    {
        stats.laneQueue.push_back(lane->QueuedJobs());
        stats.laneRenderMs.push_back(lane->LiveRenderMs());
        stats.laneGpuMs.push_back(lane->LiveGpuMs());
    }

    return stats;
}

auto Engine::CurrentItem(int scene) const -> int
{
    if (!HasScene(scene))
        return 0;

    const bool isLive = scene == m_pool.LiveScene();
    const auto& shown = m_performance.scenes[static_cast<size_t>(scene)];
    const int item = isLive ? m_pool.LiveItem() : shown.StartEntry();

    return std::clamp(item, 0, static_cast<int>(shown.entries.size()) - 1);
}

auto Engine::LonePreset(const model::Scene& scene, int item) -> std::string
{
    const auto& entry = scene.entries[static_cast<size_t>(item)];
    auto isPreset = [&](const std::string& id) {
        const model::Node* node = scene.graph.Find(id);
        return node != nullptr && node->type == model::NodeType::MilkdropPreset &&
               !model::IsFileMissing(scene.graph, *node);
    };
    const auto presets = std::count_if(entry.nodes.begin(), entry.nodes.end(), isPreset);

    const bool showsOwn = !scene.graph.missingFiles.contains(entry.path);

    return presets == 1 && showsOwn ? entry.path.string() : std::string();
}

} // namespace gv::engine
