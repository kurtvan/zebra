// A lane: a worker thread with its own GL context that prepares scenes and draws the live one. The
// engine queues jobs and ticks here; the lane reports back with LaneEvents and publishes frames.
// Its code is split by job: Lane.cpp (jobs, the loop), LanePrepare, LaneTick, LaneDraw, and more.

#pragma once

#include "common/Profiler.hpp"
#include "common/metrics/FrameClock.hpp"
#include "common/metrics/Metrics.hpp"
#include "engine/EngineClock.hpp"
#include "engine/NodeCostMeter.hpp"
#include "engine/NodePictures.hpp"
#include "engine/PresetClock.hpp"
#include "engine/RenderPlan.hpp"
#include "engine/ScenePool.hpp"
#include "engine/StepPictures.hpp"
#include "engine/VideoChain.hpp"

#include <projectM-4/projectM.h>

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace gv::engine {

using PcmChunk = std::shared_ptr<const std::vector<float>>; //!< Interleaved stereo float samples.
/// What a tick's presets hear, by LanePlan::audio: what's wired into each one's Audio input.
using HeardAudio = std::map<std::string, PcmChunk>;

/// The current frame of a video.
struct VideoFrame {
    GLuint texture{0};     //!< GL_TEXTURE_2D, bottom-up; 0 means nothing to blend this frame.
    GLsync fence{nullptr}; //!< Signalled when `texture` is written; owned by the producer.
};

/// The current frame of each video a scene shows, by its Video node's id.
using SceneVideoFrames = std::map<std::string, VideoFrame>;

/// When what a tick's frame shows happened, on the profiler's clock, for the latency metrics.
struct FrameStamps {
    std::uint64_t modulatedNs{0}; //!< When the engine worked out the tick's signals.
    std::uint64_t audioNs{0};     //!< When the tick's newest input audio arrived; 0: none.
    std::uint64_t drawStartNs{0}; //!< When the lane started drawing the tick's frame.
};

/// Something a lane finished, reported to the engine (from the lane thread).
struct LaneEvent {
    enum class Type
    {
        Prepared,       //!< An instance is ready (or failed: ok == false).
        Warmed,         //!< A throwaway pre-warm finished.
        ShaderCompiled, //!< An ISF shader compiled (ok) or didn't (error, the compiler's message).
    };

    Type type{Type::Prepared};
    int lane{-1};
    InstanceId instance{0};
    int scene{-1};
    std::string presetPath;
    std::string node;       //!< Prepared, failed: the node whose file didn't load.
    std::string shaderPath; //!< ShaderCompiled: the shader's file.
    bool ok{false};
    std::string error;
    double prepareMs{0.0};
    /// Second warm-up frame: a steady-state estimate (first frames include compile work).
    double frameMs{0.0};
};

/// A frame the live lane rendered and published for the output thread.
struct PublishedFrame {
    GLuint texture{0};
    GLsync fence{nullptr}; //!< Ownership passes to whoever takes the frame.
    long long tick{-1};
    InstanceId instance{0};
    FrameStamps stamps;
    std::uint64_t publishedNs{0}; //!< When the lane finished it, on the profiler's clock.
};

/// The Texts that entry `item` of `scene` can show and `plan` doesn't draw now: those behind other
/// inputs of its Switchers (LanePlan::waitingTexts). `scene` has no groups.
auto WaitingTexts(const model::Scene& scene, int item, const LanePlan& plan)
    -> std::vector<TextStep>;

/// A worker thread with its own GL context in the output share group, hosting projectM instances.
///
/// Every instance is created, prepared, rendered and destroyed on its lane and never changes
/// context, so projectM's per-context objects (VAOs, FBOs) are never shared (technical doc
/// section 4). The lane marked live renders its live instance once per tick into one of three
/// shared slot textures and publishes a fence. Ticks take priority over queued preparation work;
/// quick jobs (edits, releases) go first.
class Lane
{
public:
    using EventSink = std::function<void(LaneEvent)>;
    /// Dropped prepares (their instances) and warm-ups (their scenes and presets).
    using CancelledJobs =
        std::pair<std::vector<InstanceId>, std::vector<std::pair<int, std::string>>>;

    /// `window` and `context` must be dedicated to this lane; the context must already share with
    /// the output context. Image nodes draw from `images` and the canvas's pictures of nodes go to
    /// `pictures`: the engine's lanes share both.
    Lane(int id,
         SDL_Window* window,
         SDL_GLContext context,
         EventSink sink,
         std::shared_ptr<ImageTextures> images = std::make_shared<ImageTextures>(),
         std::shared_ptr<NodePictures> pictures = std::make_shared<NodePictures>());
    ~Lane();

    Lane(const Lane&) = delete;
    auto operator=(const Lane&) -> Lane& = delete;

    /// Render size, texture search paths and the frame rate presets are told they run at
    /// (projectm_set_fps: some presets count frames), applied to slot textures and every hosted
    /// instance; and whether frames wait for a Text's new letters (VideoChain::WaitForLetters).
    void Configure(int width,
                   int height,
                   std::vector<std::string> texturePaths,
                   int presetFps = kDefaultPresetFps,
                   bool waitForLetters = false);

    static constexpr int kDefaultPresetFps = 60; //!< projectM's own default.

    void
    Prepare(InstanceId instance, int scene, std::string presetPath, LanePlan plan, bool priority);

    /// Throwaway load + warm-up so the driver's shader cache is hot for `presetPath`.
    void Warm(int scene, std::string presetPath);

    void Release(InstanceId instance);

    /// Changes how a hosted instance draws its video (branches and their effects) without
    /// re-preparing it. Its ISF nodes keep their buffers; those of nodes the plan no longer has are
    /// freed. Presets of the chain with the same file keep their instances; new ones are loaded
    /// here (Prepare loads a whole chain ahead). An instance whose Prepare is still queued is
    /// prepared with `plan` instead.
    void SetPlan(InstanceId instance, LanePlan plan);

    /// Clears the buffers of ISF node `node` in a hosted instance, so its shader starts fresh.
    void ResetShader(InstanceId instance, std::string node);

    /// Drops queued (not started) Prepare and Warm jobs. Returns the dropped prepares and warm
    /// scenes.
    auto CancelQueued() -> CancelledJobs;

    /// Which hosted instance renders on ticks (0: none).
    void SetLive(InstanceId instance);

    /// Feeds each hosted instance its plan's entry of `audio` (nothing if it has none) and, if
    /// live, renders one frame, drawing `videos` through its plan. `signals` move the live
    /// instance's modulated effects (Modulated). `seconds`: the engine clock's time
    /// (EngineClock::Seconds), what its ISF shaders' TIME follows. Coalesces with an unprocessed
    /// tick (the audio adds up; the newest video frames, signals, time and stamps win).
    void Tick(HeardAudio audio,
              long long tick,
              SceneVideoFrames videos,
              model::SignalValues signals = {},
              double seconds = 0.0,
              FrameStamps stamps = {});

    /// The newest published frame not yet taken, or tick -1.
    auto TakeLatest() -> PublishedFrame;

    /// Waits until the lane has finished `tick` (drawn its frame, or found nothing to draw) or
    /// `deadline` passes. Returns whether it finished in time.
    auto WaitForTick(long long tick, std::chrono::steady_clock::time_point deadline) -> bool;

    auto Id() const -> int
    {
        return m_id;
    }
    auto QueuedJobs() const -> size_t;

    /// Average CPU time of live renders over the last ticks (ms).
    auto LiveRenderMs() const -> double;

    /// Average GPU time of live renders over the last ticks (ms), from timer queries.
    auto LiveGpuMs() const -> double;

    /// How many particles are alive in Particles node `node`. Nullopt: its last live frame didn't
    /// draw it.
    auto ParticlesAlive(const std::string& node) const -> std::optional<int>;

    /// What each node of the scene live here costs a frame, costliest first.
    auto NodeCosts() const -> std::vector<NodeCost>
    {
        return m_costs.Costs();
    }

    /// Tests: makes every live render take at least `ms` longer, like a heavy preset.
    void SetTickDelayForTests(int ms)
    {
        m_tickDelayMs = ms;
    }

private:
    struct Job {
        enum class Type
        {
            Prepare,
            Warm,
            Release,
            Configure,
            SetPlan,
            ResetShader,
            Shutdown,
        };
        Type type{Type::Prepare};
        InstanceId instance{0};
        int scene{-1};
        std::string presetPath;
        std::string node; //!< ResetShader
        int width{0};
        int height{0};
        std::vector<std::string> texturePaths;
        int presetFps{kDefaultPresetFps};
        bool waitForLetters{false};
        LanePlan plan;
    };

    /// What a tick's presets hear, by LanePlan::audio, in the order the chunks came.
    using TickAudio = std::map<std::string, std::vector<PcmChunk>>;

    struct PendingTick {
        bool has{false};
        InstanceId live{0}; //!< The live instance as the lane took the tick, whose signals it has.
        TickAudio audio;
        long long tick{-1};
        SceneVideoFrames videos;
        model::SignalValues signals;
        /// Those of the ticks this one replaced before they were drawn, oldest first.
        std::vector<model::SignalValues> missedSignals;
        double seconds{0.0}; //!< Engine clock.
        FrameStamps stamps;
    };

    /// What the job loop does next: a job, or (with none) the pending tick.
    struct Work {
        std::optional<Job> job;
        PendingTick tick;
    };

    /// The preset's own texture that a Texture branch draws into, with a copy of the original
    /// image.
    struct TextureOverride {
        GLuint texture{0}; //!< Owned by projectM; 0: the preset has no such image (logged once).
        int width{0};
        int height{0};
        GLuint fbo{0};    //!< Draws into `texture`.
        GLuint backup{0}; //!< The original image, restored on detach.
        GLuint backupFbo{0};
    };
    using TextureOverrides = std::map<std::string, TextureOverride>;

    /// A preset of a hosted scene's chain (LanePlan::chain), rendered before the top one.
    struct ChainPreset {
        /// Null: its file didn't load (on an edit); its frame is black.
        projectm_handle handle{nullptr};
        std::string path;
        TextureOverrides textures;
    };

    /// A scene prepared on this lane.
    struct Hosted {
        /// The top preset; null for a picture with no preset (LanePlan::picture).
        projectm_handle handle{nullptr};
        LanePlan plan; //!< How the scene draws its video.
        TextureOverrides textures;
        /// Its ISF nodes' buffers: kept while it's hosted, prepared or live.
        IsfNodeBuffers buffers;
        std::vector<ChainPreset> chain; //!< One per LanePlan::chain step, in order.
        std::string path;               //!< The top preset's file; empty without one.
    };

    /// Where a preset's input pictures go this frame (RunBranches): its layers, and its textures.
    struct PresetInputs {
        projectm_handle instance{nullptr};
        TextureOverrides* overrides{nullptr}; //!< Null: a warm-up, which draws no Texture inputs.
        GLuint feedback{0};
        GLuint beforeComposite{0};
        std::vector<GLuint> onTop; //!< Composited over the rendered frame.
    };

    // The job queue and loop (Lane.cpp).

    /// Quick jobs (edits, releases, settings) load no preset, so they go before a pending tick;
    /// slow ones wait.
    static auto IsQuick(const Job& job) -> bool;
    /// Queues `job`: at the back, or at the front behind the quick jobs already there. Replaces a
    /// queued SetPlan for the same instance.
    void Push(Job job, bool front);
    /// The queued Prepare of `instance`, or the end of the queue. The caller holds m_mutex.
    auto FindQueuedPrepare(InstanceId instance) -> std::deque<Job>::iterator;
    /// The lane thread: runs jobs and draws ticks until it's shut down.
    void RunJobLoop();
    /// Tells the metrics how many ISF programs and field shaders the lane holds.
    void ReportCacheSizes();
    /// Waits for a tick or a job. Ticks first, unless a quick job is waiting.
    auto WaitForWork() -> Work;
    void RunJob(const Job& job);
    /// The trace's name for a job of `type`.
    static auto ZoneNameOf(Job::Type type) -> const char*;
    /// Applies an edited plan to a hosted instance (SetPlan).
    void ApplyPlan(InstanceId instance, const LanePlan& plan);
    /// Clears the buffers of ISF node `node` in a hosted instance (ResetShader).
    void ResetShaderBuffers(InstanceId instance, const std::string& node);
    /// Destroys everything the lane made on its context and lets go of the context.
    void ShutDown();

    // Preparing and releasing scenes, and the lane's settings (LanePrepare.cpp).

    /// Loads a scene's presets and warms them up. `keep`: host it (Prepare); otherwise it's a
    /// throwaway that only heats the driver's shader cache (Warm).
    void PrepareSceneInstance(const Job& job, bool keep);
    /// True (and forgets it) if `instance` was released while queued or being prepared.
    auto TakeReleased(InstanceId instance) -> bool;
    /// The prepare's event to report, before anything is loaded.
    auto StartPreparedEvent(const Job& job, bool keep) const -> LaneEvent;
    /// Loads the scene's top preset and the presets chained into it; a failure sets `event`'s
    /// error, preset and node.
    void LoadScenePresets(const Job& job, Hosted& hosted, LaneEvent& event);
    /// Compiles the scene's shaders and draws two warm-up frames. Returns the second's time (ms).
    auto WarmUpScene(const LanePlan& plan, Hosted& hosted) -> double;
    void DrawWarmUpFrame(const LanePlan& plan, Hosted& hosted, const VideoTextures& videos);
    /// A 1x1 black texture to warm up video scenes with (compiles the blends), made once.
    auto PlaceholderVideo() -> GLuint;
    /// Takes the warm-up's pictures out of the scene's presets' layers.
    static void DetachLayerTextures(const LanePlan& plan, const Hosted& hosted);
    auto CreateInstance() -> projectm_handle;
    /// A new instance with the preset at `path` loaded, or null with `error` set.
    auto LoadPreset(const std::string& path, std::string& error) -> projectm_handle;
    /// Matches the chain's instances to `plan`'s chain: kept by file, loaded if new, destroyed if
    /// gone.
    void Rechain(InstanceId id, Hosted& hosted, const LanePlan& plan);
    /// The preset of `chain` with `step`'s file, taken out with its textures restored, or a new
    /// one.
    auto TakeOrLoadChainPreset(InstanceId id, std::vector<ChainPreset>& chain, const LaneStep& step)
        -> ChainPreset;
    void ReleaseInstance(InstanceId instance);
    void DestroyHostedInstance(InstanceId instance);
    void
    DestroyHosted(Hosted& hosted); //!< Its instances and the lane's objects for their textures.
    void DestroyChainPreset(ChainPreset& preset);
    void DestroyInstance(projectm_handle instance); //!< Null: nothing.
    /// Applies a Configure job: texture paths, preset frame rate and render size.
    void ApplySettings(const Job& job);
    /// Tells every hosted projectM instance (top and chained presets) the frame rate it runs at.
    void SetPresetFps(int fps);
    /// Calls `apply` with every hosted projectM instance: top and chained presets.
    void ForEachPreset(const std::function<void(projectm_handle)>& apply);

    // The live tick (LaneTick.cpp).

    /// Feeds every hosted preset its audio and, if one is live here, draws and publishes a frame.
    void DrawLiveFrame(PendingTick tick);
    void FeedTickAudio(const TickAudio& audio);
    /// A different instance went live (or none): it starts fresh.
    void StartLiveInstance(InstanceId live, double seconds);
    void SleepForTestDelay() const;
    void AdvanceShaderClock(double seconds);
    /// Reads the GPU time of earlier frames whose timer query has finished, without waiting.
    void ReadFinishedGpuTimes();
    /// Draws the live scene into `slot`, timed whole on the GPU or node by node (NodeCostMeter).
    void DrawTimedLiveScene(Hosted& hosted,
                            const VideoTextures& videos,
                            const model::SignalValues& signals,
                            int slot);
    void DrawLiveScene(Hosted& hosted,
                       const VideoTextures& videos,
                       const model::SignalValues& signals,
                       RenderTarget frame);
    /// Notes how many of `particles` are alive, for the canvas to read.
    void CountParticles(const scene3d::ParticleSystems& particles);
    /// Copies the dots that the canvas's previews asked for (ParticleCopies). It moves none.
    void CopyAskedDots(const Hosted& hosted);
    void HandOffFrame(PublishedFrame frame, std::chrono::steady_clock::time_point start);
    void PublishFrame(PublishedFrame frame, double renderMs);
    void NoteTickFinished(long long tick);
    /// Won't draw the pending tick, if there is one. Its audio is still heard, and its signals are
    /// kept as missed. The caller holds m_mutex.
    void DropUndrawnTick();
    /// Forgets the published frame: one not taken yet belongs to an instance no longer live.
    void DiscardPublishedFrame();
    /// Deletes the published frame's fence if nobody took it. The caller holds m_publishMutex.
    void DeleteUntakenFence();
    /// Seconds on the engine clock (live or stepped) as of the newest tick; projectM's frame time
    /// counts from each instance's creation on it (PresetClock). Warm-up frames between ticks reuse
    /// the newest tick's seconds.
    auto ClockSeconds() const -> double;

    // Drawing (LaneDraw.cpp).

    /// Renders the hosted scene's chain, each preset into its step target, then its top preset into
    /// `frame`. A warm-up draws no texture inputs.
    void RenderPresets(Hosted& hosted,
                       const VideoTextures& videos,
                       bool warm,
                       const model::SignalValues& signals,
                       RenderTarget frame);
    /// Draws what the scene's Feedback nodes show on the next frame. Its presets are drawn by now.
    void KeepPictures(Hosted& hosted, const model::SignalValues& signals);
    /// Renders the top preset, what's wired into it included, into `target`.
    void DrawTopPreset(Hosted& hosted,
                       const VideoTextures& videos,
                       bool warm,
                       const model::SignalValues& signals,
                       const std::vector<GLuint>& frames,
                       RenderTarget target);
    /// Renders the chain's presets into their step targets. Returns their frames, in order.
    auto RenderChainPresets(Hosted& hosted,
                            const VideoTextures& videos,
                            bool warm,
                            const model::SignalValues& signals) -> std::vector<GLuint>;
    /// Renders one preset (node `presetNode`) with its inputs into `fbo` (RunBranches), On top
    /// textures over it; black with no instance.
    void DrawPreset(projectm_handle instance,
                    const std::string& presetNode,
                    const std::vector<VideoBranch>& branches,
                    const std::vector<StepFeed>& feeds,
                    const std::vector<GLuint>& frames,
                    const VideoTextures& videos,
                    TextureOverrides* overrides,
                    IsfNodeBuffers& buffers,
                    const model::SignalValues& signals,
                    GLuint fbo);
    /// Composites `onTop` over the finished frame in `fbo` (not fed back; the feedback layer is).
    void CompositeOnTop(const std::vector<GLuint>& onTop, GLuint fbo);
    /// Runs a preset's video `branches` on `videos` and, with `feeds`, the chain's `frames` rendered
    /// before it, and sets the instance's layers. Texture inputs are drawn only with `overrides`
    /// (hosted instances, not warm-ups). Returns the On top textures, to composite over the
    /// rendered frame.
    auto RunBranches(projectm_handle instance,
                     const std::vector<VideoBranch>& branches,
                     const std::vector<StepFeed>& feeds,
                     const std::vector<GLuint>& frames,
                     const VideoTextures& videos,
                     TextureOverrides* overrides,
                     IsfNodeBuffers& buffers,
                     const model::SignalValues& signals) -> std::vector<GLuint>;
    /// Draws each video branch that has something to draw and feeds it to its preset input.
    void DrawVideoBranches(const std::vector<VideoBranch>& branches,
                           const VideoTextures& videos,
                           IsfNodeBuffers& buffers,
                           const model::SignalValues& signals,
                           PresetInputs& inputs);
    /// Feeds the chain's earlier frames to their preset inputs, through their effects if they have
    /// any, drawn in branch targets from `firstTarget` on.
    void DrawChainFeeds(const std::vector<StepFeed>& feeds,
                        size_t firstTarget,
                        const std::vector<GLuint>& frames,
                        IsfNodeBuffers& buffers,
                        const model::SignalValues& signals,
                        PresetInputs& inputs);
    /// A branch a generator starts needs no video, but a working program: without one it feeds
    /// nothing.
    auto BranchIsDrawn(const VideoBranch& branch,
                       const VideoTextures& videos,
                       IsfNodeBuffers& buffers) const -> bool;
    /// A picture (a video branch's, or an earlier preset's frame) into one of the preset's inputs.
    void FeedPresetInput(PresetInputs& inputs,
                         model::PresetLayer layer,
                         const std::string& textureName,
                         GLuint texture,
                         GLuint fbo);
    /// Draws the picture in `fbo` into the preset's own texture `name`, unless warming up.
    void DrawIntoPresetTexture(PresetInputs& inputs, const std::string& name, GLuint fbo);
    /// An instance with no top preset (LanePlan::picture): draws its picture of `videos` straight
    /// into `fbo`, after the presets its ISF shaders read; black with no branch. `warm`: as for
    /// RenderPresets.
    void DrawPicture(Hosted& hosted,
                     const VideoTextures& videos,
                     bool warm,
                     const model::SignalValues& signals,
                     GLuint fbo);
    /// Draws `input` through `steps` (modulated by `signals`) over black into all of `fbo`
    /// (VideoChain::DrawPicture). `frame`: the input is a preset's frame (VideoChain::RunSteps'
    /// opaque).
    void DrawSteps(GLuint input,
                   const std::vector<VideoStep>& steps,
                   const model::SignalValues& signals,
                   IsfNodeBuffers& buffers,
                   GLuint fbo,
                   bool frame);
    /// Draws `input` through `steps` (modulated by `signals`) into branch target `index`, which it
    /// returns.
    auto RunSteps(GLuint input,
                  const std::vector<VideoStep>& steps,
                  size_t index,
                  const model::SignalValues& signals,
                  IsfNodeBuffers& buffers,
                  bool frame) -> RenderTarget;
    /// Targets[index] at render size, creating it (and those before it) if needed.
    auto BranchTarget(std::vector<RenderTarget>& targets, size_t index) -> RenderTarget;
    void CreateTargets();
    void DestroyTargets();
    void DestroySlotTargets();
    void DestroyBranchTargets();

    // Preset texture overrides (LaneTextures.cpp).

    /// The override of the preset's texture `name`, made on first use; null if it can't be drawn
    /// into (logged once).
    auto FindOrCreateOverride(InstanceId id,
                              projectm_handle instance,
                              const std::string& name,
                              TextureOverrides& overrides) -> TextureOverride*;
    /// Takes over the preset's texture `name`: an FBO onto it and a copy of its image. False (and
    /// `override` empty) if the preset has no such texture or it can't be drawn into.
    auto CreateOverride(InstanceId id,
                        projectm_handle instance,
                        const std::string& name,
                        TextureOverride& override) -> bool;
    /// Restores the original images of the textures a preset's `branches` and `feeds` no longer
    /// draw into.
    void RestoreTextures(InstanceId id,
                         const std::vector<VideoBranch>& branches,
                         const std::vector<StepFeed>& feeds,
                         TextureOverrides& overrides);
    /// Copies the original image back into the preset's texture `name`.
    void RestoreOriginalImage(InstanceId id, const std::string& name, TextureOverride& override);
    static void DeleteOverride(TextureOverride& override); //!< The lane's objects, not projectM's.
    static void DeleteOverrides(TextureOverrides& overrides); //!< Each one; the map stays.

    // The shader cache (LaneShaders.cpp).

    /// Compiles the plan's ISF shaders this lane doesn't have yet, reporting each one
    /// (ShaderCompiled).
    void CompileShaders(const LanePlan& plan);
    /// Compiles one ISF shader and reports it (ShaderCompiled).
    void CompileIsfShader(const IsfStep& isf);
    /// Compiles the plan's Draw field and Raymarch shaders this lane doesn't have yet and hands
    /// each Draw field in `buffers` its own. One that doesn't link keeps drawing with its last good
    /// shader.
    void CompileFieldShaders(const LanePlan& plan, IsfNodeBuffers& buffers);
    /// Likewise the shaders of the plan's Cameras that see objects made by fields, or particles
    /// that fields push.
    void CompileCameraShaders(const LanePlan& plan, IsfNodeBuffers& buffers);
    void CompilePushShaders(const CameraStep& camera, IsfNodeBuffers& buffers);
    /// Likewise the shaders of the plan's Push pictures.
    void CompilePicturePushShaders(const LanePlan& plan, IsfNodeBuffers& buffers);
    /// A version of the shader at `path` that a hosted instance draws with a working program, or
    /// null: what a version that doesn't compile is drawn with instead (CompileIsf).
    auto LastGoodShader(const std::filesystem::path& path) const
        -> std::shared_ptr<const isf::IsfShader>;
    /// Deletes the programs (and field shaders) no hosted instance's plan uses.
    void DropUnusedPrograms();
    auto AnyInstanceDrawsShader(const std::shared_ptr<const isf::IsfShader>& shader) const -> bool;

    const int m_id;
    SDL_Window* m_window;
    SDL_GLContext m_context;
    EventSink m_sink;
    /// Image nodes' textures (VideoChain::DrawImagesFrom).
    std::shared_ptr<ImageTextures> m_images;
    std::shared_ptr<NodePictures> m_nodePictures; //!< Where m_stepPictures' copies go.
    std::thread m_thread;

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<Job> m_jobs;
    PendingTick m_pendingTick;
    InstanceId m_live{0};
    std::set<InstanceId> m_released;   //!< Released while queued or in progress.
    std::atomic<int> m_tickDelayMs{0}; //!< SetTickDelayForTests.

    // Lane thread only.
    int m_width{0};
    int m_height{0};
    std::vector<std::string> m_texturePaths;
    int m_presetFps{kDefaultPresetFps};
    std::map<InstanceId, Hosted> m_instances;
    GLuint m_placeholderVideo{0};        //!< PlaceholderVideo.
    std::unique_ptr<VideoChain> m_chain; //!< Created when the thread starts.
    std::unique_ptr<StepPictures> m_stepPictures; //!< Created with it.
    /// Per branch index, RGBA8 straight alpha: the branch's picture.
    std::vector<RenderTarget> m_branchTargets;
    /// Per branch index: the other half of its ping-pong (ISF branches).
    std::vector<RenderTarget> m_branchScratch;
    std::vector<RenderTarget> m_stepTargets; //!< Per LanePlan::chain index: its frame this tick.
    IsfPrograms m_programs;                  //!< The ISF shaders of the hosted instances' plans.
    FieldShaders m_fieldShaders; //!< Their Draw fields' and Raymarches' shaders (FieldShaderFor).
    scene3d::FieldSurfacesShaders m_cameraShaders; //!< Their Cameras' (FieldSurfacesShaderFor).
    scene3d::ParticlePushShaders m_pushShaders;    //!< Their Particles' (ParticlePushShaderFor).
    PicturePushShaders m_picturePushShaders;       //!< Their Push pictures' (PicturePushShaderFor).
    isf::IsfClock m_isfClock;    //!< TIME etc., advanced on live ticks.
    /// The signals of the last frame drawn: an ISF shader's events fire on a rise since then
    /// (Modulated). Empty when a scene goes live, so a signal already on counts as turning on.
    model::SignalValues m_drawnSignals;
    /// The signals of the ticks since then that were never drawn, oldest first: a Particles node
    /// bursts for each rise in them too.
    std::vector<model::SignalValues> m_missedSignals;
    ShaderTime m_shaderTime;   //!< m_isfClock's TIME and TIMEDELTA, from the engine clock.
    double m_tickSeconds{0.0}; //!< The newest tick's engine-clock seconds: ClockSeconds.
    /// When each projectM instance on this lane was created, on ClockSeconds.
    PresetClock m_presetClock;
    static constexpr int kSlots = 3;
    /// The slot the next live frame is drawn into. They take turns by frame, not by tick: a fade reads
    /// the last published one again until there's a newer, so it can't be the next one drawn.
    int m_nextSlot{0};
    GLuint m_slotTexture[kSlots]{};
    GLuint m_slotFbo[kSlots]{};
    GLuint m_scratchTexture{0};
    GLuint m_scratchFbo{0};
    InstanceId m_renderedLive{0};
    GLuint m_timerQuery[kSlots]{};
    bool m_queryPending[kSlots]{};
    std::uint64_t m_querySentNs[kSlots]{}; //!< When each timed frame was sent (profiler clock).
    profiler::GpuTrack m_gpuTrack{"GPU: Lane " + std::to_string(m_id)};
    NodeCostMeter m_costs{m_id};
    metrics::FrameClock m_frames{"lane " + std::to_string(m_id)};
    metrics::Gauge m_gpuGauge{"lane " + std::to_string(m_id), metrics::GaugeKind::GpuMs};
    metrics::Gauge m_programsGauge{"lane " + std::to_string(m_id) + " isf programs",
                                   metrics::GaugeKind::CacheSize};
    metrics::Gauge m_fieldShadersGauge{"lane " + std::to_string(m_id) + " field shaders",
                                       metrics::GaugeKind::CacheSize};

    mutable std::mutex m_publishMutex;
    std::condition_variable m_tickFinished; //!< With m_publishMutex: m_finishedTick moved on.
    long long m_finishedTick{-1};           //!< The newest tick the lane has finished.
    PublishedFrame m_published;
    bool m_publishedTaken{true};
    double m_liveRenderMs{0.0};
    double m_liveGpuMs{0.0};
    std::map<std::string, int> m_particlesAlive; //!< By node id.
};

} // namespace gv::engine
