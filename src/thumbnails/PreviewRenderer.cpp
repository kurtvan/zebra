// The node previews' renderer (PreviewRenderer.hpp): its thread, its pictures, and what each
// drawing cost.

#include "common/metrics/GlObjects.hpp"
#include "thumbnails/PreviewRenderer.hpp"

#include "common/log.hpp"

#include <algorithm>

namespace gv::thumbnails {

namespace {

constexpr const char* kLogCategory = "previews";
/// The editor may still draw a freed picture this long.
constexpr auto kTextureGrace = std::chrono::seconds(2);
/// At most one new shader per this long: compiling holds up every context sharing with this one.
constexpr auto kCompileGap = std::chrono::milliseconds(100);
constexpr double kUnusedShaderSeconds = 30.0;   //!< A shader nothing drew with this long is freed.
constexpr GLuint64 kMostWaitNs = 1'000'000'000; //!< How long a batch is waited for, at most.

using Clock = std::chrono::steady_clock;

auto SecondsNow() -> double
{
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

auto KeyOf(const PreviewJob& job) -> const std::string&
{
    return std::visit([](const auto& of) -> const std::string& { return of.key; }, job);
}

/// How wide and high `job`'s picture is.
auto SizeOf(const PreviewJob& job) -> std::pair<int, int>
{
    const bool isObject = std::holds_alternative<ObjectPreviewJob>(job);
    return isObject ? std::pair(kObjectPreviewWidth, kObjectPreviewHeight)
                    : std::pair(kPreviewWidth, kPreviewHeight);
}

} // namespace

PreviewRenderer::~PreviewRenderer()
{
    Stop();
}

auto PreviewRenderer::Start() -> bool
{
    SDL_Window* shareWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext shareContext = SDL_GL_GetCurrentContext();
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    m_window = SDL_CreateWindow("previews", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    m_context = m_window != nullptr ? SDL_GL_CreateContext(m_window) : nullptr;
    SDL_GL_MakeCurrent(shareWindow, shareContext);

    if (m_context == nullptr)
    {
        GV_LOG_ERROR(kLogCategory, "could not create the node previews' GL context: %s",
                     SDL_GetError());
        if (m_window != nullptr)
            SDL_DestroyWindow(m_window);
        m_window = nullptr;
        return false;
    }

    m_thread = std::thread([this] { Run(); });
    return true;
}

void PreviewRenderer::Stop()
{
    if (!m_thread.joinable())
        return;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_one();
    m_thread.join();

    SDL_GL_DeleteContext(m_context);
    SDL_DestroyWindow(m_window);
    m_context = nullptr;
    m_window = nullptr;
}

void PreviewRenderer::Draw(std::vector<PreviewJob> jobs)
{
    if (jobs.empty())
        return;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto& job : jobs)
        {
            const std::string key = KeyOf(job);
            m_pending.insert_or_assign(key, std::move(job));
        }
    }
    m_wake.notify_one();
}

void PreviewRenderer::Keep(std::vector<std::string> keys)
{
    std::ranges::sort(keys);
    std::lock_guard<std::mutex> lock(m_mutex);
    if (keys == m_keep)
        return;

    m_keep = std::move(keys);
    m_keepChanged = true;
    m_wake.notify_one();
}

auto PreviewRenderer::Get(const std::string& key) const -> PreviewPicture
{
    std::lock_guard<std::mutex> lock(m_mutex);
    auto found = m_published.find(key);
    return found != m_published.end() ? found->second : PreviewPicture{};
}

auto PreviewRenderer::TakeCosts() -> std::vector<std::pair<std::string, double>>
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::exchange(m_costs, {});
}

// --- The thread ---------------------------------------------------------------------------------

void PreviewRenderer::Run()
{
    SDL_GL_MakeCurrent(m_window, m_context);
    m_fieldShaders = std::make_unique<FieldPreviewShaders>();
    m_objects = std::make_unique<ObjectPreviewPainter>();
    m_gpu.SendResultsTo([this](const char*, std::uint64_t tag, double ms) {
        // A result from an earlier batch (one that outwaited kMostWaitNs) is dropped.
        const bool thisBatch = tag >> 32 == (m_batch & 0xffffffff);
        const size_t index = tag & 0xffffffff;
        if (thisBatch && index < m_batchMs.size())
            m_batchMs[index] = ms;
    });

    std::vector<PreviewJob> jobs;
    std::vector<std::string> keep;
    while (WaitForWork(jobs, keep))
    {
        FreeUnkept(keep);
        DrawBatch(TakeDrawable(std::move(jobs)));
        m_fieldShaders->ForgetUnused(SecondsNow(), kUnusedShaderSeconds);
        m_objects->ForgetUnused(SecondsNow(), kUnusedShaderSeconds);
        FreeRetiredTextures();
    }

    FreeUnkept({});
    m_gpu.Release();
    m_fieldShaders.reset();
    m_objects.reset();
    glFinish();
    for (const auto& [time, slot] : m_retired)
        DeleteSlot(slot);
    SDL_GL_MakeCurrent(m_window, nullptr);
}

auto PreviewRenderer::WaitForWork(std::vector<PreviewJob>& jobs, std::vector<std::string>& keep)
    -> bool
{
    std::unique_lock<std::mutex> lock(m_mutex);
    const auto hasWork = [this] { return m_quit || !m_pending.empty() || m_keepChanged; };
    if (!m_deferred.empty())
        m_wake.wait_until(lock, m_lastCompile + kCompileGap, hasWork);
    else if (!m_retired.empty())
        m_wake.wait_for(lock, kTextureGrace, hasWork);
    else
        m_wake.wait(lock, hasWork);

    // A deferred job goes again unless a newer one for its preview has come in.
    m_pending.merge(m_deferred);
    m_deferred.clear();

    jobs.clear();
    for (auto& [key, job] : m_pending)
        jobs.push_back(std::move(job));
    m_pending.clear();
    keep = m_keep;
    m_keepChanged = false;
    return !m_quit;
}

auto PreviewRenderer::IsCompiled(const PreviewJob& job) const -> bool
{
    if (const auto* object = std::get_if<ObjectPreviewJob>(&job))
        return m_objects->Has(*object);

    return m_fieldShaders->Has(std::get<FieldPreviewJob>(job).function);
}

void PreviewRenderer::Compile(const PreviewJob& job)
{
    if (const auto* object = std::get_if<ObjectPreviewJob>(&job))
        return m_objects->Prepare(*object);

    m_fieldShaders->Prepare(std::get<FieldPreviewJob>(job).function, SecondsNow());
}

auto PreviewRenderer::TakeDrawable(std::vector<PreviewJob> jobs) -> std::vector<PreviewJob>
{
    std::vector<PreviewJob> drawable;
    for (auto& job : jobs)
    {
        const bool isCompiled = IsCompiled(job);
        const bool compileAllowed = Clock::now() - m_lastCompile >= kCompileGap;
        if (!isCompiled && !compileAllowed)
        {
            const std::string key = KeyOf(job);
            m_deferred.insert_or_assign(key, std::move(job));
            continue;
        }

        if (!isCompiled)
        {
            Compile(job);
            m_lastCompile = Clock::now();
        }

        if (auto* field = std::get_if<FieldPreviewJob>(&job))
            *field = WithRange(std::move(*field));

        drawable.push_back(std::move(job));
    }
    return drawable;
}

void PreviewRenderer::DrawBatch(const std::vector<PreviewJob>& jobs)
{
    if (jobs.empty())
        return;

    m_batch++;
    std::vector<Drawn> drawn;
    for (size_t index = 0; index < jobs.size(); ++index)
        drawn.push_back(DrawJob(jobs[index], index));

    WaitForBatch(drawn);
    Publish(drawn);
}

auto PreviewRenderer::DrawJob(const PreviewJob& job, size_t index) -> Drawn
{
    const auto [width, height] = SizeOf(job);
    const Slot& slot = SlotFor(KeyOf(job), width, height);
    const int back = slot.front == 0 ? 1 : 0;

    std::string error;
    {
        const std::uint64_t tag = (m_batch << 32) | index;
        profiler::GpuZone zone(&m_gpu, "Previews: draw a node's preview", tag);
        error = DrawInto(job, slot.fbos[static_cast<size_t>(back)]);
    }

    if (!error.empty())
        GV_LOG_WARN(kLogCategory, "a node preview didn't compile: %s", error.c_str());

    return {KeyOf(job), std::move(error)};
}

auto PreviewRenderer::DrawInto(const PreviewJob& job, GLuint fbo) -> std::string
{
    if (const auto* object = std::get_if<ObjectPreviewJob>(&job))
        return m_objects->Draw(*object, fbo, SecondsNow());

    return m_fieldShaders->Draw(std::get<FieldPreviewJob>(job), fbo, SecondsNow());
}

void PreviewRenderer::WaitForBatch(std::vector<Drawn>& drawn)
{
    // Wait here, on this thread, so the editor never has to.
    GLsync fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, kMostWaitNs);
    gl::DeleteSync(fence);

    m_batchMs.assign(drawn.size(), -1.0);
    m_gpu.Collect();
    for (size_t index = 0; index < drawn.size(); ++index)
        drawn[index].gpuMs = m_batchMs[index];
}

void PreviewRenderer::Publish(const std::vector<Drawn>& drawn)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& [key, error, gpuMs] : drawn)
    {
        Slot& slot = m_slots.at(key);
        if (error.empty())
            slot.front = slot.front == 0 ? 1 : 0;

        const GLuint texture = error.empty() ? slot.textures[static_cast<size_t>(slot.front)] : 0;
        m_published[key] = {.texture = texture, .error = error};

        const bool timed = gpuMs >= 0.0;
        if (timed)
            m_costs.emplace_back(key, gpuMs);
    }
}

auto PreviewRenderer::SlotFor(const std::string& key, int width, int height) -> Slot&
{
    Slot& slot = m_slots[key];
    if (slot.width == width)
        return slot;

    const bool showedOtherKind = slot.width != 0;
    if (showedOtherKind)
        m_retired.emplace_back(Clock::now(), std::exchange(slot, {}));

    slot.width = width;
    gl::GenTextures(2, slot.textures.data());
    gl::GenFramebuffers(2, slot.fbos.data());
    for (size_t i = 0; i < 2; ++i)
    {
        glBindTexture(GL_TEXTURE_2D, slot.textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, slot.fbos[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                               slot.textures[i], 0);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return slot;
}

void PreviewRenderer::DeleteSlot(const Slot& slot)
{
    gl::DeleteFramebuffers(2, slot.fbos.data());
    gl::DeleteTextures(2, slot.textures.data());
}

void PreviewRenderer::FreeUnkept(const std::vector<std::string>& keep)
{
    const auto now = Clock::now();
    std::erase_if(m_deferred,
                  [&](const auto& job) { return !std::ranges::binary_search(keep, job.first); });
    for (auto it = m_slots.begin(); it != m_slots.end();)
    {
        const bool kept = std::ranges::binary_search(keep, it->first);
        if (kept)
        {
            ++it;
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_published.erase(it->first);
        }
        m_retired.emplace_back(now, it->second);
        it = m_slots.erase(it);
    }
}

void PreviewRenderer::FreeRetiredTextures()
{
    const auto now = Clock::now();
    std::erase_if(m_retired, [&](const auto& retired) {
        const bool unseen = now - retired.first > kTextureGrace;
        if (unseen)
            DeleteSlot(retired.second);
        return unseen;
    });
}

} // namespace gv::thumbnails
