// The live scene's switchers: stepping preset and video switchers on their clocks, what the UI
// shows of them, and which videos should play, wait or keep a frame ready (VideoNeeds).

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"
#include "model/MissingFiles.hpp"

#include <algorithm>
#include <ranges>
#include <set>

namespace gv::engine {

namespace {

// Scenes around the live one whose first videos keep a frame ready (the scene pool's window).
constexpr int kVideoNearbyBehind = 1;
constexpr int kVideoNearbyAhead = 3;

/// How `scene` plays the videos `program` shows, moved by the last signals: the main one last, so
/// its settings win for a file it shares.
auto VideoUsesOf(const model::Scene& scene,
                 const RenderProgram& program,
                 const std::map<std::string, model::SignalValues>& signals) -> std::vector<VideoUse>
{
    const auto sceneSignals = signals.find(scene.id);
    const bool moved = sceneSignals != signals.end();
    std::vector<VideoUse> uses;

    for (const ShownVideo& video : std::views::reverse(program.videos))
    {
        const model::Node* node = scene.graph.Find(video.node);

        if (node == nullptr)
            continue;

        const model::Node movedNode =
            moved ? model::ModulatedNode(scene.graph, *node, sceneSignals->second) : *node;
        const auto& params = model::ParamsOf<model::VideoSourceParams>(movedNode);

        uses.push_back({video.source, params.loop, params.speed, video.node});
    }

    return uses;
}

/// True if `program` shows what plays `source`; not `whileFading`: somewhere that isn't fading out.
auto Shows(const RenderProgram& program, const model::VideoSource& source, bool whileFading) -> bool
{
    const std::string player = model::PlayerKey(source);

    return std::ranges::any_of(program.videos, [&](const ShownVideo& video) {
        const bool counts = whileFading || !video.fadesOut;
        return counts && model::PlayerKey(video.source) == player;
    });
}

/// The inputs of `switcher` with a wire in, ascending.
auto WiredInputs(const model::Graph& graph, const model::Node& switcher) -> std::vector<int>
{
    const int inputCount = model::ParamsOf<model::SwitcherParams>(switcher).inputCount;
    std::vector<int> inputs;

    for (int input = 0; input < inputCount; ++input)
    {
        if (graph.WireInto(switcher.id, input) != nullptr)
            inputs.push_back(input);
    }

    return inputs;
}

/// Those of `inputs` that have all their files, and the one `held`; all of them when none has.
auto SkipMissing(const std::vector<int>& inputs, int held, const auto& isMissing)
    -> std::vector<int>
{
    std::vector<int> kept;

    for (const int input : inputs)
    {
        if (input == held || !isMissing(input))
            kept.push_back(input);
    }

    return kept.empty() ? inputs : kept;
}

/// The inputs of `scene`'s preset switcher it goes through, with `held` the one a click holds.
auto PresetInputs(const model::Scene& scene, int held) -> std::vector<int>
{
    std::vector<int> inputs;

    for (size_t entry = 0; entry < scene.entries.size(); ++entry)
    {
        if (UsableEntry(scene, entry))
            inputs.push_back(scene.entries[entry].input);
    }

    return SkipMissing(inputs, held, [&](int input) {
        return scene.Missing(static_cast<size_t>(scene.EntryOfInput(input)));
    });
}

/// The inputs `switcher`, of videos and other pictures, goes through, as PresetInputs.
auto PictureInputs(const model::Graph& graph, const model::Node& switcher, int held)
    -> std::vector<int>
{
    return SkipMissing(WiredInputs(graph, switcher), held, [&](int input) {
        return model::DrawsFromMissingFile(graph, graph.Upstream(switcher.id, input)->id);
    });
}

} // namespace

auto Engine::LiveSwitcherClock(int index, const std::string& switcherId) const
    -> const SwitcherClock*
{
    const bool liveWithSwitchers =
        index >= 0 && index == m_switchers.scene && index == m_pool.LiveScene();

    if (!liveWithSwitchers)
        return nullptr;

    const auto clock = m_switchers.clocks.find(switcherId);
    return clock != m_switchers.clocks.end() ? &clock->second : nullptr;
}

auto Engine::LiveSwitcherClock(int index, const std::string& switcherId) -> SwitcherClock*
{
    return const_cast<SwitcherClock*>(std::as_const(*this).LiveSwitcherClock(index, switcherId));
}

auto Engine::Switcher(int index, const std::string& switcherId) const
    -> std::optional<SwitcherState>
{
    const SwitcherClock* clock = LiveSwitcherClock(index, switcherId);

    if (clock == nullptr)
        return std::nullopt;

    const auto& graph = m_performance.scenes[static_cast<size_t>(index)].graph;
    const model::Node* node = graph.Find(switcherId);
    const bool isSwitcher = node != nullptr && node->type == model::NodeType::Switcher;

    if (!isSwitcher)
        return std::nullopt;

    return clock->StateAt(m_now, model::ParamsOf<model::SwitcherParams>(*node), m_clock);
}

void Engine::ToggleSwitcherHold(int index, const std::string& switcherId, int input)
{
    SwitcherClock* clock = LiveSwitcherClock(index, switcherId);

    if (clock == nullptr)
        return;

    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
    const bool switchesPresets = switcherId == scene.viewportSwitcher;
    const int entry = switchesPresets ? scene.EntryOfInput(input) : -1;
    const bool canShow = switchesPresets
                             ? entry >= 0 && UsableEntry(scene, static_cast<size_t>(entry))
                             : scene.graph.WireInto(switcherId, input) != nullptr;

    if (!canShow)
        return;

    clock->ToggleHold(input);
    GV_LOG_INFO(kLogCategory, "scene %d (%s): switcher %s %s input %d", index,
                scene.DisplayName().c_str(), switcherId.c_str(),
                clock->Held() == input ? "holds" : "carries on from", input + 1);
}

void Engine::ResumeSwitcher(int index, const std::string& switcherId)
{
    SwitcherClock* clock = LiveSwitcherClock(index, switcherId);

    if (clock != nullptr)
        clock->Resume();
}

auto Engine::VideosOf(int index) const -> std::vector<model::VideoSource>
{
    if (!HasScene(index))
        return {};

    const bool isLive = index == m_pool.LiveScene() && index == m_switchers.scene;
    const RenderProgram& program =
        isLive ? m_liveProgram : m_entryPrograms[static_cast<size_t>(index)];
    std::vector<model::VideoSource> sources;

    for (const ShownVideo& video : program.videos)
        sources.push_back(video.source);

    return sources;
}

void Engine::StepLiveSwitchers()
{
    m_switchedTo.clear();
    m_upcoming.clear();
    const int live = m_pool.LiveScene();

    if (!HasScene(live))
    {
        StopLiveSwitchers();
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
        StepPresetSwitcher(scene, live, now);

    FollowFade(scene);

    const bool moved = StepVideoSwitchers(scene, now);

    CompileLiveProgram(scene, live, moved);
    m_upcoming = UpcomingVideos(scene, live);
}

void Engine::StopLiveSwitchers()
{
    EndFade();
    ClearNextEntry();
    m_switchers = {};
    m_liveProgram = {};
    m_liveVideos.clear();
}

void Engine::ClearNextEntry()
{
    if (m_pool.NextItemInstance() != 0)
        RunPoolCommands(m_pool.ClearItem());
}

void Engine::CompileLiveProgram(const model::Scene& scene, int live, bool moved)
{
    const RenderProgram before = m_liveProgram;
    const SwitcherSelection selection = SelectionFor(live, scene, m_pool.LiveItem());

    m_liveProgram = CompileProgram(scene.graph, selection);
    m_liveVideos = VideoUsesOf(scene, m_liveProgram, m_lastSignals);
    UpdateOutgoingVideos(scene, live);

    if (!moved)
        return;

    ReplanSceneInstances(live, scene);

    for (const ShownVideo& video : m_liveProgram.videos)
    {
        const bool starts = !video.fadesOut && !Shows(before, video.source, false);

        if (starts)
            m_switchedTo.push_back(video.source);
    }
}

void Engine::UpdateOutgoingVideos(const model::Scene& scene, int live)
{
    if (!m_handover.fades)
        return;

    const SwitcherSelection selection = SelectionFor(live, scene, m_handover.item);
    const RenderProgram program = CompileProgram(scene.graph, selection);

    m_handover.videos = VideoUsesOf(scene, program, m_lastSignals);
}

auto Engine::UpcomingVideos(const model::Scene& scene, int live) const
    -> std::vector<model::VideoSource>
{
    std::vector<model::VideoSource> upcoming;

    for (const auto& [id, clock] : m_switchers.clocks)
    {
        const bool isVideoSwitcher = id != scene.viewportSwitcher;
        const bool hasNext = clock.Next() >= 0;

        if (!isVideoSwitcher || !hasNext)
            continue;

        auto selection = SelectionFor(live, scene, m_pool.LiveItem());
        selection.insert_or_assign(id, SelectedInput(clock.Next()));

        for (const ShownVideo& video : CompileProgram(scene.graph, selection).videos)
        {
            const bool isOnScreen = Shows(m_liveProgram, video.source, true);

            if (!isOnScreen)
                upcoming.push_back(video.source);
        }
    }

    return upcoming;
}

void Engine::StepPresetSwitcher(const model::Scene& scene, int index, double now)
{
    const model::Node* node =
        scene.SwitchesEntries() ? scene.graph.Find(scene.viewportSwitcher) : nullptr;

    if (node == nullptr)
    {
        ClearNextEntry();
        m_switchers.clocks.erase(scene.viewportSwitcher);
        m_switchers.preparedInput = -1;
        return;
    }

    const auto& params = model::ParamsOf<model::SwitcherParams>(*node);
    auto& clock = m_switchers.clocks[node->id];

    RestartPresetClockIfNeeded(scene, clock, now);
    PrepareNextEntry(scene, index, params, clock);
    SwitchToNextEntryWhenDue(scene, index, params, clock, now);
}

void Engine::RestartPresetClockIfNeeded(const model::Scene& scene, SwitcherClock& clock, double now)
{
    // Entered (or re-entered) the scene, jumped, or something else replaced its instance: start
    // over from the entry on screen.
    const bool instanceReplaced = m_switchers.presetInstance != m_pool.LiveInstance();
    const bool notStarted = clock.Current() < 0;

    if (!instanceReplaced && !notStarted)
        return;

    RunPoolCommands(m_pool.ClearItem());
    const int lastEntry = static_cast<int>(scene.entries.size()) - 1;
    const int item = std::clamp(m_pool.LiveItem(), 0, lastEntry);
    clock.Restart(scene.entries[static_cast<size_t>(item)].input, now);
    m_switchers.presetInstance = m_pool.LiveInstance();
    m_switchers.preparedInput = -1;
}

void Engine::PrepareNextEntry(const model::Scene& scene,
                              int index,
                              const model::SwitcherParams& params,
                              SwitcherClock& clock)
{
    // Prepare the next entry in the background on a non-live lane (again if the plan changed).
    const int next = clock.PlanNext(params, PresetInputs(scene, clock.Held()), m_random);
    const bool planChanged = next != m_switchers.preparedInput;
    const bool notPrepared = next >= 0 && m_pool.NextItemInstance() == 0;

    if (!planChanged && !notPrepared)
        return;

    ClearNextEntry();
    m_switchers.preparedInput = next;

    if (next >= 0)
    {
        const bool wasClicked = clock.Held() == next;
        RunPoolCommands(m_pool.PrepareItem(index, scene.EntryOfInput(next), wasClicked));
    }
}

void Engine::SwitchToNextEntryWhenDue(const model::Scene& scene,
                                      int index,
                                      const model::SwitcherParams& params,
                                      SwitcherClock& clock,
                                      double now)
{
    // Due and the next entry is ready: cut to it (if it isn't ready yet, the current one keeps
    // playing).
    const bool nextReady = m_pool.IsReady(m_pool.NextItemInstance());
    const auto step = clock.Tick(params, nextReady, now, m_clock);

    if (step == SwitcherClock::Step::MissedBarLine)
    {
        GV_LOG_INFO(kLogCategory,
                    "preset switcher: next preset of scene %d wasn't ready on the bar line, "
                    "waiting for the next bar",
                    index);
        return;
    }

    if (step != SwitcherClock::Step::Switch)
        return;

    const int item = scene.EntryOfInput(clock.Current());
    const int fromItem = m_pool.LiveItem();
    EndFade(); // an earlier one that was as good as done

    if (clock.IsFading())
        m_pool.AvoidLane(m_liveLane); // it goes on drawing

    RunPoolCommands(m_pool.ActivateItem(m_pool.NextItemInstance()));

    if (clock.IsFading())
        StartFade(fromItem);

    m_switchers.presetInstance = m_pool.LiveInstance();
    m_switchers.preparedInput = -1;
    clock.PlanNext(params, PresetInputs(scene, clock.Held()),
                   m_random); // so it's never shown without a next one
    LogPresetSwitch(scene, index, item, params.unit);
}

void Engine::StartFade(int fromItem)
{
    const bool stillDrawn = m_handover.instance != 0;

    if (!stillDrawn)
        return;

    m_handover.fades = true;
    m_handover.item = fromItem;
    m_pool.AvoidLane(m_handover.lane);
    m_fadeFrom = {};
    m_fadeTo = {};
}

void Engine::FollowFade(const model::Scene& scene)
{
    if (!m_handover.fades)
        return;

    SwitcherClock* clock = LiveSwitcherClock(m_switchers.scene, scene.viewportSwitcher);
    const model::Node* node = scene.graph.Find(scene.viewportSwitcher);

    if (clock == nullptr || node == nullptr)
        return EndFade();

    // Also while a triggered preset loads, when nothing else steps the clock.
    clock->AdvanceFade(model::ParamsOf<model::SwitcherParams>(*node), m_now, m_clock);

    if (!clock->IsFading())
        return EndFade();

    m_fadeMix = static_cast<float>(clock->FadeMix());
}

void Engine::EndFade()
{
    if (!m_handover.fades)
        return;

    const bool newOneShows = m_fadeTo.texture != 0;

    if (newOneShows)
        return FinishHandover();

    // The new preset hasn't drawn yet: the old one stays until it has, as after a cut.
    AddFadeSignals(m_handover.fadeSignals);
    m_handover.fades = false;
    m_pool.AvoidLane(-1);
}

void Engine::AddFadeSignals(model::SignalValues& signals) const
{
    // Those that don't fade too: a plan from the end of a fade then shows the new input.
    for (const auto& [id, clock] : m_switchers.clocks)
        signals[id] = static_cast<float>(clock.FadeMix());
}

auto Engine::OutgoingItem(const model::Scene& scene) const -> std::optional<int>
{
    const bool onlyOne = !scene.SwitchesEntries();

    if (onlyOne)
        return 0;

    return m_handover.fades ? std::optional(m_handover.item) : std::nullopt;
}

void Engine::LogPresetSwitch(const model::Scene& scene,
                             int index,
                             int item,
                             model::IntervalUnit unit)
{
    const auto filename = scene.entries[static_cast<size_t>(std::max(item, 0))].path.filename();

    if (unit == model::IntervalUnit::Seconds)
    {
        GV_LOG_INFO(kLogCategory, "preset switcher: scene %d (%s) now on preset %d of %zu: %s",
                    index, scene.DisplayName().c_str(), item + 1, scene.entries.size(),
                    filename.c_str());
        return;
    }

    const double beat = static_cast<double>(SongPulses(m_clock)) / kPulsesPerBeat;
    GV_LOG_INFO(
        kLogCategory, "preset switcher: scene %d (%s) now on preset %d of %zu at beat %.2f: %s",
        index, scene.DisplayName().c_str(), item + 1, scene.entries.size(), beat, filename.c_str());
}

auto Engine::StepVideoSwitchers(const model::Scene& scene, double now) -> bool
{
    bool moved = false;
    std::set<std::string> present;

    for (const auto& node : scene.graph.nodes)
    {
        const bool isVideoSwitcher =
            node.type == model::NodeType::Switcher && node.id != scene.viewportSwitcher;

        if (!isVideoSwitcher)
            continue;

        const bool isWired = !WiredInputs(scene.graph, node).empty();
        const bool switchesVideos = model::SwitchesVideos(scene.graph, node) && isWired;

        if (!switchesVideos)
            continue;

        present.insert(node.id);
        const bool switched = StepVideoSwitcher(scene, node, now);
        moved = moved || switched;
    }

    auto isGone = [&](const auto& entry) {
        return entry.first != scene.viewportSwitcher && present.count(entry.first) == 0;
    };
    std::erase_if(m_switchers.clocks, isGone);
    return moved;
}

auto Engine::StepVideoSwitcher(const model::Scene& scene,
                               const model::Node& node,
                               double now) -> bool
{
    const auto& params = model::ParamsOf<model::SwitcherParams>(node);
    auto& clock = m_switchers.clocks[node.id];
    const std::vector<int> inputs = PictureInputs(scene.graph, node, clock.Held());
    const bool wasFading = clock.IsFading();
    const bool isNew = clock.Current() < 0;
    const bool leaves = !isNew && std::ranges::count(inputs, clock.Current()) == 0;

    // Its input was unwired, or was held although its file is missing.
    if (isNew || leaves)
        clock.Start(inputs.front(), now);

    clock.PlanNext(params, inputs, m_random);
    // A video can always switch: the next one waits at its start point, or jumps there.
    const bool switched = clock.Tick(params, true, now, m_clock) == SwitcherClock::Step::Switch;

    const bool fadeEnded = wasFading && !clock.IsFading();

    if (!switched)
        return fadeEnded || leaves; // one input again, or another one

    clock.PlanNext(params, inputs, m_random); // so it's never shown without a next one
    GV_LOG_INFO(kLogCategory, "video switcher: scene %d (%s) %s now on input %d", m_switchers.scene,
                scene.DisplayName().c_str(), node.id.c_str(), clock.Current() + 1);
    return true;
}

auto Engine::VideoNeedsNow() const -> VideoNeeds
{
    VideoNeeds needs;
    needs.onScreen = OnScreenVideos();
    needs.upcoming = m_upcoming;
    needs.switchedTo = m_switchedTo;
    needs.nearby = NearbyVideos();
    return needs;
}

auto Engine::OnScreenVideos() const -> std::vector<VideoUse>
{
    std::vector<VideoUse> videos;
    const bool isHandingOver = m_handover.instance != 0;

    const auto add = [&](const std::vector<VideoUse>& uses) {
        videos.insert(videos.end(), uses.begin(), uses.end());
    };

    if (isHandingOver)
        add(m_handover.videos);

    const int pending = m_pool.PendingScene();
    const bool hasPending = pending >= 0 && pending < static_cast<int>(m_entryPrograms.size());

    if (hasPending)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(pending)];
        const auto& program = m_entryPrograms[static_cast<size_t>(pending)];
        add(VideoUsesOf(scene, program, m_lastSignals));
    }

    const int live = m_pool.LiveScene();
    const bool switchersRun = live >= 0 && live == m_switchers.scene;

    if (switchersRun)
        add(m_liveVideos);

    return videos;
}

auto Engine::NearbyVideos() const -> std::vector<model::VideoSource>
{
    std::vector<model::VideoSource> videos;
    const int live = m_pool.LiveScene();
    const int anchor = std::max(live, 0);

    for (int scene = anchor - kVideoNearbyBehind; scene <= anchor + kVideoNearbyAhead; ++scene)
    {
        const bool inShow = scene >= 0 && scene < static_cast<int>(m_entryPrograms.size());

        if (!inShow || scene == live)
            continue;

        for (const ShownVideo& video : m_entryPrograms[static_cast<size_t>(scene)].videos)
            videos.push_back(video.source);
    }

    return videos;
}

} // namespace gv::engine
