// The Engine's start and shutdown, render settings, triggers from the UI (scenes, preset entries,
// video jumps, shader resets) and Present, which copies the live frame out. The rest of the Engine
// is in Engine*.cpp: Engine.hpp's private section says which file does what.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/EngineShared.hpp"
#include "model/MissingFiles.hpp"

namespace gv::engine {

namespace {

/// Whether a scene in `state` can't go live at all.
auto IsUnplayable(ScenePool::State state) -> bool
{
    return state == ScenePool::State::Unusable || state == ScenePool::State::Failed;
}

/// Why a scene in `state` can't go live, in plain words.
auto WhyUnplayable(ScenePool::State state) -> const char*
{
    if (state == ScenePool::State::Failed)
        return "something it draws from failed to load";

    return "nothing is wired to the output";
}

/// Says in the log which files `scene`, number `index`, plays without.
void LogMissingFiles(int index, const model::Scene& scene)
{
    const auto files = model::MissingFilesOf(scene);

    if (files.empty())
        return;

    const auto start = SelectionForItem(scene.graph, scene.StartEntry());
    const bool isBlack = CompileProgram(scene.graph, start).DrawsNothing();
    const char* rest = isBlack ? "nothing is left to draw, so it's black" : "the rest plays";
    GV_LOG_WARN(kLogCategory, "scene %d (%s): %zu missing file(s), %s. The first is %s", index,
                scene.DisplayName().c_str(), files.size(), rest, files.front().c_str());
}

/// Lets go of a frame that won't be shown.
void DropFrame(const PublishedFrame& frame)
{
    if (frame.fence != nullptr)
        gl::DeleteSync(frame.fence);
}

} // namespace

Engine::Engine()
    : m_pool(PoolConfig{})
{
}

Engine::~Engine()
{
    Shutdown();
}

auto Engine::Start(int laneCount, PoolConfig poolConfig) -> bool
{
    SDL_Window* shareWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext shareContext = SDL_GL_GetCurrentContext();

    if (shareContext == nullptr)
    {
        GV_LOG_ERROR(kLogCategory, "Start() needs a current GL context to share with");
        return false;
    }

    poolConfig.lanes = laneCount;
    m_pool = ScenePool(poolConfig);

    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);

    for (int i = 0; i < laneCount; ++i)
    {
        const bool created = CreateLane(i, shareWindow, shareContext);

        if (!created)
        {
            m_lanes.clear();
            return false;
        }
    }

    CreatePresentTargets();
    m_mixer = std::make_unique<PictureMixer>();
    GV_LOG_INFO(kLogCategory, "started %d lanes, render size %dx%d", laneCount, m_width, m_height);
    return true;
}

auto Engine::CreateLane(int index, SDL_Window* shareWindow, SDL_GLContext shareContext) -> bool
{
    const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
    SDL_Window* window = SDL_CreateWindow("lane", 0, 0, 16, 16, flags);
    SDL_GLContext context = window != nullptr ? SDL_GL_CreateContext(window) : nullptr;

    // The lane never presents, so don't let SDL run a display link for it.
    if (context != nullptr)
        SDL_GL_SetSwapInterval(0);

    SDL_GL_MakeCurrent(shareWindow, shareContext);

    if (context == nullptr)
    {
        GV_LOG_ERROR(kLogCategory, "could not create lane %d's GL context: %s", index,
                     SDL_GetError());

        if (window != nullptr)
            SDL_DestroyWindow(window);

        return false;
    }

    auto queueEvent = [this](LaneEvent event) {
        std::lock_guard<std::mutex> lock(m_eventMutex);
        m_events.push_back(std::move(event));
    };
    m_lanes.push_back(
        std::make_unique<Lane>(index, window, context, queueEvent, m_images, m_nodePictures));
    m_lanes.back()->Configure(m_width, m_height, m_texturePaths, m_presetFps, m_waitsForLetters);
    return true;
}

void Engine::Shutdown()
{
    m_lanes.clear(); // joins the lane threads
    m_images->DeleteTextures();
    m_nodePictures->DeleteTextures();
    m_mixer.reset();

    if (m_presentFence != nullptr)
    {
        gl::DeleteSync(m_presentFence);
        m_presentFence = nullptr;
    }

    DeletePresentTargets();
}

void Engine::SetRenderSize(int width, int height)
{
    const bool invalid = width <= 0 || height <= 0;
    const bool unchanged = width == m_width && height == m_height;

    if (invalid || unchanged)
        return;

    EndFade(); // the pictures it mixes are the old size

    m_width = width;
    m_height = height;
    ConfigureLanes();

    const bool hasTargets = m_presentFbo != 0;

    if (hasTargets)
    {
        DeletePresentTargets();
        CreatePresentTargets();
    }

    GV_LOG_INFO(kLogCategory, "render size %dx%d", m_width, m_height);
}

void Engine::SetTexturePaths(std::vector<std::string> paths)
{
    m_texturePaths = std::move(paths);
    ConfigureLanes();
}

void Engine::SetPresetFps(int fps)
{
    if (fps <= 0 || fps == m_presetFps)
        return;

    m_presetFps = fps;
    ConfigureLanes();
}

void Engine::ConfigureLanes()
{
    for (auto& lane : m_lanes)
        lane->Configure(m_width, m_height, m_texturePaths, m_presetFps, m_waitsForLetters);
}

void Engine::TriggerItem(int index, int item)
{
    if (!HasScene(index))
        return;

    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
    const bool itemUsable =
        scene.SwitchesEntries() && item >= 0 && UsableEntry(scene, static_cast<size_t>(item));
    const auto status = m_pool.StatusOf(index).state;

    if (!itemUsable || IsUnplayable(status))
    {
        Trigger(index); // logs why it can't play, if it can't
        return;
    }

    GV_LOG_INFO(kLogCategory, "scene %d (%s): going to preset %d of %zu", index,
                scene.DisplayName().c_str(), item + 1, scene.entries.size());

    // The latest wins: an entry triggered in the live scene lets go of the preset held there. A video
    // held by another switcher stays: which preset is on has nothing to do with it.
    ResumeSwitcher(index, scene.viewportSwitcher);
    RunPoolCommands(m_pool.TriggerItem(index, item));
}

void Engine::Trigger(int index)
{
    if (!HasScene(index))
        return;

    const auto status = m_pool.StatusOf(index).state;
    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];

    if (IsUnplayable(status))
    {
        GV_LOG_WARN(kLogCategory, "scene %d (%s) can't be played: %s", index,
                    scene.DisplayName().c_str(), WhyUnplayable(status));
        return;
    }

    if (index != m_pool.LiveScene())
        LogMissingFiles(index, scene);

    const bool notPreparedYet = status != ScenePool::State::Ready && index != m_pool.LiveScene();

    if (notPreparedYet)
    {
        GV_LOG_INFO(kLogCategory,
                    "scene %d isn't prepared yet; holding the current frame until it is", index);
    }

    RunPoolCommands(m_pool.Trigger(index));
}

void Engine::ResetShader(int index, const std::string& nodeId)
{
    for (const auto& hosted : m_pool.InstancesOf(index))
        m_lanes[static_cast<size_t>(hosted.lane)]->ResetShader(hosted.instance, nodeId);

    if (IsHandingOver(index))
        m_lanes[static_cast<size_t>(m_handover.lane)]->ResetShader(m_handover.instance, nodeId);
}

auto Engine::Present(std::chrono::steady_clock::time_point waitUntil) -> GLuint
{
    GV_ZONE("Engine: present");
    const bool canPresent = m_liveLane >= 0 && m_presentFbo != 0;

    if (!canPresent)
        return m_presentedTexture;

    WaitForTickFrames(waitUntil);

    if (m_handover.fades)
        return PresentFade();

    const PublishedFrame frame = TakeFrameToPresent();

    if (frame.tick < 0)
    {
        CountHeldTick();
        return m_presentedTexture;
    }

    CopyIntoPresentedTexture(frame);
    m_lastPresentedTick = frame.tick;
    m_presentedTimes = PresentedTimesOf(frame);
    m_presentedFrames++;
    return m_presentedTexture;
}

auto Engine::PresentFade() -> GLuint
{
    const LaneInstance live{.lane = m_liveLane, .instance = m_liveInstance};
    const bool newFrom = TakeFadeFrame(m_handover, m_fadeFrom);
    const bool newTo = TakeFadeFrame(live, m_fadeTo);
    const bool nothingNew = !newFrom && !newTo;

    if (nothingNew || m_fadeFrom.texture == 0)
    {
        CountHeldTick();
        return m_presentedTexture;
    }

    // Until the new preset's first frame, the old one alone.
    const bool toShows = m_fadeTo.texture != 0;
    const PublishedFrame& to = toShows ? m_fadeTo : m_fadeFrom;
    m_mixer->Mix(m_fadeFrom.texture, to.texture, m_fadeMix, m_presentFbo, m_width, m_height);
    FencePresentedTexture();

    m_lastPresentedTick = std::min(m_fadeFrom.tick, to.tick); // both are at least this new
    m_presentedTimes = PresentedTimesOf(to);
    m_presentedFrames++;
    return m_presentedTexture;
}

auto Engine::TakeFadeFrame(const LaneInstance& from, PublishedFrame& kept) -> bool
{
    PublishedFrame frame = m_lanes[static_cast<size_t>(from.lane)]->TakeLatest();
    const bool isNew = frame.tick >= 0 && frame.instance == from.instance;

    if (!isNew)
    {
        DropFrame(frame);
        return false;
    }

    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    gl::DeleteSync(frame.fence);
    frame.fence = nullptr;
    kept = frame;
    return true;
}

/// Waits for the live lane, and the outgoing one during a handover, to finish the last tick.
void Engine::WaitForTickFrames(std::chrono::steady_clock::time_point waitUntil)
{
    const long long lastTick = m_tick - 1;
    const bool mayWait = lastTick >= 0 && waitUntil > std::chrono::steady_clock::now();

    if (!mayWait)
        return;

    GV_ZONE("Engine: wait for the lanes' frames");
    m_lanes[static_cast<size_t>(m_liveLane)]->WaitForTick(lastTick, waitUntil);

    if (m_handover.instance != 0)
        m_lanes[static_cast<size_t>(m_handover.lane)]->WaitForTick(lastTick, waitUntil);
}

/// When what `frame` shows happened, for the latency metrics, as the output takes it now.
auto Engine::PresentedTimesOf(const PublishedFrame& frame) -> metrics::LaneFrameTimes
{
    metrics::LaneFrameTimes times;
    times.tick = frame.tick;
    times.scene = frame.instance;
    times.modulatedNs = frame.stamps.modulatedNs;
    times.audioNs = frame.stamps.audioNs;
    times.publishedNs = frame.publishedNs;
    times.drawStartNs = frame.stamps.drawStartNs;
    times.presentedNs = profiler::NowNs();
    return times;
}

auto Engine::TakeFrameToPresent() -> PublishedFrame
{
    PublishedFrame live = m_lanes[static_cast<size_t>(m_liveLane)]->TakeLatest();
    const bool liveHasFrame = live.tick >= 0 && live.instance == m_liveInstance;

    if (liveHasFrame)
    {
        // The new scene's first frame is here: the outgoing scene can stop.
        FinishHandover();
        return live;
    }

    DropFrame(live);

    // During a handover the outgoing scene keeps rendering, so a cut never repeats a frame.
    if (m_handover.instance == 0)
        return {};

    PublishedFrame outgoing = m_lanes[static_cast<size_t>(m_handover.lane)]->TakeLatest();
    const bool outgoingHasFrame = outgoing.tick >= 0 && outgoing.instance == m_handover.instance;

    if (outgoingHasFrame)
        return outgoing;

    DropFrame(outgoing);
    return {};
}

void Engine::CopyIntoPresentedTexture(const PublishedFrame& frame)
{
    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    gl::DeleteSync(frame.fence);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture,
                           0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_presentFbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    FencePresentedTexture();
}

void Engine::FencePresentedTexture()
{
    if (m_presentFence != nullptr)
        gl::DeleteSync(m_presentFence);

    m_presentFence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
}

void Engine::CreatePresentTargets()
{
    gl::GenTextures(1, &m_presentedTexture);
    glBindTexture(GL_TEXTURE_2D, m_presentedTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    gl::GenFramebuffers(1, &m_presentFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_presentFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_presentedTexture,
                           0);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    gl::GenFramebuffers(1, &m_readFbo);
    glFlush();
}

void Engine::DeletePresentTargets()
{
    if (m_presentFbo == 0)
        return;

    gl::DeleteFramebuffers(1, &m_presentFbo);
    gl::DeleteFramebuffers(1, &m_readFbo);
    gl::DeleteTextures(1, &m_presentedTexture);
    m_presentFbo = m_readFbo = m_presentedTexture = 0;
}

auto Engine::HasScene(int index) const -> bool
{
    return index >= 0 && index < static_cast<int>(m_performance.scenes.size());
}

auto Engine::IsHandingOver(int scene) const -> bool
{
    return m_handover.instance != 0 && m_handover.scene == scene;
}

} // namespace gv::engine
