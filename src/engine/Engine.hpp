#pragma once

#include "common/metrics/LatencyLedger.hpp"
#include "engine/BeatGrid.hpp"
#include "engine/BeatHit.hpp"
#include "engine/EngineClock.hpp"
#include "engine/FileWatcher.hpp"
#include "engine/Lane.hpp"
#include "engine/LfoBeatCounter.hpp"
#include "engine/Measurements.hpp"
#include "engine/NodeCosts.hpp"
#include "engine/NodePictures.hpp"
#include "engine/PictureMixer.hpp"
#include "engine/PictureSources.hpp"
#include "engine/RenderPlan.hpp"
#include "engine/SceneAudio.hpp"
#include "engine/ScenePool.hpp"
#include "engine/SmoothGlides.hpp"
#include "engine/SourceAudio.hpp"
#include "engine/SpeedPlaces.hpp"
#include "engine/SwitcherClock.hpp"
#include "model/Performance.hpp"

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <random>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace gv::engine {

/// A video the engine shows, whether it loops there and how fast it plays (its video source node's settings,
/// the speed as its wire moves it this frame).
struct VideoUse
{
    model::VideoSource source;
    bool loop{true};
    double speed{1.0};
    std::string node{}; //!< The Video node showing it.

    auto operator==(const VideoUse&) const -> bool = default;
};

/// What the video sources should do this frame. The engine works it out from the scenes and their
/// switchers, and hands it to the VideoProvider at the start of every Tick.
struct VideoNeeds
{
    /// Playing: the outgoing scene of a handover, a pending trigger's scene, then the live scene (so the
    /// live scene's loop setting wins for a video they share).
    std::vector<VideoUse> onScreen;
    /// The live scene's next videos (each video switcher's next input): waiting paused at their
    /// start points.
    std::vector<model::VideoSource> upcoming;
    /// A video switcher moved on to these this frame (or jumped to them): each plays from its start point.
    std::vector<model::VideoSource> switchedTo;
    /// The videos the scenes around the live one start with: paused, with a frame kept ready for a cut.
    std::vector<model::VideoSource> nearby;
};

/// Supplies video frames (implemented by the app, which owns the video sources).
class VideoProvider
{
public:
    virtual ~VideoProvider() = default;
    /// Once per Tick, before any FrameFor.
    virtual void BeginFrame(const VideoNeeds& needs) = 0;
    virtual auto FrameFor(const model::VideoSource& source) -> VideoFrame = 0;
    /// Called just before scene `scene` is triggered at preset entry `item`, while `liveScene` is on screen
    /// (a video may restart on scene start).
    virtual void OnTrigger(int /*scene*/, int /*item*/, int /*liveScene*/)
    {
    }
};

/// Playback engine: lanes, the scene pool, PCM fan-out and the presented frame.
///
/// All methods are called on the main thread. Lanes report back through a queue drained in Tick().
class Engine
{
public:
    struct SceneInfo
    {
        ScenePool::State state{ScenePool::State::None};
        int lane{-1};
        double frameMs{0.0};       //!< Its entry's render time per frame (the live one, else the first): live average if
                                   //!< measuredLive, else the warm-up estimate; 0 if unknown. Whatever the entry draws.
        bool measuredLive{false};
        double droppedFraction{-1.0}; //!< Share of live ticks without a new frame; -1 until live for a second.
        bool heavy{false};   //!< frameMs over the 60 fps budget.
        std::string contents; //!< What that entry draws from, in plain words (EntryContents).
        std::string error;   //!< Why a node of that entry doesn't draw, as "<node label>: <error>" (Measurements::EntryError).
        int playlistItem{-1};          //!< Live scenes switching presets: the entry showing (Scene::entries).
        double secondsToNextItem{-1.0}; //!< Live, switching presets every so many seconds: time until the next one.
        double beatsToNextItem{-1.0};   //!< Live, switching presets on beats/bars: beats until the next one.
        bool waitingForClock{false};    //!< Live, switching presets on beats/bars, but the MIDI clock isn't running.
    };

    struct Stats
    {
        long long ticks{0};
        long long presentedFrames{0};
        long long heldTicks{0};        //!< Ticks with no new live frame while a scene was live.
        long long heldWaitingTicks{0}; //!< Of those, ticks spent waiting for a triggered scene to be prepared.
        long long heldNearCutTicks{0}; //!< Of those, other ticks within 0.5 s after a cut (when lanes are re-preparing).
        std::map<int, long long> heldByScene; //!< Held ticks by the scene that was live.
        int warmDone{0};
        int warmTotal{0};
        float audioLevel{0.f}; //!< RMS of the last tick's samples after gain.
        std::vector<size_t> laneQueue;
        std::vector<double> laneRenderMs;
        std::vector<double> laneGpuMs;
    };

    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    auto operator=(const Engine&) -> Engine& = delete;

    /// Creates `laneCount` lanes whose contexts share with the current GL context. Call with that context current.
    auto Start(int laneCount, PoolConfig poolConfig) -> bool;
    void Shutdown();

    void SetRenderSize(int width, int height);
    void SetTexturePaths(std::vector<std::string> paths);
    /// The frame rate presets are told they run at (a render's; 60 live). Some presets count frames.
    void SetPresetFps(int fps);

    /// Renders: frames wait for a Text's new letters, so the same show gives the same frames
    /// every time. Set before Start.
    void WaitForLetters(bool wait)
    {
        m_waitsForLetters = wait;
    }

    /// Renders: stops reloading ISF shader files saved while it runs, so the whole video uses the same shaders.
    void FreezeShaderReloads(bool frozen)
    {
        m_shaderReloadsFrozen = frozen;
    }
    /// Whether LoadPerformance pre-warms every preset of the show (on by default; a render prepares what it shows).
    void SetPrewarm(bool prewarm)
    {
        m_prewarm = prewarm;
    }

    /// Starts over with `performance`: resets the pool, prepares the first scenes and pre-warms the rest.
    void LoadPerformance(const model::Performance& performance);

    /// The loaded performance was edited (scenes matched by id). Keeps playing: unchanged scenes keep their
    /// prepared instances, changed presets are re-prepared, video settings change in place.
    void UpdatePerformance(const model::Performance& performance);

    /// Requests scene `index` (into the loaded performance) to go live.
    void Trigger(int index);

    /// Goes live on entry `item` (Scene::entries) of scene `index`, which switches presets (cutting
    /// within the live scene, or entering another scene there); its switcher carries on from that entry.
    void TriggerItem(int index, int item);

    /// A click on `input` of switcher `switcherId`, for testing: shows it and holds it there until it's
    /// clicked again (SwitcherClock::ToggleHold) or the scene is left; a held preset also until an
    /// entry of the scene is triggered.
    /// Nothing happens unless scene `index` is live and the input is wired.
    void ToggleSwitcherHold(int index, const std::string& switcherId, int input);
    /// Lets a held switcher of the live scene `index` carry on.
    void ResumeSwitcher(int index, const std::string& switcherId);

    /// Clears the buffers of ISF node `nodeId` in every loaded instance of scene `index`, so its shader starts
    /// fresh (the node's Reset). Nothing happens for a scene that isn't loaded.
    void ResetShader(int index, const std::string& nodeId);

    /// What LFOs and other Number outputs of scene `scene` (an index; -1: none) follow now: the running clock's
    /// song position, the engine clock's time as of the last Tick, and its Envelopes' levels.
    auto SignalInputsNow(int scene) const -> model::SignalInputs;

    /// The MIDI clock, for switchers that count beats or bars. Call every frame before Tick().
    void SetClock(const ClockInput& clock)
    {
        m_clock = clock;
    }

    /// The app's measured audio latency (the audio's age on screen, recent p50), which Beat nodes
    /// fire early by; nullopt: none measured yet.
    void SetAudioLatency(std::optional<double> milliseconds)
    {
        m_audioLatencyMs = milliseconds;
    }

    /// The audio input's sample rate (0: not known), for the beat hits mixed into the live scene's audio.
    void SetSampleRate(int sampleRate)
    {
        m_sampleRate = sampleRate > 0 ? sampleRate : 48000;
    }

    /// Seeds the order shuffled switchers pick their inputs in (seeded at random otherwise), so a render picks
    /// the same ones every time.
    void SeedShuffle(unsigned seed)
    {
        m_random.seed(seed);
    }

    /// Where live scenes get their video frames from (may be null: no video).
    void SetVideoProvider(VideoProvider* provider)
    {
        m_videoProvider = provider;
    }

    /// The outgoing scene during a cut's handover, or -1.
    auto HandoverScene() const -> int
    {
        return m_handover.scene;
    }

    /// Once per output frame: handles lane events, fans out `frames` interleaved stereo samples (times `gain`),
    /// and asks the live lane for the next frame. Everything that moves with time this tick reads `clock`
    /// (advanced by the caller beforehand): signals, ISF time, switcher intervals, and the length of the silence
    /// the audio nodes follow when there's no input (a 60th of a second live, the clock's step when stepped).
    /// `tracks`: the timeline's audio this tick, for Audio In nodes that follow its tracks (null: silent).
    /// `samplesArrivedNs`: when the newest of `samples` arrived (profiler clock), for the latency metrics.
    void Tick(const EngineClock& clock,
              const float* samples,
              size_t frames,
              float gain,
              const TrackAudio* tracks = nullptr,
              std::uint64_t samplesArrivedNs = 0);

    /// Handles what the lanes finished since the last call (prepared scenes go live here). Tick does this first;
    /// a render calls it while it waits for a scene, without ticking.
    void ApplyLaneEvents();

    /// Ticks so far: the next Tick's number.
    auto TickCount() const -> long long
    {
        return m_tick;
    }
    /// The tick of the frame Present last copied, or -1.
    auto LastPresentedTick() const -> long long
    {
        return m_lastPresentedTick;
    }

    /// When what the presented frame shows happened, for the latency metrics (tick -1: none yet).
    auto PresentedFrameTimes() const -> const metrics::LaneFrameTimes&
    {
        return m_presentedTimes;
    }

    /// Copies the newest live frame into the presented texture, waiting for it on the GPU. Call once per
    /// output frame on one GL context (the output context). Returns the presented texture (black until
    /// the first scene is live). First waits until `waitUntil` at most for the lanes to draw the last
    /// tick's frame, so each tick is shown once, on the refresh after it (default: no wait).
    auto Present(std::chrono::steady_clock::time_point waitUntil = {}) -> GLuint;

    /// Fence after the last Present() copy; other contexts wait on it before sampling the presented texture.
    auto PresentFence() const -> GLsync
    {
        return m_presentFence;
    }

    auto PresentedTexture() const -> GLuint
    {
        return m_presentedTexture;
    }
    auto RenderWidth() const -> int
    {
        return m_width;
    }
    auto RenderHeight() const -> int
    {
        return m_height;
    }
    auto LiveScene() const -> int
    {
        return m_pool.LiveScene();
    }
    /// The preset entry on screen in the live scene (0 for a scene without a preset switcher).
    auto LiveItem() const -> int
    {
        return m_pool.LiveItem();
    }
    /// What the live scene draws now: its presets, video source node and branches. Empty with no
    /// live scene.
    auto LiveProgram() const -> const RenderProgram&
    {
        return m_liveProgram;
    }
    /// Switcher `switcherId` of scene `index`, if that's the live scene.
    auto Switcher(int index, const std::string& switcherId) const -> std::optional<SwitcherState>;
    /// The videos scene `index` shows: the live scene's now, any other's when it starts.
    auto VideosOf(int index) const -> std::vector<model::VideoSource>;
    auto PendingScene() const -> int
    {
        return m_pool.PendingScene();
    }
    auto Scene(int index) const -> SceneInfo;
    /// Why `node` of scene `index` doesn't draw on its last try (a preset that didn't load, a shader that didn't
    /// compile: the loader's or compiler's message; an image file that can't be read), or "".
    auto NodeError(int index, const model::Node& node) const -> std::string;
    /// How many particles of Particles node `node` of scene `index` are alive. Nullopt: the scene
    /// isn't live, or no Camera of it sees them.
    auto ParticlesAlive(int index, const std::string& node) const -> std::optional<int>;
    /// What each node of scene `index` costs a frame, costliest first: measured while it's live,
    /// empty otherwise (EngineNodeCosts.cpp).
    auto NodeCosts(int index) const -> std::vector<NodeCost>;

    /// Where each node of scene `index` gets its own picture from in what's live now
    /// (PictureSourcesOf). Empty for a scene that isn't live.
    auto LivePictureSources(int index) const -> PictureSources;
    /// How much of the picture the preset fading in is; 1 when none is.
    auto PresetFadeMix() const -> float
    {
        return m_handover.fades ? m_fadeMix : 1.f;
    }
    /// Asks for small pictures of nodes of scene `index`, copied out of its next live frame
    /// (EngineNodePictures.cpp). Const, as nothing that plays changes: the UI may ask.
    void AskForNodePictures(int index, const std::vector<PictureAsk>& asks) const;
    /// Shows the node pictures the GPU has finished since the last call, without waiting. Call once
    /// per editor frame, on the output context.
    void ShowFinishedNodePictures() const;
    /// The last picture of `node` of scene `index` from when it was live, if it has one.
    auto LastNodePicture(int index, const std::string& node) const -> NodePicture;
    /// Asks for copies of the dots of these Particles nodes of scene `index`, from its next frame.
    /// Does nothing if it isn't live. ShowFinishedNodePictures takes them in too.
    void AskForParticleDots(int index, const std::vector<std::string>& nodes) const;
    /// The last copy of `node`'s dots; null: there's none, or scene `index` isn't live.
    auto LastParticleDots(int index, const std::string& node) const -> scene3d::DotsCopy;

    /// Everything learned about preset files this session (for the library index).
    auto PresetMeasurements() const -> std::vector<PresetMeasurement>
    {
        return m_measurements.Presets();
    }
    auto GetStats() const -> Stats;

private:
    // Engine.cpp: lanes, the presented texture and the scenes of the show.

    /// Creates lane `index` with a hidden window and a GL context sharing with `shareContext`.
    auto CreateLane(int index, SDL_Window* shareWindow, SDL_GLContext shareContext) -> bool;
    /// Gives every lane the render size, texture paths and preset frame rate.
    void ConfigureLanes();
    void CreatePresentTargets();
    void DeletePresentTargets();
    /// The frame to show: the live lane's newest, else (during a handover) the outgoing scene's.
    /// Its tick is -1 when neither has a new one.
    auto TakeFrameToPresent() -> PublishedFrame;
    struct LaneInstance;
    /// Present during a fade: both sides' newest pictures, mixed.
    auto PresentFade() -> GLuint;
    /// Takes `from`'s newest picture into `kept`, if it has a new one.
    auto TakeFadeFrame(const LaneInstance& from, PublishedFrame& kept) -> bool;
    /// Marks the presented texture as drawn, for whoever reads it next.
    void FencePresentedTexture();
    /// Waits for `frame` on the GPU and copies it into the presented texture, behind a new fence.
    void CopyIntoPresentedTexture(const PublishedFrame& frame);
    void WaitForTickFrames(std::chrono::steady_clock::time_point waitUntil);
    static auto PresentedTimesOf(const PublishedFrame& frame) -> metrics::LaneFrameTimes;
    /// Whether `index` is a scene of the loaded performance.
    auto HasScene(int index) const -> bool;
    /// Whether scene `scene` is the outgoing one of a cut's handover.
    auto IsHandingOver(int scene) const -> bool;

    // EngineLostFiles.cpp: files that go away while they're on screen.

    /// The files scene `scene` shows pictures from now, live or fading out. Empty when it's neither.
    auto FilesOnScreen(int scene) const -> std::set<std::filesystem::path>;
    /// Lets the scenes on screen play on without noticing that a file they show went away: takes it
    /// out of `edited`'s missing files and notes it in m_lostOnScreen.
    void KeepLostFilesOnScreen(model::Performance& edited);
    /// Counts the files of m_lostOnScreen as missing once they aren't on screen any more.
    void LetGoOfLostFiles();

    // EnginePerformance.cpp: loading a show and taking in its edits.

    /// UpdatePerformance with `performance`'s groups flattened (model::FlattenScenes).
    void UpdateFlatPerformance(const model::Performance& performance);

    /// Empties every lane's queue, takes every lane off live and forgets the lane events.
    void ResetLanes();
    /// Pre-warms every usable preset of the show once (if pre-warming is on), counting them afresh.
    void PrewarmEveryPreset(const std::vector<bool>& unusable);
    /// Pre-warms the presets of the show that are new to this session (including every entry).
    void PrewarmNewPresets(const std::vector<bool>& unusable);
    /// Queues a warm-up of each preset entry `item` of scene `index` draws from (with the presets
    /// chained into it) that isn't measured yet and isn't in `queued`.
    void QueueWarmUps(int index,
                      const model::Scene& scene,
                      size_t item,
                      std::set<std::string>& queued);
    void QueueWarm(int scene, const std::string& path, int excludeLane);
    /// Compiles what every scene shows when it starts (m_entryPrograms).
    void CompileEntryPrograms();
    /// Black until the first trigger.
    void ClearPresentedTexture();
    /// The live scene was edited from `before` to `after`. Returns, by entry, whether it now loads
    /// another preset.
    auto TakeInLiveSceneEdit(const model::Scene& before, const model::Scene& after)
        -> std::vector<bool>;
    /// Gives the instances of scene `index` (and its handover) the plans of the edited graph.
    void ReplanEditedScene(int index, const model::Scene& before, const model::Scene& after);
    /// Gives `instance` on `lane` the plan `after` if it differs from `before`.
    void SetPlanIfChanged(int lane, InstanceId instance, const LanePlan& before, LanePlan after);
    /// Moves the handover's and the switchers' scene indexes to the edited show's.
    void RenumberLiveScenes(const std::vector<int>& oldToNew);
    /// Prepares again the live scene's entries that now load another preset.
    void ReloadChangedLiveEntries(const std::vector<bool>& changedEntries);
    /// Which input each switcher of scene `index` passes for preset entry `item`: the live scene's
    /// video switchers as they're running, every other's first wired input.
    auto SelectionFor(int index, const model::Scene& scene, int item) const -> SwitcherSelection;
    auto PlanFor(int index, const model::Scene& scene, int item) const -> LanePlan;
    /// A few times a second: gives the instances of scenes whose ISF shader files were saved again
    /// new plans, so their lanes compile the new versions (and keep the old ones if they don't).
    void ReloadChangedShaders();
    /// Gives every instance of scene `index` (and its handover) a freshly compiled plan.
    void ReplanSceneInstances(int index, const model::Scene& scene);

    // EngineTick.cpp: the tick, pool commands, lane events and handovers.

    /// Ticks every lane with this tick's audio, the live lane with `liveHeard` mixed in.
    void TickLanes(const HeardAudio& heard, const HeardAudio& liveHeard);
    void ChooseVideosToPlay();
    /// The video frames lane `lane` draws this tick: the live scene's or the outgoing scene's.
    auto VideoFramesForLane(int lane) -> SceneVideoFrames;
    /// The numbers that move what `lane` draws this tick; none for a lane that isn't on screen.
    auto SignalsForLane(int lane) const -> model::SignalValues;
    /// While the live scene's preset fades out: the videos it shows, which its switchers may change.
    void UpdateOutgoingVideos(const model::Scene& scene, int live);
    /// How far each of the live scene's switchers is into a fade, by node id (BlendStep::isFade).
    void AddFadeSignals(model::SignalValues& signals) const;
    void RunPoolCommands(std::vector<PoolCommand> commands);
    void PrepareOnLane(const PoolCommand& command);
    void ReleaseFromLane(const PoolCommand& command);
    /// Makes `command`'s instance live. Returns the commands that re-plan the preparations the
    /// live lane had queued.
    auto ActivateOnLane(const PoolCommand& command) -> std::vector<PoolCommand>;
    /// The scene being left keeps rendering on its own lane until the new one's first frame.
    void HandOverOutgoingScene(int lane);
    /// The live lane must only render: moves its queued preparation work elsewhere.
    auto MovePreparationOffLane(int lane) -> std::vector<PoolCommand>;
    void ApplyLaneEvent(const LaneEvent& event);
    void CountWarmedPreset(const LaneEvent& event);
    void FinishHandover();

    // EngineAudio.cpp: the audio and numbers every scene follows.

    /// This tick's input audio times `gain` (and its level), or null without any.
    auto TakeInputAudio(const float* samples, size_t frames, float gain) -> PcmChunk;
    /// What a tick with no input audio hears: nothing while a live input is still arriving, else a
    /// frame's worth of silence (a 60th of a second live, the clock's step when stepped).
    auto SilenceForTick(const EngineClock& clock) const -> PcmChunk;
    /// Feeds this tick's audio (silence without any) to every scene's Bands, Envelopes and presets,
    /// whether live or not, so the canvas shows them moving while a scene is being built. `pcm` must
    /// live until the lanes are fed.
    void FeedAudioToScenes(const std::vector<float>& pcm, const TrackAudio* tracks);
    /// Moves on the beats each scene's tempo-following LFOs count, `seconds` after the last tick,
    /// by this tick's Number values (m_lastSignals).
    void CountLfoBeats(double seconds);
    /// Starts the live scene's beat hit on the clock's beats (stops it when it has none).
    void StepBeatHitClock();
    /// Moves on the live scene's Smooth nodes, once a tick, after its lane has its numbers.
    void AdvanceSmoothGlides();
    /// Moves on the live scene's Speed nodes, once a tick, as soon as it has heard its audio.
    void AdvanceSpeedPlaces();
    /// The live scene, if it has a node of `type`; else null.
    auto LiveSceneWith(model::NodeType type) const -> const model::Scene*;
    /// The beat hit sounding this tick, `sampleCount` samples long, or empty.
    auto BeatHitForTick(size_t sampleCount) -> std::vector<float>;
    /// What every scene's presets hear this tick, after FeedAudioToScenes(*pcm): what's wired into
    /// each one's Audio input, silence for those with nothing wired. `input`: there was input audio
    /// this tick; without it, only the live scene's wired presets hear the hit. Second: the live
    /// scene's wired presets with `hit` (the beat hit, as long as `pcm`, or empty) mixed in, for
    /// the live lane.
    auto HeardAudioNow(const PcmChunk& pcm, bool input, const std::vector<float>& hit) const
        -> std::pair<HeardAudio, HeardAudio>;
    /// The live scene's Number outputs now (none without a live scene).
    auto LiveSceneSignals() const -> model::SignalValues;

    // EngineSwitchers.cpp: the live scene's switchers and the videos they need.

    /// The clock of switcher `switcherId` of scene `index`; null unless it's live and running.
    auto LiveSwitcherClock(int index, const std::string& switcherId) -> SwitcherClock*;
    auto LiveSwitcherClock(int index, const std::string& switcherId) const -> const SwitcherClock*;
    void StepLiveSwitchers();
    /// No scene is live: forgets the switchers and the live program.
    void StopLiveSwitchers();
    /// Releases the preset switcher's prepared next entry, if any.
    void ClearNextEntry();
    /// Compiles the live program for the switchers' selection. A video switcher that moved on
    /// changes the live scene's video (and maybe its effects): every instance of the scene gets the
    /// new lane plan, and the new videos play from their start points.
    void CompileLiveProgram(const model::Scene& scene, int live, bool moved);
    /// The videos not on screen yet that each video switcher on the live path would show when it
    /// moves on.
    auto UpcomingVideos(const model::Scene& scene, int live) const
        -> std::vector<model::VideoSource>;
    void StepPresetSwitcher(const model::Scene& scene, int index, double now);
    void RestartPresetClockIfNeeded(const model::Scene& scene, SwitcherClock& clock, double now);
    void PrepareNextEntry(const model::Scene& scene,
                          int index,
                          const model::SwitcherParams& params,
                          SwitcherClock& clock);
    void SwitchToNextEntryWhenDue(const model::Scene& scene,
                                  int index,
                                  const model::SwitcherParams& params,
                                  SwitcherClock& clock,
                                  double now);
    /// Mixes the preset that was live into the picture until the fade to the new one ends.
    void StartFade(int fromItem);
    /// Follows the preset switcher's fade, and ends it with it.
    void FollowFade(const model::Scene& scene);
    void EndFade();
    /// Which entry's plan the outgoing instance of `scene` draws, if it's known: an edit reaches it too.
    auto OutgoingItem(const model::Scene& scene) const -> std::optional<int>;
    void LogPresetSwitch(const model::Scene& scene, int index, int item, model::IntervalUnit unit);
    auto StepVideoSwitchers(const model::Scene& scene, double now) -> bool;
    /// Steps one video switcher, with an input wired. True if it moved on.
    auto StepVideoSwitcher(const model::Scene& scene,
                           const model::Node& node,
                           double now) -> bool;
    auto VideoNeedsNow() const -> VideoNeeds;
    auto OnScreenVideos() const -> std::vector<VideoUse>;
    auto NearbyVideos() const -> std::vector<model::VideoSource>;

    // EngineNodeCosts.cpp: what each node of the live scene costs.

    /// Once a second: the live scene's costliest nodes, to the metrics.
    void ReportCostliestNodes();
    /// "Raymarch (12.3 ms)": the live scene's costliest node, or "" before it's measured.
    auto CostliestLiveNode() const -> std::string;
    /// Asks the video provider for the live scene's frames, timing each one's decoding and upload
    /// (CPU time).
    auto TakeLiveVideoFrames() -> SceneVideoFrames;

    // EngineNodePictures.cpp: what each node of the live scene makes.

    /// Forgets the pictures of nodes that `performance`'s canvases no longer have. With its groups,
    /// not flattened: pictures are kept by the canvas's own nodes, a group's under the group.
    void ForgetGoneNodePictures(const model::Performance& performance);

    // EngineStatus.cpp: measurements and what the UI reads.

    /// Counts the live scene's ticks and measures its entry on screen once it has settled.
    void MeasureLiveEntry();
    /// Counts a tick with no new live frame, and why.
    void CountHeldTick();
    void MeasureWarmedPreset(const LaneEvent& event);
    /// A prepared instance's entry, whatever it draws: measured by entry, its errors on the node
    /// that failed.
    void MeasurePreparedEntry(const LaneEvent& event);
    /// Fills in the live preset switcher's countdown, if scene `index` switches presets.
    void AddSwitcherCountdown(SceneInfo& info, int index, const model::Scene& scene) const;
    /// Share of scene `index`'s live ticks without a new frame; -1 until live for a second.
    auto DroppedFraction(int index) const -> double;
    /// The entry scene `scene` shows: the live one's now, any other's first.
    auto CurrentItem(int scene) const -> int;
    /// The preset file of entry `item` of `scene` when it's that entry's only preset
    /// (Measurements::Measured).
    static auto LonePreset(const model::Scene& scene, int item) -> std::string;

    /// Image nodes' textures, shared by every lane; declared first, so the lanes go first.
    std::shared_ptr<ImageTextures> m_images = std::make_shared<ImageTextures>();
    /// The canvas's pictures of nodes, likewise.
    std::shared_ptr<NodePictures> m_nodePictures = std::make_shared<NodePictures>();
    std::vector<std::unique_ptr<Lane>> m_lanes;
    VideoProvider* m_videoProvider{nullptr};

    /// The live scene's switchers: one clock each, by switcher node id. Every switcher starts over when
    /// the scene is entered.
    struct LiveSwitchers
    {
        int scene{-1};
        InstanceId presetInstance{0}; //!< The live instance the preset switcher's clock follows.
        int preparedInput{-1};        //!< The preset switcher's input prepared as the next entry.
        std::map<std::string, SwitcherClock> clocks;
    };
    LiveSwitchers m_switchers;

    /// Files that went away while a scene shows them, from memory, by the scene's id
    /// (EngineLostFiles.cpp).
    std::map<std::string, std::set<std::filesystem::path>> m_lostOnScreen;
    RenderProgram m_liveProgram;             //!< For the live scene's current selection.
    std::vector<VideoUse> m_liveVideos;      //!< The videos m_liveProgram shows (for a handover).
    std::vector<model::VideoSource> m_upcoming;
    std::vector<model::VideoSource> m_switchedTo;
    std::vector<RenderProgram> m_entryPrograms; //!< Per scene: what it shows when it starts.
    std::mt19937 m_random{std::random_device{}()};
    ClockInput m_clock;
    double m_now{0.0};          //!< The engine clock's seconds at the last Tick.
    BeatHitClock m_beatHitClock;
    BeatHitSynth m_beatHitSynth;
    int m_sampleRate{48000};
    ScenePool m_pool;
    model::Performance m_performance;
    int m_width{1920};
    int m_height{1080};
    std::vector<std::string> m_texturePaths;
    int m_presetFps{Lane::kDefaultPresetFps};
    bool m_shaderReloadsFrozen{false};
    bool m_waitsForLetters{false};
    bool m_prewarm{true};

    std::mutex m_eventMutex;
    std::deque<LaneEvent> m_events; //!< Filled by lane threads.

    int m_liveLane{-1};
    InstanceId m_liveInstance{0};
    /// What decoding and uploading takes a frame, in ms, by live Video node.
    std::map<std::string, double> m_liveVideoMs;

    struct LaneInstance
    {
        int lane{-1};
        InstanceId instance{0};
        int scene{-1};
        std::vector<VideoUse> videos;        //!< The videos it was showing.
        model::SignalValues fadeSignals{};   //!< How far its switchers were (AddFadeSignals).
        int item{0};                   //!< Its preset entry; known for a fade.
        /// A preset switcher fades from it: it's mixed into the picture meanwhile.
        bool fades{false};
    };
    LaneInstance m_handover;        //!< Outgoing live instance, still rendering until the new one has a frame.
    LaneInstance m_handoverRelease; //!< Set while executing an Activate's commands.
    /// The newest picture of each side of a fade, kept for ticks when only one of them has a new one.
    PublishedFrame m_fadeFrom;
    PublishedFrame m_fadeTo;
    float m_fadeMix{1.f}; //!< How much of the picture is m_fadeTo this tick.
    std::unique_ptr<PictureMixer> m_mixer;
    long long m_tick{0};
    long long m_lastPresentedTick{-1};
    metrics::LaneFrameTimes m_presentedTimes;
    FrameStamps m_tickStamps; //!< This tick's, handed to every lane.

    Measurements m_measurements;
    /// An instance being prepared: what its Prepared event is measured by.
    struct Preparing
    {
        std::string scene; //!< Its scene's id.
        int item{0};       //!< Its entry.
        std::vector<std::pair<std::string, std::string>> presets; //!< The node and file of each preset it loads.
    };
    std::map<InstanceId, Preparing> m_preparing;
    FileWatcher m_shaderFiles;                         //!< The ISF files of the loaded performance.
    std::chrono::steady_clock::time_point m_shadersPolled;
    int m_warmDone{0};
    int m_warmTotal{0};
    int m_nextWarmLane{0};

    GLuint m_presentedTexture{0};
    GLuint m_presentFbo{0};
    GLuint m_readFbo{0};
    GLsync m_presentFence{nullptr};
    long long m_presentedFrames{0};
    long long m_heldTicks{0};
    long long m_heldWaitingTicks{0};
    long long m_heldNearCutTicks{0};
    long long m_lastActivateTick{-1000};
    std::map<int, long long> m_heldByScene;
    std::map<int, long long> m_liveTicksByScene;
    float m_audioLevel{0.f};
    double m_lastInputAt{-1.0e9}; //!< The engine clock's seconds when input audio last came.
    /// Each scene's Envelopes, Beats and Bands, by scene id.
    std::map<std::string, SceneAudio> m_sceneAudio;
    /// Each scene's LFOs following a Beat's tempo: the beats they've counted, by scene id.
    std::map<std::string, LfoBeatCounter> m_lfoBeats;
    SmoothGlides m_smoothGlides;
    SpeedPlaces m_speedPlaces;
    std::optional<double> m_audioLatencyMs; //!< What Beat nodes lead by (SetAudioLatency).
    SourceAudio m_sources; //!< This tick's audio for each Audio In source.
    /// Each scene's Number outputs as of the last tick, by scene id: what its math nodes hold while they have
    /// no answer (model::SignalInputs::previous).
    std::map<std::string, model::SignalValues> m_lastSignals;
};

} // namespace gv::engine
