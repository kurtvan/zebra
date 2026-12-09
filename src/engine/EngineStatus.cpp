// What the Engine tells the UI: each scene's state, frame time and switcher countdown, node errors
// and the running totals in Stats. Frame times come from Measurements.

#include "engine/Engine.hpp"

#include <algorithm>

namespace gv::engine {

auto Engine::Scene(int index) const -> SceneInfo
{
    SceneInfo info;
    const auto status = m_pool.StatusOf(index);
    info.state = status.state;
    info.lane = status.lane;
    if (index >= 0 && index < static_cast<int>(m_performance.scenes.size()))
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
        const int item = CurrentItem(index);
        const EntryTiming timing = m_measurements.Timing(Measurements::EntryKey(scene.id, item), LonePreset(scene, item));
        info.frameMs = timing.frameMs;
        info.measuredLive = timing.live;
        info.heavy = timing.heavy;
        info.contents = EntryContents(scene, item);
        info.error = m_measurements.EntryError(scene, item);
        if (scene.SwitchesEntries())
        {
            if (const auto running = Switcher(index, scene.viewportSwitcher))
            {
                info.playlistItem = m_pool.LiveItem();
                info.secondsToNextItem = running->secondsToNext;
                info.beatsToNextItem = running->beatsToNext;
                info.waitingForClock = running->waitingForClock;
            }
        }
        if (auto ticks = m_liveTicksByScene.find(index); ticks != m_liveTicksByScene.end() && ticks->second > 60)
        {
            const auto held = m_heldByScene.find(index);
            info.droppedFraction = held == m_heldByScene.end() ? 0.0 : static_cast<double>(held->second) / static_cast<double>(ticks->second);
        }
    }
    return info;
}

auto Engine::NodeError(int index, const model::Node& node) const -> std::string
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
        return {};
    return m_measurements.NodeError(m_performance.scenes[static_cast<size_t>(index)].id, node);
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
    if (scene < 0 || scene >= static_cast<int>(m_performance.scenes.size()))
        return 0;
    const int item = scene == m_pool.LiveScene() ? m_pool.LiveItem() : 0;
    return std::clamp(item, 0, static_cast<int>(m_performance.scenes[static_cast<size_t>(scene)].entries.size()) - 1);
}

auto Engine::LonePreset(const model::Scene& scene, int item) -> std::string
{
    const auto& entry = scene.entries[static_cast<size_t>(item)];
    const auto presets = std::count_if(entry.nodes.begin(), entry.nodes.end(), [&](const std::string& id) {
        const model::Node* node = scene.graph.Find(id);
        return node != nullptr && node->type == model::NodeType::MilkdropPreset;
    });
    return presets == 1 ? entry.path.string() : std::string();
}

} // namespace gv::engine
