// Copying live dots for the previews (ParticleCopies.hpp).

#include "engine/ParticleCopies.hpp"

#include "common/metrics/GlObjects.hpp"
#include "scene3d/ParticleSystem.hpp"

#include <utility>

namespace gv::engine {

namespace {

auto IsSignalled(GLsync fence) -> bool
{
    GLint status = GL_UNSIGNALED;
    glGetSynciv(fence, GL_SYNC_STATUS, 1, nullptr, &status);
    return status == GL_SIGNALED;
}

} // namespace

void ParticleCopies::Ask(const std::string& scene, const std::vector<std::string>& nodes)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (scene != m_scene)
    {
        m_scene = scene;
        m_asked.clear();
        m_copies.clear();
    }

    m_asked.insert(nodes.begin(), nodes.end());
}

auto ParticleCopies::TakeAsks(const std::string& scene) -> Asked
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (scene != m_scene)
        return {.show = m_show};

    return {.show = m_show, .nodes = std::exchange(m_asked, {})};
}

auto ParticleCopies::TakeBuffer() -> GLuint
{
    {
        std::lock_guard<std::mutex> lock(m_spares->mutex);
        if (!m_spares->buffers.empty())
        {
            const GLuint buffer = m_spares->buffers.back();
            m_spares->buffers.pop_back();
            return buffer;
        }
    }

    GLuint buffer = 0;
    gl::GenBuffers(1, &buffer);
    return buffer;
}

auto ParticleCopies::Copy(const scene3d::ParticleSystem& system) -> scene3d::DotsCopy
{
    const GLuint buffer = TakeBuffer();
    const int count = system.CopyDotsInto(buffer);
    const auto giveBack = [spares = m_spares](const scene3d::CopiedDots* dots) {
        std::lock_guard<std::mutex> lock(spares->mutex);
        spares->buffers.push_back(dots->buffer);
        delete dots;
    };
    return {new scene3d::CopiedDots{buffer, count}, giveBack};
}

void ParticleCopies::Publish(const std::string& scene,
                             std::uint64_t show,
                             scene3d::DotsByNode copies,
                             GLsync fence)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const bool isWanted = show == m_show && scene == m_scene;
    if (isWanted)
    {
        m_unfinished.push_back({scene, std::move(copies), fence});
        return;
    }

    gl::DeleteSync(fence);
}

void ParticleCopies::TakeFinished()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    while (!m_unfinished.empty() && IsSignalled(m_unfinished.front().fence))
    {
        const Batch batch = std::move(m_unfinished.front());
        m_unfinished.pop_front();
        gl::DeleteSync(batch.fence);

        if (batch.scene != m_scene)
            continue;

        for (const auto& [node, dots] : batch.copies)
            m_copies[node] = dots;
    }
}

auto ParticleCopies::Get(const std::string& scene, const std::string& node) const
    -> scene3d::DotsCopy
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto found = m_copies.find(node);
    return scene == m_scene && found != m_copies.end() ? found->second : nullptr;
}

void ParticleCopies::StartNewShow()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    ++m_show;
    m_asked.clear();
    m_copies.clear();

    for (const Batch& batch : m_unfinished)
        gl::DeleteSync(batch.fence);

    m_unfinished.clear();
}

void ParticleCopies::DeleteBuffers()
{
    StartNewShow();

    std::lock_guard<std::mutex> lock(m_spares->mutex);
    gl::DeleteBuffers(static_cast<GLsizei>(m_spares->buffers.size()), m_spares->buffers.data());
    m_spares->buffers.clear();
}

} // namespace gv::engine
