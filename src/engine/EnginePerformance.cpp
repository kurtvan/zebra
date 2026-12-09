// Loading a show and taking in its edits: which scenes changed, which instances get new plans or are
// prepared again, pre-warming new presets, and reloading ISF shader files saved while it plays.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"

#include <algorithm>
#include <set>

namespace gv::engine {

namespace {

/// True if `a` and `b` have the same entries on the same inputs (whatever else changed upstream of them).
auto SameEntries(const model::Scene& a, const model::Scene& b) -> bool
{
    return std::equal(a.entries.begin(), a.entries.end(), b.entries.begin(), b.entries.end(), [](const auto& x, const auto& y) {
        return x.node == y.node && x.path == y.path && x.input == y.input;
    });
}

} // namespace

void Engine::LoadPerformance(const model::Performance& performance)
{
    m_performance = performance;
    std::vector<bool> unusable;
    for (const auto& scene : m_performance.scenes)
    {
        unusable.push_back(!Playable(scene));
    }

    for (auto& lane : m_lanes)
    {
        lane->CancelQueued();
        lane->SetLive(0);
    }
    m_handover = {};
    m_handoverRelease = {};
    m_liveLane = -1;
    m_liveInstance = 0;
    {
        std::lock_guard<std::mutex> lock(m_eventMutex);
        m_events.clear();
    }

    Execute(m_pool.Reset(static_cast<int>(m_performance.scenes.size()), unusable));

    // Pre-warm every other usable preset once so the driver's shader cache is hot (M1 results).
    std::set<std::string> queued;
    m_warmDone = 0;
    m_warmTotal = 0;
    for (int i = 0; m_prewarm && i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(i)];
        if (unusable[static_cast<size_t>(i)])
        {
            continue;
        }
        const auto presets = scene.Presets();
        for (size_t item = 0; item < presets.size(); ++item)
        {
            // Entry 0 of scenes in the initial window is being prepared already.
            if (item == 0 && m_pool.StatusOf(i).state != ScenePool::State::None)
                continue;
            if (!UsableEntry(scene, item))
                continue;
            for (const auto& preset : ProgramPresets(scene, static_cast<int>(item))) // with the presets chained into it
            {
                const auto path = preset.string();
                if (queued.insert(path).second && !m_measurements.Known(path))
                {
                    QueueWarm(i, path, -1);
                    m_warmTotal++;
                }
            }
        }
    }

    m_switchers = {};
    m_livePlan = {};
    m_liveVideo.reset();
    m_entryPlans.clear();
    for (const auto& scene : m_performance.scenes)
        m_entryPlans.push_back(CompilePlan(scene.graph, SelectionForItem(scene.graph, 0)));

    // Black until the first trigger.
    if (m_presentFbo != 0)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_presentFbo);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glFlush();
    }
    GV_LOG_INFO(kLogCategory, "loaded performance \"%s\": %zu scenes, pre-warming %d presets",
                m_performance.name.c_str(), m_performance.scenes.size(), m_warmTotal);
}

void Engine::UpdatePerformance(const model::Performance& performance)
{
    std::map<std::string, int> newIndexById;
    for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
        newIndexById[performance.scenes[static_cast<size_t>(i)].id] = i;

    std::vector<int> oldToNew(m_performance.scenes.size(), -1);
    std::vector<bool> presetChanged(performance.scenes.size(), true); // new scenes count as changed
    std::vector<bool> unusable;
    std::vector<bool> liveEntriesChanged; // by entry of the live scene: it now loads another preset
    for (const auto& scene : performance.scenes)
        unusable.push_back(!Playable(scene));

    for (int old = 0; old < static_cast<int>(m_performance.scenes.size()); ++old)
    {
        const auto& before = m_performance.scenes[static_cast<size_t>(old)];
        auto it = newIndexById.find(before.id);
        if (it == newIndexById.end())
            continue;
        oldToNew[static_cast<size_t>(old)] = it->second;
        const auto& after = performance.scenes[static_cast<size_t>(it->second)];
        presetChanged[static_cast<size_t>(it->second)] = NeedsNewInstances(before, after);

        // The live scene's preset switcher got other presets: its next one is planned again, from the
        // one on screen. (Timing edits just apply: the clock reads them every frame.)
        if (old == m_pool.LiveScene() && (!SameEntries(before, after) || before.viewportSwitcher != after.viewportSwitcher))
        {
            Execute(m_pool.ClearItem());
            m_switchers.presetInstance = 0;
        }
        if (old == m_pool.LiveScene())
        {
            const auto was = before.Presets();
            const auto now = after.Presets();
            for (size_t item = 0; item < now.size(); ++item)
            {
                const int entry = static_cast<int>(item);
                const bool changed = item >= was.size() || was[item] != now[item] || ProgramPresets(before, entry) != ProgramPresets(after, entry);
                liveEntriesChanged.push_back(changed && UsableEntry(after, item));
            }
        }

        // Video changes apply to the existing instances (including the live one) right away: each gets the
        // plan of its preset entry, compiled from the edited graph, when it differs from the one it has.
        if (!presetChanged[static_cast<size_t>(it->second)] && before.graph != after.graph)
        {
            for (const auto& hosted : m_pool.InstancesOf(old))
            {
                // An entry whose chained presets changed is prepared again (ReloadItems), not loaded on its lane.
                if (ProgramPresets(before, hosted.item) != ProgramPresets(after, hosted.item))
                    continue;
                LanePlan plan = PlanFor(old, after, hosted.item);
                if (plan != PlanFor(old, before, hosted.item))
                    m_lanes[static_cast<size_t>(hosted.lane)]->SetPlan(hosted.instance, std::move(plan));
            }
            if (m_handover.instance != 0 && m_handover.scene == old && !after.SwitchesEntries())
            {
                LanePlan plan = PlanFor(old, after, 0);
                if (plan != PlanFor(old, before, 0))
                    m_lanes[static_cast<size_t>(m_handover.lane)]->SetPlan(m_handover.instance, std::move(plan));
            }
        }
    }

    if (m_handover.scene >= 0)
        m_handover.scene = oldToNew[static_cast<size_t>(m_handover.scene)];
    if (m_switchers.scene >= 0)
        m_switchers.scene = oldToNew[static_cast<size_t>(m_switchers.scene)];
    m_performance = performance;
    m_entryPlans.clear();
    for (const auto& scene : m_performance.scenes)
        m_entryPlans.push_back(CompilePlan(scene.graph, SelectionForItem(scene.graph, 0)));
    Execute(m_pool.Remap(static_cast<int>(performance.scenes.size()), oldToNew, unusable, presetChanged));

    // The live scene is on another entry whose preset changed: it's reloaded there (the old one holds until
    // the new one is ready). A stale prepared next entry is prepared again.
    if (const int live = m_pool.LiveScene(); live >= 0 && !liveEntriesChanged.empty())
    {
        const bool wasJumping = m_pool.JumpPending();
        Execute(m_pool.ReloadItems(liveEntriesChanged));
        if (!wasJumping && m_pool.JumpPending())
        {
            const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
            const size_t item = static_cast<size_t>(m_pool.LiveItem()) < scene.entries.size() ? static_cast<size_t>(m_pool.LiveItem()) : 0;
            GV_LOG_INFO(kLogCategory, "scene %d (%s): preset %zu of %zu changed while live; cutting to it when it's ready", live,
                        scene.DisplayName().c_str(), item + 1, scene.entries.size());
        }
    }

    // Pre-warm presets that are new to this session (including every preset entry).
    std::set<std::string> queued;
    for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
    {
        if (unusable[static_cast<size_t>(i)])
            continue;
        const auto& scene = performance.scenes[static_cast<size_t>(i)];
        for (size_t item = 0; item < scene.entries.size(); ++item)
        {
            if (item == 0 && m_pool.StatusOf(i).state != ScenePool::State::None)
                continue;
            for (const auto& preset : ProgramPresets(scene, static_cast<int>(item))) // with the presets chained into it
            {
                const auto path = preset.string();
                if (!m_measurements.Known(path) && queued.insert(path).second)
                {
                    QueueWarm(i, path, -1);
                    m_warmTotal++;
                }
            }
        }
    }
}

void Engine::QueueWarm(int scene, const std::string& path, int excludeLane)
{
    const int lanes = static_cast<int>(m_lanes.size());
    for (int attempt = 0; attempt < lanes; ++attempt)
    {
        const int lane = (m_nextWarmLane + attempt) % lanes;
        if (lane != excludeLane && lane != m_liveLane)
        {
            m_lanes[static_cast<size_t>(lane)]->Warm(scene, path);
            m_nextWarmLane = (lane + 1) % lanes;
            return;
        }
    }
}

auto Engine::SelectionFor(int index, const model::Scene& scene, int item) const -> SwitcherSelection
{
    SwitcherSelection selection = SelectionForItem(scene.graph, item);
    if (index == m_switchers.scene)
    {
        for (const auto& [id, clock] : m_switchers.clocks)
        {
            if (id != scene.viewportSwitcher && clock.Current() >= 0)
                selection[id] = clock.Current();
        }
    }
    return selection;
}

auto Engine::PlanFor(int index, const model::Scene& scene, int item) const -> LanePlan
{
    return LanePlanOf(CompileProgram(scene.graph, SelectionFor(index, scene, item)), scene.id);
}

void Engine::RefreshLivePlans()
{
    const int live = m_switchers.scene;
    if (live < 0 || live >= static_cast<int>(m_performance.scenes.size()))
        return;
    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    for (const auto& hosted : m_pool.InstancesOf(live))
        m_lanes[static_cast<size_t>(hosted.lane)]->SetPlan(hosted.instance, PlanFor(live, scene, hosted.item));
}

void Engine::ReloadChangedShaders()
{
    if (m_shaderReloadsFrozen)
        return;
    const auto now = std::chrono::steady_clock::now();
    if (now - m_shadersPolled < std::chrono::milliseconds(250))
        return;
    m_shadersPolled = now;
    auto shaderPaths = [](const model::Scene& scene) {
        std::set<std::filesystem::path> paths;
        for (const auto& node : scene.graph.nodes)
        {
            if (node.type == model::NodeType::IsfShader && !model::ParamsOf<model::IsfShaderParams>(node).path.empty())
                paths.insert(model::ParamsOf<model::IsfShaderParams>(node).path);
        }
        return paths;
    };
    std::set<std::filesystem::path> watched;
    for (const auto& scene : m_performance.scenes)
        watched.merge(shaderPaths(scene));
    const auto changed = m_shaderFiles.Poll(watched);
    if (changed.empty())
        return;

    // Plans hold the parsed file, so a new one compiles on the lanes as a plan change does (between frames).
    for (int index = 0; index < static_cast<int>(m_performance.scenes.size()); ++index)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
        const auto paths = shaderPaths(scene);
        if (std::none_of(changed.begin(), changed.end(), [&](const auto& path) { return paths.contains(path); }))
            continue;
        GV_LOG_INFO(kLogCategory, "scene %d (%s): an ISF shader file changed, reloading it", index, scene.DisplayName().c_str());
        for (const auto& hosted : m_pool.InstancesOf(index))
            m_lanes[static_cast<size_t>(hosted.lane)]->SetPlan(hosted.instance, PlanFor(index, scene, hosted.item));
        if (m_handover.instance != 0 && m_handover.scene == index && !scene.SwitchesEntries())
            m_lanes[static_cast<size_t>(m_handover.lane)]->SetPlan(m_handover.instance, PlanFor(index, scene, 0));
    }
}

} // namespace gv::engine
