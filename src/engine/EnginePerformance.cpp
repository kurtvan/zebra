// Loading a show and taking in its edits: which scenes changed, which instances get new plans or
// are prepared again, pre-warming new presets, and reloading ISF shader files saved while it plays.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <set>

namespace gv::engine {

namespace {

/// True if `a` and `b` have the same entries on the same inputs (whatever else changed upstream of
/// them).
auto SameEntries(const model::Scene& a, const model::Scene& b) -> bool
{
    auto sameEntry = [](const auto& x, const auto& y) {
        return x.node == y.node && x.path == y.path && x.input == y.input;
    };

    return std::equal(a.entries.begin(), a.entries.end(), b.entries.begin(), b.entries.end(),
                      sameEntry);
}

/// Per scene of `performance`: true if it can't be played.
auto UnusableScenes(const model::Performance& performance) -> std::vector<bool>
{
    std::vector<bool> unusable;

    for (const auto& scene : performance.scenes)
        unusable.push_back(!Playable(scene));

    return unusable;
}

/// Per scene of `performance`: the entry it starts on.
auto StartEntries(const model::Performance& performance) -> std::vector<int>
{
    std::vector<int> entries;

    for (const auto& scene : performance.scenes)
        entries.push_back(scene.StartEntry());

    return entries;
}

/// Per scene of `before`: its index in `after` (matched by id), or -1 if it was deleted.
auto MatchScenesById(const model::Performance& before, const model::Performance& after)
    -> std::vector<int>
{
    std::map<std::string, int> newIndexById;

    for (int i = 0; i < static_cast<int>(after.scenes.size()); ++i)
        newIndexById[after.scenes[static_cast<size_t>(i)].id] = i;

    std::vector<int> oldToNew(before.scenes.size(), -1);

    for (size_t old = 0; old < before.scenes.size(); ++old)
    {
        const auto match = newIndexById.find(before.scenes[old].id);

        if (match != newIndexById.end())
            oldToNew[old] = match->second;
    }

    return oldToNew;
}

/// By entry of `after`: whether it now loads another preset (or chains other presets into it) than
/// in `before`, and can be prepared.
auto ChangedEntries(const model::Scene& before, const model::Scene& after) -> std::vector<bool>
{
    const auto was = before.Presets();
    const auto now = after.Presets();
    std::vector<bool> changed;

    for (size_t item = 0; item < now.size(); ++item)
    {
        const int entry = static_cast<int>(item);
        const bool loadsOtherPreset = item >= was.size() || was[item] != now[item] ||
                                      ProgramPresets(before, entry) != ProgramPresets(after, entry);

        changed.push_back(loadsOtherPreset && UsableEntry(after, item));
    }

    return changed;
}

/// The ISF shader files `scene` draws with.
auto ShaderPathsOf(const model::Scene& scene) -> std::set<std::filesystem::path>
{
    std::set<std::filesystem::path> paths;

    for (const auto& node : scene.graph.nodes)
    {
        if (node.type != model::NodeType::IsfShader)
            continue;

        const auto& path = model::ParamsOf<model::IsfShaderParams>(node).path;

        if (!path.empty())
            paths.insert(path);
    }

    return paths;
}

} // namespace

void Engine::LoadPerformance(const model::Performance& performance)
{
    m_performance = model::FlattenScenes(performance); // groups play as the nodes inside them
    const std::vector<bool> unusable = UnusableScenes(m_performance);
    const int sceneCount = static_cast<int>(m_performance.scenes.size());

    ResetLanes();
    m_nodePictures->StartNewShow();
    RunPoolCommands(m_pool.Reset(sceneCount, unusable, StartEntries(m_performance)));
    PrewarmEveryPreset(unusable);

    m_switchers = {};
    m_smoothGlides = {}; // a show just opened starts on its inputs
    m_speedPlaces = {};
    m_lostOnScreen.clear();
    m_liveProgram = {};
    m_liveVideos.clear();
    CompileEntryPrograms();

    ClearPresentedTexture();
    GV_LOG_INFO(kLogCategory, "loaded performance \"%s\": %zu scenes, pre-warming %d presets",
                m_performance.name.c_str(), m_performance.scenes.size(), m_warmTotal);
}

void Engine::ResetLanes()
{
    for (auto& lane : m_lanes)
    {
        lane->CancelQueued();
        lane->SetLive(0);
    }

    m_handover = {};
    m_handoverRelease = {};
    m_liveLane = -1;
    m_liveInstance = 0;

    std::lock_guard<std::mutex> lock(m_eventMutex);
    m_events.clear();
}

void Engine::PrewarmEveryPreset(const std::vector<bool>& unusable)
{
    // Pre-warm every other usable preset once so the driver's shader cache is hot (M1 results).
    m_warmDone = 0;
    m_warmTotal = 0;

    if (!m_prewarm)
        return;

    std::set<std::string> queued;

    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        if (unusable[static_cast<size_t>(i)])
            continue;

        const auto& scene = m_performance.scenes[static_cast<size_t>(i)];
        const size_t presetCount = scene.Presets().size();
        const auto startEntry = static_cast<size_t>(scene.StartEntry());
        // The first entry of scenes in the initial window is being prepared already.
        const bool firstIsPreparing = m_pool.StatusOf(i).state != ScenePool::State::None;

        for (size_t item = 0; item < presetCount; ++item)
        {
            const bool preparing = item == startEntry && firstIsPreparing;

            if (preparing || !UsableEntry(scene, item))
                continue;

            QueueWarmUps(i, scene, item, queued);
        }
    }
}

void Engine::PrewarmNewPresets(const std::vector<bool>& unusable)
{
    std::set<std::string> queued;

    for (int i = 0; i < static_cast<int>(m_performance.scenes.size()); ++i)
    {
        if (unusable[static_cast<size_t>(i)])
            continue;

        const auto& scene = m_performance.scenes[static_cast<size_t>(i)];
        const auto startEntry = static_cast<size_t>(scene.StartEntry());
        const bool firstIsPreparing = m_pool.StatusOf(i).state != ScenePool::State::None;

        for (size_t item = 0; item < scene.entries.size(); ++item)
        {
            const bool preparing = item == startEntry && firstIsPreparing;

            if (!preparing)
                QueueWarmUps(i, scene, item, queued);
        }
    }
}

void Engine::QueueWarmUps(int index,
                          const model::Scene& scene,
                          size_t item,
                          std::set<std::string>& queued)
{
    for (const auto& preset : ProgramPresets(scene, static_cast<int>(item)))
    {
        const auto path = preset.string();

        if (m_measurements.Known(path))
            continue;

        const bool firstTime = queued.insert(path).second;

        if (!firstTime)
            continue;

        QueueWarm(index, path, -1);
        m_warmTotal++;
    }
}

void Engine::QueueWarm(int scene, const std::string& path, int excludeLane)
{
    const int lanes = static_cast<int>(m_lanes.size());

    for (int attempt = 0; attempt < lanes; ++attempt)
    {
        const int lane = (m_nextWarmLane + attempt) % lanes;
        const bool drawsFade = m_handover.fades && lane == m_handover.lane;
        const bool canWarm = lane != excludeLane && lane != m_liveLane && !drawsFade;

        if (!canWarm)
            continue;

        m_lanes[static_cast<size_t>(lane)]->Warm(scene, path);
        m_nextWarmLane = (lane + 1) % lanes;
        return;
    }
}

void Engine::CompileEntryPrograms()
{
    m_entryPrograms.clear();

    for (const auto& scene : m_performance.scenes)
    {
        const SwitcherSelection firstEntry = SelectionForItem(scene.graph, scene.StartEntry());
        m_entryPrograms.push_back(CompileProgram(scene.graph, firstEntry));
    }
}

void Engine::ClearPresentedTexture()
{
    if (m_presentFbo == 0)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, m_presentFbo);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glFlush();
}

void Engine::UpdatePerformance(const model::Performance& performance)
{
    // Groups play as the nodes inside them.
    model::Performance flat = model::FlattenScenes(performance);
    KeepLostFilesOnScreen(flat);
    UpdateFlatPerformance(flat);
    ForgetGoneNodePictures(performance);
}

void Engine::UpdateFlatPerformance(const model::Performance& performance)
{
    const std::vector<int> oldToNew = MatchScenesById(m_performance, performance);
    const std::vector<bool> unusable = UnusableScenes(performance);
    std::vector<bool> presetChanged(performance.scenes.size(), true); // new scenes count as changed
    std::vector<bool> liveEntriesChanged; // by entry of the live scene: it now loads another preset

    for (int old = 0; old < static_cast<int>(m_performance.scenes.size()); ++old)
    {
        const int index = oldToNew[static_cast<size_t>(old)];

        if (index < 0)
            continue;

        const auto& before = m_performance.scenes[static_cast<size_t>(old)];
        const auto& after = performance.scenes[static_cast<size_t>(index)];
        presetChanged[static_cast<size_t>(index)] = NeedsNewInstances(before, after);

        if (old == m_pool.LiveScene())
            liveEntriesChanged = TakeInLiveSceneEdit(before, after);

        const bool onlyVideoChanged =
            !presetChanged[static_cast<size_t>(index)] && before.graph != after.graph;

        if (onlyVideoChanged)
            ReplanEditedScene(old, before, after);
    }

    RenumberLiveScenes(oldToNew);
    m_performance = performance;
    CompileEntryPrograms();

    const int sceneCount = static_cast<int>(performance.scenes.size());
    RunPoolCommands(
        m_pool.Remap(sceneCount, oldToNew, unusable, presetChanged, StartEntries(performance)));

    ReloadChangedLiveEntries(liveEntriesChanged);
    PrewarmNewPresets(unusable);
}

auto Engine::TakeInLiveSceneEdit(const model::Scene& before, const model::Scene& after)
    -> std::vector<bool>
{
    // The live scene's preset switcher got other presets: its next one is planned again, from the
    // one on screen. (Timing edits just apply: the clock reads them every frame.)
    const bool otherEntries =
        !SameEntries(before, after) || before.viewportSwitcher != after.viewportSwitcher;

    if (otherEntries)
    {
        RunPoolCommands(m_pool.ClearItem());
        m_switchers.presetInstance = 0;
    }

    return ChangedEntries(before, after);
}

void Engine::ReplanEditedScene(int index, const model::Scene& before, const model::Scene& after)
{
    // Video changes apply to the existing instances (including the live one) right away: each gets
    // the plan of its preset entry, compiled from the edited graph, when it differs from the one it
    // has.
    for (const auto& hosted : m_pool.InstancesOf(index))
    {
        // An entry whose chained presets changed is prepared again (ReloadItems), not loaded on its
        // lane.
        const bool chainChanged =
            ProgramPresets(before, hosted.item) != ProgramPresets(after, hosted.item);

        if (chainChanged)
            continue;

        SetPlanIfChanged(hosted.lane, hosted.instance, PlanFor(index, before, hosted.item),
                         PlanFor(index, after, hosted.item));
    }

    const std::optional<int> item = OutgoingItem(after);
    const bool reachesOutgoing = IsHandingOver(index) && item && SameEntries(before, after);

    if (!reachesOutgoing)
        return;

    SetPlanIfChanged(m_handover.lane, m_handover.instance, PlanFor(index, before, *item),
                     PlanFor(index, after, *item));
}

void Engine::SetPlanIfChanged(int lane, InstanceId instance, const LanePlan& before, LanePlan after)
{
    const bool changed = after != before;

    if (!changed)
        return;

    m_lanes[static_cast<size_t>(lane)]->SetPlan(instance, std::move(after));
}

void Engine::RenumberLiveScenes(const std::vector<int>& oldToNew)
{
    if (m_handover.scene >= 0)
        m_handover.scene = oldToNew[static_cast<size_t>(m_handover.scene)];

    if (m_switchers.scene >= 0)
        m_switchers.scene = oldToNew[static_cast<size_t>(m_switchers.scene)];
}

void Engine::ReloadChangedLiveEntries(const std::vector<bool>& changedEntries)
{
    // The live scene is on another entry whose preset changed: it's reloaded there (the old one
    // holds until the new one is ready). A stale prepared next entry is prepared again.
    const int live = m_pool.LiveScene();

    if (live < 0 || changedEntries.empty())
        return;

    const bool wasJumping = m_pool.JumpPending();
    RunPoolCommands(m_pool.ReloadItems(changedEntries));
    const bool startedJump = !wasJumping && m_pool.JumpPending();

    if (!startedJump)
        return;

    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    const size_t liveItem = static_cast<size_t>(m_pool.LiveItem());
    const size_t item = liveItem < scene.entries.size() ? liveItem : 0;
    GV_LOG_INFO(
        kLogCategory,
        "scene %d (%s): preset %zu of %zu changed while live; cutting to it when it's ready", live,
        scene.DisplayName().c_str(), item + 1, scene.entries.size());
}

auto Engine::SelectionFor(int index, const model::Scene& scene, int item) const -> SwitcherSelection
{
    SwitcherSelection selection = SelectionForItem(scene.graph, item);

    if (index != m_switchers.scene)
        return selection;

    for (const auto& [id, clock] : m_switchers.clocks)
    {
        const bool isVideoSwitcher = id != scene.viewportSwitcher;
        const bool running = clock.Current() >= 0;

        if (isVideoSwitcher && running)
            selection.insert_or_assign(id, SelectedInput(clock.Current(), clock.FadingOut()));
    }

    return selection;
}

auto Engine::PlanFor(int index, const model::Scene& scene, int item) const -> LanePlan
{
    const RenderProgram program = CompileProgram(scene.graph, SelectionFor(index, scene, item));

    LanePlan plan = LanePlanOf(program, scene.id);
    plan.waitingTexts = WaitingTexts(scene, item, plan);

    return plan;
}

void Engine::ReloadChangedShaders()
{
    if (m_shaderReloadsFrozen)
        return;

    const auto now = std::chrono::steady_clock::now();
    const bool polledRecently = now - m_shadersPolled < std::chrono::milliseconds(250);

    if (polledRecently)
        return;

    m_shadersPolled = now;
    std::set<std::filesystem::path> watched;

    for (const auto& scene : m_performance.scenes)
        watched.merge(ShaderPathsOf(scene));

    const auto changed = m_shaderFiles.Poll(watched);

    if (changed.empty())
        return;

    // Plans hold the parsed file, so a new one compiles on the lanes as a plan change does (between
    // frames).
    for (int index = 0; index < static_cast<int>(m_performance.scenes.size()); ++index)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
        const auto paths = ShaderPathsOf(scene);
        auto usedHere = [&](const auto& path) { return paths.contains(path); };
        const bool usesChangedFile = std::any_of(changed.begin(), changed.end(), usedHere);

        if (!usesChangedFile)
            continue;

        GV_LOG_INFO(kLogCategory, "scene %d (%s): an ISF shader file changed, reloading it", index,
                    scene.DisplayName().c_str());
        ReplanSceneInstances(index, scene);
    }
}

void Engine::ReplanSceneInstances(int index, const model::Scene& scene)
{
    for (const auto& hosted : m_pool.InstancesOf(index))
    {
        m_lanes[static_cast<size_t>(hosted.lane)]->SetPlan(hosted.instance,
                                                           PlanFor(index, scene, hosted.item));
    }

    const std::optional<int> item = OutgoingItem(scene);

    if (IsHandingOver(index) && item)
    {
        m_lanes[static_cast<size_t>(m_handover.lane)]->SetPlan(m_handover.instance,
                                                               PlanFor(index, scene, *item));
    }
}

} // namespace gv::engine
