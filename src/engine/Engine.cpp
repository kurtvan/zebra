// The Engine's start and shutdown, render settings, triggers from the UI (scenes, preset entries,
// video jumps, shader resets) and Present, which copies the live frame out. The rest of the Engine
// is in Engine*.cpp: Engine.hpp's private section says which file does what.

#include "engine/Engine.hpp"

#include "common/log.hpp"
#include "engine/EngineShared.hpp"

namespace gv::engine {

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
        SDL_Window* window = SDL_CreateWindow("lane", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        SDL_GLContext context = window != nullptr ? SDL_GL_CreateContext(window) : nullptr;
        SDL_GL_MakeCurrent(shareWindow, shareContext);
        if (context == nullptr)
        {
            GV_LOG_ERROR(kLogCategory, "could not create lane %d's GL context: %s", i, SDL_GetError());
            if (window != nullptr)
                SDL_DestroyWindow(window);
            m_lanes.clear();
            return false;
        }
        m_lanes.push_back(std::make_unique<Lane>(i, window, context, [this](LaneEvent event) {
            std::lock_guard<std::mutex> lock(m_eventMutex);
            m_events.push_back(std::move(event));
        }));
        m_lanes.back()->Configure(m_width, m_height, m_texturePaths, m_presetFps);
    }

    CreatePresentTargets();
    GV_LOG_INFO(kLogCategory, "started %d lanes, render size %dx%d", laneCount, m_width, m_height);
    return true;
}

void Engine::Shutdown()
{
    m_lanes.clear(); // joins the lane threads
    if (m_presentFence != nullptr)
    {
        glDeleteSync(m_presentFence);
        m_presentFence = nullptr;
    }
    if (m_presentFbo != 0)
    {
        glDeleteFramebuffers(1, &m_presentFbo);
        glDeleteFramebuffers(1, &m_readFbo);
        glDeleteTextures(1, &m_presentedTexture);
        m_presentFbo = m_readFbo = m_presentedTexture = 0;
    }
}

void Engine::SetRenderSize(int width, int height)
{
    if (width <= 0 || height <= 0 || (width == m_width && height == m_height))
    {
        return;
    }
    m_width = width;
    m_height = height;
    for (auto& lane : m_lanes)
    {
        lane->Configure(m_width, m_height, m_texturePaths, m_presetFps);
    }
    if (m_presentFbo != 0)
    {
        glDeleteFramebuffers(1, &m_presentFbo);
        glDeleteFramebuffers(1, &m_readFbo);
        glDeleteTextures(1, &m_presentedTexture);
        CreatePresentTargets();
    }
    GV_LOG_INFO(kLogCategory, "render size %dx%d", m_width, m_height);
}

void Engine::SetTexturePaths(std::vector<std::string> paths)
{
    m_texturePaths = std::move(paths);
    for (auto& lane : m_lanes)
    {
        lane->Configure(m_width, m_height, m_texturePaths, m_presetFps);
    }
}

void Engine::SetPresetFps(int fps)
{
    if (fps <= 0 || fps == m_presetFps)
        return;
    m_presetFps = fps;
    for (auto& lane : m_lanes)
        lane->Configure(m_width, m_height, m_texturePaths, m_presetFps);
}

void Engine::TriggerItem(int index, int item)
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
        return;
    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
    if (!scene.SwitchesEntries() || item < 0 || !UsableEntry(scene, static_cast<size_t>(item)))
    {
        Trigger(index);
        return;
    }
    const auto status = m_pool.StatusOf(index).state;
    if (status == ScenePool::State::Unusable || status == ScenePool::State::Failed)
    {
        Trigger(index); // logs why
        return;
    }
    GV_LOG_INFO(kLogCategory, "scene %d (%s): going to preset %d of %zu", index, scene.DisplayName().c_str(), item + 1, scene.entries.size());
    Execute(m_pool.TriggerItem(index, item));
}

void Engine::Trigger(int index)
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
    {
        return;
    }
    const auto status = m_pool.StatusOf(index).state;
    if (status == ScenePool::State::Unusable || status == ScenePool::State::Failed)
    {
        const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
        GV_LOG_WARN(kLogCategory, "scene %d (%s) can't be played: %s", index, scene.DisplayName().c_str(),
                    status == ScenePool::State::Failed ? "something it draws from failed to load"
                    : scene.Missing(0)                ? "a file it draws from is missing"
                                                      : "nothing is wired to the output");
        return;
    }
    if (status != ScenePool::State::Ready && index != m_pool.LiveScene())
    {
        GV_LOG_INFO(kLogCategory, "scene %d isn't prepared yet; holding the current frame until it is", index);
    }
    Execute(m_pool.Trigger(index));
}

void Engine::JumpVideo(int index, const std::string& switcherId, int input)
{
    if (index != m_pool.LiveScene() || index != m_switchers.scene)
        return;
    const auto& scene = m_performance.scenes[static_cast<size_t>(index)];
    auto clock = m_switchers.clocks.find(switcherId);
    if (clock == m_switchers.clocks.end() || switcherId == scene.viewportSwitcher || scene.graph.WireInto(switcherId, input) == nullptr)
        return;
    clock->second.Start(input, m_now);
    m_videoJumped = true;
    GV_LOG_INFO(kLogCategory, "scene %d (%s): video switcher %s jumped to input %d", index, scene.DisplayName().c_str(), switcherId.c_str(), input + 1);
}

void Engine::ResetShader(int index, const std::string& nodeId)
{
    for (const auto& hosted : m_pool.InstancesOf(index))
        m_lanes[static_cast<size_t>(hosted.lane)]->ResetShader(hosted.instance, nodeId);
    if (m_handover.instance != 0 && m_handover.scene == index)
        m_lanes[static_cast<size_t>(m_handover.lane)]->ResetShader(m_handover.instance, nodeId);
}

auto Engine::Present() -> GLuint
{
    if (m_liveLane < 0 || m_presentFbo == 0)
    {
        return m_presentedTexture;
    }

    PublishedFrame frame = m_lanes[static_cast<size_t>(m_liveLane)]->TakeLatest();
    if (frame.tick >= 0 && frame.instance == m_liveInstance)
    {
        // The new scene's first frame is here: the outgoing scene can stop.
        FinishHandover();
    }
    else
    {
        if (frame.fence != nullptr)
            glDeleteSync(frame.fence);
        frame = {};
        // During a handover the outgoing scene keeps rendering, so a cut never repeats a frame.
        if (m_handover.instance != 0)
        {
            frame = m_lanes[static_cast<size_t>(m_handover.lane)]->TakeLatest();
            if (frame.tick < 0 || frame.instance != m_handover.instance)
            {
                if (frame.fence != nullptr)
                    glDeleteSync(frame.fence);
                frame = {};
            }
        }
        if (frame.tick < 0)
        {
            m_heldTicks++;
            if (m_pool.PendingScene() >= 0)
                m_heldWaitingTicks++;
            else if (m_tick - m_lastActivateTick < 30)
                m_heldNearCutTicks++;
            m_heldByScene[m_pool.LiveScene()]++;
            return m_presentedTexture;
        }
    }

    glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
    glDeleteSync(frame.fence);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_presentFbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    if (m_presentFence != nullptr)
        glDeleteSync(m_presentFence);
    m_presentFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();

    m_lastPresentedTick = frame.tick;
    m_presentedFrames++;
    return m_presentedTexture;
}

void Engine::CreatePresentTargets()
{
    glGenTextures(1, &m_presentedTexture);
    glBindTexture(GL_TEXTURE_2D, m_presentedTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &m_presentFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_presentFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_presentedTexture, 0);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenFramebuffers(1, &m_readFbo);
    glFlush();
}

} // namespace gv::engine
