// Preparing a scene on a lane: loading its presets (the top one and those chained into it), warming them
// up, matching a chain to an edited plan, releasing them, and the lane's render size and frame rate.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

struct LoadFailure
{
    bool failed{false};
    std::string message;
};

void OnPresetFailed(const char* /*filename*/, const char* message, void* userData)
{
    auto* failure = static_cast<LoadFailure*>(userData);
    failure->failed = true;
    failure->message = message != nullptr ? message : "unknown error";
    // projectM reports unreadable files as a bare "std::exception".
    if (failure->message == "std::exception")
        failure->message = "the preset file couldn't be read";
}

} // namespace

auto Lane::CreateInstance() -> projectm_handle
{
    projectm_handle instance = projectm_create();
    if (instance == nullptr)
    {
        return nullptr;
    }
    m_presetClock.Start(instance, ClockSeconds());
    projectm_set_fps(instance, m_presetFps);
    projectm_set_window_size(instance, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
    projectm_set_preset_locked(instance, true);
    projectm_set_hard_cut_enabled(instance, false);
    projectm_set_soft_cut_duration(instance, 0.0);
    projectm_set_preset_duration(instance, 1.0e9);
    if (!m_texturePaths.empty())
    {
        std::vector<const char*> paths;
        for (const auto& path : m_texturePaths)
            paths.push_back(path.c_str());
        projectm_set_texture_search_paths(instance, paths.data(), paths.size());
    }
    return instance;
}

void Lane::DoPrepare(const Job& job, bool keep)
{
    if (keep)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_released.erase(job.instance) > 0)
        {
            return;
        }
    }

    const auto start = Clock::now();
    LaneEvent event;
    event.type = keep ? LaneEvent::Type::Prepared : LaneEvent::Type::Warmed;
    event.lane = m_id;
    event.instance = job.instance;
    event.scene = job.scene;
    event.presetPath = job.presetPath;
    event.node = job.plan.presetNode;

    // A picture with no preset has no projectM instance: only its shaders are compiled and warmed up. A preset
    // has one, and so does each preset chained into it: the scene is ready when all of them are.
    const bool picture = job.plan.picture;
    Hosted hosted{nullptr, job.plan, {}, {}, {}};
    if (!picture)
    {
        hosted.handle = LoadPreset(job.presetPath, event.error);
        for (size_t i = 0; i < job.plan.chain.size() && event.error.empty(); ++i)
        {
            hosted.chain.push_back({LoadPreset(job.plan.chain[i].presetPath, event.error), job.plan.chain[i].presetPath, {}});
            if (!event.error.empty())
            {
                event.presetPath = job.plan.chain[i].presetPath; // the error is that preset's
                event.node = job.plan.chain[i].presetNode;
            }
        }
    }
    if (!event.error.empty())
    {
        DestroyHosted(hosted);
        event.prepareMs = MillisecondsSince(start);
        m_sink(std::move(event));
        return;
    }

    // Warm up with a placeholder video so the chain and blend shaders are compiled now, not on the first
    // live frame.
    GLuint video = 0;
    CompileShaders(job.plan); // effects on a preset's frame may have shaders with no video
    CompileFieldShaders(job.plan, hosted.buffers);
    if (DrawsVideo(job.plan))
    {
        if (m_placeholderVideo == 0)
        {
            const unsigned char black[4] = {0, 0, 0, 255};
            glGenTextures(1, &m_placeholderVideo);
            glBindTexture(GL_TEXTURE_2D, m_placeholderVideo);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
            // Without mipmaps the default minification filter leaves the texture incomplete.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        video = m_placeholderVideo;
    }

    // Two warm-up draws absorb the driver's deferred first-draw compile (M1 results); the second is
    // close to the steady frame time and flags heavy presets.
    auto warmFrame = [&] {
        if (picture)
            DrawPicture(job.plan, video, {}, hosted.buffers, m_scratchFbo);
        else
            RenderPresets(hosted, video, true, {}, m_scratchFbo);
        glFinish();
    };
    warmFrame();
    const auto second = Clock::now();
    warmFrame();
    event.frameMs = MillisecondsSince(second);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!picture)
    {
        std::vector<projectm_handle> handles{hosted.handle};
        for (const auto& preset : hosted.chain)
            handles.push_back(preset.handle);
        for (projectm_handle handle : handles)
        {
            projectm_set_layer_texture(handle, PROJECTM_LAYER_FEEDBACK, 0);
            projectm_set_layer_texture(handle, PROJECTM_LAYER_BEFORE_COMPOSITE, 0);
        }
    }

    // The warm-up drew into the buffers: the shaders start fresh when the scene goes live.
    for (auto& [node, nodeBuffers] : hosted.buffers)
        nodeBuffers.Clear();
    for (auto& [node, camera] : hosted.buffers.cameras)
        camera.Reset();
    for (auto& [node, picture] : hosted.buffers.fields)
        picture.Reset();

    event.ok = true;
    event.prepareMs = MillisecondsSince(start);

    bool releasedMeanwhile = false;
    if (keep)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        releasedMeanwhile = m_released.erase(job.instance) > 0;
    }
    if (!keep || releasedMeanwhile)
    {
        DestroyHosted(hosted);
        DropUnusedPrograms();
        if (!keep)
            m_sink(std::move(event));
        return;
    }
    m_instances[job.instance] = std::move(hosted);
    m_sink(std::move(event));
}

auto Lane::LoadPreset(const std::string& path, std::string& error) -> projectm_handle
{
    projectm_handle instance = CreateInstance();
    if (instance == nullptr)
    {
        error = "projectm_create failed";
        return nullptr;
    }
    LoadFailure failure;
    projectm_set_preset_switch_failed_event_callback(instance, &OnPresetFailed, &failure);
    projectm_load_preset_file(instance, path.c_str(), false);
    projectm_set_preset_switch_failed_event_callback(instance, nullptr, nullptr);
    if (!failure.failed)
        return instance;
    DestroyInstance(instance);
    error = failure.message;
    GV_LOG_WARN(kLogCategory, "lane %d: preset failed to load: %s: %s", m_id, path.c_str(), failure.message.c_str());
    return nullptr;
}

void Lane::DestroyHosted(Hosted& hosted)
{
    for (auto& [name, override] : hosted.textures)
        DeleteOverride(override);
    DestroyInstance(hosted.handle);
    for (auto& preset : hosted.chain)
    {
        for (auto& [name, override] : preset.textures)
            DeleteOverride(override);
        DestroyInstance(preset.handle);
    }
    hosted = {};
}

void Lane::DestroyInstance(projectm_handle instance)
{
    if (instance == nullptr)
        return; // a picture with no preset has none
    m_presetClock.Forget(instance);
    projectm_destroy(instance);
}


void Lane::Rechain(InstanceId id, Hosted& hosted, const LanePlan& plan)
{
    std::vector<ChainPreset> chain;
    for (const LaneStep& step : plan.chain)
    {
        auto kept = std::find_if(hosted.chain.begin(), hosted.chain.end(),
                                 [&](const ChainPreset& preset) { return preset.handle != nullptr && preset.path == step.presetPath; });
        if (kept != hosted.chain.end())
        {
            chain.push_back(std::move(*kept));
            *kept = {};
            RestoreTextures(id, step.branches, step.feeds, chain.back().textures);
            continue;
        }
        GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: loading chained preset %s", m_id, static_cast<unsigned long long>(id),
                    step.presetPath.c_str());
        std::string error;
        chain.push_back({LoadPreset(step.presetPath, error), step.presetPath, {}});
    }
    for (auto& gone : hosted.chain)
    {
        for (auto& [name, override] : gone.textures)
            DeleteOverride(override);
        DestroyInstance(gone.handle);
    }
    hosted.chain = std::move(chain);
}

void Lane::DoRelease(InstanceId id)
{
    auto it = m_instances.find(id);
    if (it != m_instances.end())
    {
        DestroyHosted(it->second);
        m_instances.erase(it);
        DropUnusedPrograms();
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_released.erase(id);
}

void Lane::SetPresetFps(int fps)
{
    if (fps == m_presetFps)
        return;
    m_presetFps = fps;
    for (auto& [id, hosted] : m_instances)
    {
        if (hosted.handle != nullptr)
            projectm_set_fps(hosted.handle, fps);
        for (const auto& preset : hosted.chain)
        {
            if (preset.handle != nullptr)
                projectm_set_fps(preset.handle, fps);
        }
    }
}

void Lane::DoConfigure(const Job& job)
{
    m_texturePaths = job.texturePaths;
    SetPresetFps(job.presetFps);
    if (job.width == m_width && job.height == m_height && m_slotFbo[0] != 0)
    {
        return;
    }
    m_width = job.width;
    m_height = job.height;
    DestroyTargets(); // branch targets too: they're recreated at the new size on first use
    CreateTargets();
    for (auto& [id, hosted] : m_instances)
    {
        if (hosted.handle != nullptr)
            projectm_set_window_size(hosted.handle, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
        for (const auto& preset : hosted.chain)
        {
            if (preset.handle != nullptr)
                projectm_set_window_size(preset.handle, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
        }
    }
    glFinish();
}

} // namespace gv::engine
