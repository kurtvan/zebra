#pragma once

#include "engine/BeatGrid.hpp"
#include "engine/BeatHit.hpp"
#include "engine/EngineClock.hpp"
#include "engine/FileWatcher.hpp"
#include "engine/Measurements.hpp"
#include "engine/Lane.hpp"
#include "engine/RenderPlan.hpp"
#include "engine/SceneAudio.hpp"
#include "engine/ScenePool.hpp"
#include "engine/SourceAudio.hpp"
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

    auto operator==(const VideoUse&) const -> bool = default;
};

/// What the video sources should do this frame. The engine works it out from the scenes and their
/// switchers, and hands it to the VideoProvider at the start of every Tick.
struct VideoNeeds
{
    /// Playing: the outgoing scene of a handover, a pending trigger's scene, then the live scene (so the
    /// live scene's loop setting wins for a video they share).
    std::vector<VideoUse> onScreen;
    /// The live scene's next video (a video switcher's next input): waiting paused at its start point.
    std::optional<model::VideoSource> upcoming;
    /// A video switcher moved on to these this frame (or jumped to them): each plays from its start point.
    std::vector<model::VideoSource> switchedTo;
    /// The first video of the scenes around the live one: paused, with a frame kept ready for a cut.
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

    /// Jumps video switcher `switcherId` of the live scene `index` to `input`: that video from its start
    /// point, and a whole interval before the next. Preset switchers jump with TriggerItem.
    void JumpVideo(int index, const std::string& switcherId, int input);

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
    void Tick(const EngineClock& clock, const float* samples, size_t frames, float gain, const TrackAudio* tracks = nullptr);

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

    /// Copies the newest live frame into the presented texture, waiting for it on the GPU. Call once per
    /// output frame on one GL context (the output context). Returns the presented texture (black until
    /// the first scene is live).
    auto Present() -> GLuint;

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
    /// What the live scene draws now: its preset node, video source node and branches. Empty with no live scene.
    auto LivePlan() const -> const RenderPlan&
    {
        return m_livePlan;
    }
    /// Switcher `switcherId` of scene `index`, if that's the live scene.
    auto Switcher(int index, const std::string& switcherId) const -> std::optional<SwitcherState>;
    /// The video scene `index` shows: the live scene's now, any other's when it starts. Nullopt: no video.
    auto VideoSourceOf(int index) const -> std::optional<model::VideoSource>;
    auto PendingScene() const -> int
    {
        return m_pool.PendingScene();
    }
    auto Scene(int index) const -> SceneInfo;
    /// Why `node` of scene `index` doesn't draw on its last try (a preset that didn't load, a shader that didn't
    /// compile: the loader's or compiler's message), or "".
    auto NodeError(int index, const model::Node& node) const -> std::string;

    /// Everything learned about preset files this session (for the library index).
    auto PresetMeasurements() const -> std::vector<PresetMeasurement>
    {
        return m_measurements.Presets();
    }
    auto GetStats() const -> Stats;

private:
    void Execute(std::vector<PoolCommand> commands);
    void HandleEvent(const LaneEvent& event);
    void QueueWarm(int scene, const std::string& path, int excludeLane);
    void FinishHandover();
    void UpdateSwitchers();
    void UpdatePresetSwitcher(const model::Scene& scene, int index, double now);
    auto UpdateVideoSwitchers(const model::Scene& scene, double now) -> bool;
    /// Which input each switcher of scene `index` passes for preset entry `item`: the live scene's video
    /// switchers as they're running, every other's first wired input.
    auto SelectionFor(int index, const model::Scene& scene, int item) const -> SwitcherSelection;
    auto PlanFor(int index, const model::Scene& scene, int item) const -> LanePlan;
    void RefreshLivePlans();
    /// A few times a second: gives the instances of scenes whose ISF shader files were saved again new plans,
    /// so their lanes compile the new versions (and keep the old ones if they don't compile).
    void ReloadChangedShaders();
    auto Needs() const -> VideoNeeds;
    /// The entry scene `scene` shows: the live one's now, any other's first.
    auto CurrentItem(int scene) const -> int;
    /// The preset file of entry `item` of `scene` when it's that entry's only preset (Measurements::Measured).
    static auto LonePreset(const model::Scene& scene, int item) -> std::string;
    void CreatePresentTargets();
    /// Feeds this tick's audio (silence without any) to every scene's Bands, Envelopes and presets, whether live or
    /// not, so the canvas shows them moving while a scene is being built. `pcm` must live until the lanes are fed.
    void FollowAudio(const std::vector<float>& pcm, const TrackAudio* tracks);
    /// What every scene's presets hear this tick, after FollowAudio(*pcm): what's wired into each one's Audio
    /// input, silence for those with nothing wired. `input`: there was input audio this tick; without it, only
    /// the live scene's wired presets hear the hit. Second: the live scene's wired presets with `hit` (the beat
    /// hit, as long as `pcm`, or empty) mixed in, for the live lane.
    auto HeardAudioNow(const PcmChunk& pcm, bool input, const std::vector<float>& hit) const -> std::pair<HeardAudio, HeardAudio>;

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
    bool m_videoJumped{false};               //!< JumpVideo since the last UpdateSwitchers.
    RenderPlan m_livePlan;                   //!< For the live scene's current selection.
    std::optional<VideoUse> m_liveVideo;     //!< The video m_livePlan shows (kept for a handover).
    std::optional<model::VideoSource> m_upcoming;
    std::vector<model::VideoSource> m_switchedTo;
    std::vector<RenderPlan> m_entryPlans;    //!< Per scene: what it shows when it starts.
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
    bool m_prewarm{true};

    std::mutex m_eventMutex;
    std::deque<LaneEvent> m_events; //!< Filled by lane threads.

    int m_liveLane{-1};
    InstanceId m_liveInstance{0};

    struct LaneInstance
    {
        int lane{-1};
        InstanceId instance{0};
        int scene{-1};
        std::optional<VideoUse> video; //!< The video it was showing.
    };
    LaneInstance m_handover;        //!< Outgoing live instance, still rendering until the new one has a frame.
    LaneInstance m_handoverRelease; //!< Set while executing an Activate's commands.
    long long m_tick{0};
    long long m_lastPresentedTick{-1};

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
    /// Each scene's Envelopes and Bands, by scene id.
    std::map<std::string, SceneAudio> m_sceneAudio;
    SourceAudio m_sources; //!< This tick's audio for each Audio In source.
    /// Each scene's Number outputs as of the last tick, by scene id: what its math nodes hold while they have
    /// no answer (model::SignalInputs::previous).
    std::map<std::string, model::SignalValues> m_lastSignals;
};

} // namespace gv::engine
