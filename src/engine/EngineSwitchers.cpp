// The live scene's switchers: stepping preset and video switchers on their clocks, what the UI
// shows of them, and which videos should play, wait or keep a frame ready (VideoNeeds).

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/BeatGrid.hpp"
#include "engine/EngineShared.hpp"

#include <algorithm>
#include <set>

namespace gv::engine {

namespace {

constexpr int kVideoNearbyBehind = 1; //!< Scenes around the live one whose first video keeps a frame ready
constexpr int kVideoNearbyAhead = 3;  //!< (the scene pool's window).

/// The video `plan` shows in `scene`, with its source node's loop setting and its speed as `signals` (the
/// scene's numbers, by node id) move it. Nullopt: no video.
auto VideoOf(const model::Scene& scene, const RenderPlan& plan, const std::map<std::string, model::SignalValues>& signals)
    -> std::optional<VideoUse>
{
    const model::Node* node = plan.sourceNode.empty() ? nullptr : scene.graph.Find(plan.sourceNode);
    if (node == nullptr || node->type != model::NodeType::VideoSource)
        return std::nullopt;
    const auto it = signals.find(scene.id);
    const model::Node moved = it != signals.end() ? model::ModulatedNode(scene.graph, *node, it->second) : *node;
    const auto& params = model::ParamsOf<model::VideoSourceParams>(moved);
    return VideoUse{plan.source, params.loop, params.speed};
}

/// The inputs of `switcher` with a wire in, ascending.
auto WiredInputs(const model::Graph& graph, const model::Node& switcher) -> std::vector<int>
{
    std::vector<int> inputs;
    for (int input = 0; input < model::ParamsOf<model::SwitcherParams>(switcher).inputCount; ++input)
    {
        if (graph.WireInto(switcher.id, input) != nullptr)
            inputs.push_back(input);
    }
    return inputs;
}

} // namespace

auto Engine::Switcher(int index, const std::string& switcherId) const -> std::optional<SwitcherState>
{
    if (index < 0 || index != m_switchers.scene || index != m_pool.LiveScene())
        return std::nullopt;
    const auto clock = m_switchers.clocks.find(switcherId);
    const model::Node* node = m_performance.scenes[static_cast<size_t>(index)].graph.Find(switcherId);
    if (clock == m_switchers.clocks.end() || node == nullptr || node->type != model::NodeType::Switcher)
        return std::nullopt;
    const auto& params = model::ParamsOf<model::SwitcherParams>(*node);
    SwitcherState info;
    info.passing = clock->second.Current();
    info.next = clock->second.Next();
    if (params.unit == model::IntervalUnit::Seconds)
        info.secondsToNext = clock->second.SecondsToNext(params, m_now);
    else if (!(m_clock.receiving && m_clock.running) || clock->second.BeatsToNext() < 0)
        info.waitingForClock = true;
    else
        info.beatsToNext = clock->second.BeatsToNext();
    return info;
}

auto Engine::VideoSourceOf(int index) const -> std::optional<model::VideoSource>
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
        return std::nullopt;
    const RenderPlan& plan = index == m_pool.LiveScene() && index == m_switchers.scene ? m_livePlan : m_entryPlans[static_cast<size_t>(index)];
    if (plan.sourceNode.empty())
        return std::nullopt;
    return plan.source;
}

void Engine::UpdateSwitchers()
{
    m_switchedTo.clear();
    m_upcoming.reset();
    const int live = m_pool.LiveScene();
    if (live < 0 || live >= static_cast<int>(m_performance.scenes.size()))
    {
        if (m_pool.NextItemInstance() != 0)
            Execute(m_pool.ClearItem());
        m_switchers = {};
        m_livePlan = {};
        m_liveVideo.reset();
        return;
    }
    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    const double now = m_now;
    if (m_switchers.scene != live)
    {
        // Entered: every switcher starts over.
        m_switchers = {};
        m_switchers.scene = live;
    }

    // A jump to a preset entry is about to go live; the preset switcher starts over from it then.
    if (!m_pool.JumpPending())
        UpdatePresetSwitcher(scene, live, now);
    const bool jumped = std::exchange(m_videoJumped, false);
    const bool moved = UpdateVideoSwitchers(scene, now);

    // A video switcher that moved on changes the live scene's video (and maybe its effects): every
    // instance of the scene gets the new plan, and the new video plays from its start point.
    const auto before = m_livePlan;
    m_livePlan = CompilePlan(scene.graph, SelectionFor(live, scene, m_pool.LiveItem()));
    m_liveVideo = VideoOf(scene, m_livePlan, m_lastSignals);
    if (jumped || moved)
    {
        RefreshLivePlans();
        if (!m_livePlan.sourceNode.empty() && (jumped || m_livePlan.source != before.source))
            m_switchedTo.push_back(m_livePlan.source);
    }

    // The next video of a video switcher on the live path: what the plan would show after it moves on.
    for (const auto& [id, clock] : m_switchers.clocks)
    {
        if (id == scene.viewportSwitcher || clock.Next() < 0)
            continue;
        auto selection = SelectionFor(live, scene, m_pool.LiveItem());
        selection[id] = clock.Next();
        const RenderPlan next = CompilePlan(scene.graph, selection);
        if (!next.sourceNode.empty() && next.source != m_livePlan.source)
        {
            m_upcoming = next.source;
            break;
        }
    }
}

void Engine::UpdatePresetSwitcher(const model::Scene& scene, int index, double now)
{
    const model::Node* node = scene.SwitchesEntries() ? scene.graph.Find(scene.viewportSwitcher) : nullptr;
    if (node == nullptr || scene.entries.size() < 2)
    {
        if (m_pool.NextItemInstance() != 0)
            Execute(m_pool.ClearItem());
        if (node == nullptr)
            m_switchers.clocks.erase(scene.viewportSwitcher);
        m_switchers.preparedInput = -1;
        return;
    }
    const auto& params = model::ParamsOf<model::SwitcherParams>(*node);
    auto& clock = m_switchers.clocks[node->id];

    // Entered (or re-entered) the scene, jumped, or something else replaced its instance: start over
    // from the entry on screen.
    if (m_switchers.presetInstance != m_pool.LiveInstance() || clock.Current() < 0)
    {
        Execute(m_pool.ClearItem());
        const int item = std::clamp(m_pool.LiveItem(), 0, static_cast<int>(scene.entries.size()) - 1);
        clock.Start(scene.entries[static_cast<size_t>(item)].input, now);
        m_switchers.presetInstance = m_pool.LiveInstance();
        m_switchers.preparedInput = -1;
    }

    // Prepare the next entry in the background on a non-live lane (again if the plan changed).
    std::vector<int> inputs;
    for (size_t entry = 0; entry < scene.entries.size(); ++entry)
    {
        if (UsableEntry(scene, entry))
            inputs.push_back(scene.entries[entry].input);
    }
    const int next = clock.PlanNext(params, inputs, m_random);
    if (next != m_switchers.preparedInput || (next >= 0 && m_pool.NextItemInstance() == 0))
    {
        if (m_pool.NextItemInstance() != 0)
            Execute(m_pool.ClearItem());
        m_switchers.preparedInput = next;
        if (next >= 0)
            Execute(m_pool.PrepareItem(index, scene.EntryOfInput(next)));
    }

    // Due and the next entry is ready: cut to it (if it isn't ready yet, the current one keeps playing).
    const auto step = clock.Tick(params, m_pool.IsReady(m_pool.NextItemInstance()), now, m_clock);
    const long long pulses = m_clock.positionKnown ? m_clock.songPulses : m_clock.totalPulses;
    if (step == SwitcherClock::Step::MissedBarLine)
    {
        GV_LOG_INFO(kLogCategory, "preset switcher: next preset of scene %d wasn't ready on the bar line, waiting for the next bar", index);
    }
    else if (step == SwitcherClock::Step::Switch)
    {
        const int item = scene.EntryOfInput(clock.Current());
        Execute(m_pool.ActivateItem(m_pool.NextItemInstance()));
        m_switchers.presetInstance = m_pool.LiveInstance();
        m_switchers.preparedInput = -1;
        const auto& path = scene.entries[static_cast<size_t>(std::max(item, 0))].path;
        if (params.unit != model::IntervalUnit::Seconds)
            GV_LOG_INFO(kLogCategory, "preset switcher: scene %d (%s) now on preset %d of %zu at beat %.2f: %s", index, scene.DisplayName().c_str(), item + 1,
                        scene.entries.size(), static_cast<double>(pulses) / kPulsesPerBeat, path.filename().c_str());
        else
            GV_LOG_INFO(kLogCategory, "preset switcher: scene %d (%s) now on preset %d of %zu: %s", index, scene.DisplayName().c_str(), item + 1,
                        scene.entries.size(), path.filename().c_str());
    }
}

auto Engine::UpdateVideoSwitchers(const model::Scene& scene, double now) -> bool
{
    bool moved = false;
    std::set<std::string> present;
    for (const auto& node : scene.graph.nodes)
    {
        if (node.type != model::NodeType::Switcher || node.id == scene.viewportSwitcher)
            continue;
        const auto& params = model::ParamsOf<model::SwitcherParams>(node);
        const auto inputs = WiredInputs(scene.graph, node);
        if (!model::SwitchesVideos(scene.graph, node) || inputs.empty())
            continue;
        present.insert(node.id);
        auto& clock = m_switchers.clocks[node.id];
        if (std::find(inputs.begin(), inputs.end(), clock.Current()) == inputs.end())
            clock.Start(inputs.front(), now); // new, or its input was unwired
        clock.PlanNext(params, inputs, m_random);
        // A video can always switch: the next one waits at its start point, or jumps there.
        if (clock.Tick(params, true, now, m_clock) == SwitcherClock::Step::Switch)
        {
            moved = true;
            GV_LOG_INFO(kLogCategory, "video switcher: scene %d (%s) %s now on input %d", m_switchers.scene, scene.DisplayName().c_str(), node.id.c_str(),
                        clock.Current() + 1);
        }
    }
    std::erase_if(m_switchers.clocks, [&](const auto& entry) { return entry.first != scene.viewportSwitcher && present.count(entry.first) == 0; });
    return moved;
}

auto Engine::Needs() const -> VideoNeeds
{
    VideoNeeds needs;
    if (m_handover.instance != 0 && m_handover.video)
        needs.onScreen.push_back(*m_handover.video);
    const int pending = m_pool.PendingScene();
    if (pending >= 0 && pending < static_cast<int>(m_entryPlans.size()))
    {
        if (auto video = VideoOf(m_performance.scenes[static_cast<size_t>(pending)], m_entryPlans[static_cast<size_t>(pending)], m_lastSignals))
            needs.onScreen.push_back(*video);
    }
    const int live = m_pool.LiveScene();
    if (live >= 0 && live == m_switchers.scene && m_liveVideo)
        needs.onScreen.push_back(*m_liveVideo);
    needs.upcoming = m_upcoming;
    needs.switchedTo = m_switchedTo;
    const int anchor = std::max(live, 0);
    for (int scene = anchor - kVideoNearbyBehind; scene <= anchor + kVideoNearbyAhead; ++scene)
    {
        if (scene >= 0 && scene < static_cast<int>(m_entryPlans.size()) && scene != live && !m_entryPlans[static_cast<size_t>(scene)].sourceNode.empty())
            needs.nearby.push_back(m_entryPlans[static_cast<size_t>(scene)].source);
    }
    return needs;
}

} // namespace gv::engine
