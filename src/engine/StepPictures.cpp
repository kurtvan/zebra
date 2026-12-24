// Copying steps of the live frame small (StepPictures.hpp).

#include "engine/StepPictures.hpp"

#include "common/Profiler.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/VideoChain.hpp"

#include <algorithm>

namespace gv::engine {

StepPictures::StepPictures(VideoChain& chain, std::shared_ptr<NodePictures> pictures)
    : m_chain(chain)
    , m_pictures(std::move(pictures))
{
    gl::GenFramebuffers(1, &m_fbo);
}

StepPictures::~StepPictures()
{
    gl::DeleteFramebuffers(1, &m_fbo);
}

void StepPictures::StartFrame(const std::string& scene, std::uint64_t instance, float aspect)
{
    m_scene = scene;
    m_aspect = aspect;
    m_asked = m_pictures->TakeAsks(scene, instance);
}

auto StepPictures::Wants(const std::string& source) const -> bool
{
    return std::ranges::any_of(m_asked.asks,
                               [&](const PictureAsk& ask) { return ask.source == source; });
}

void StepPictures::Copy(const std::string& source,
                        GLuint texture,
                        PictureAlpha alpha,
                        const std::string& file)
{
    const bool copies = texture != 0 && Wants(source);

    if (!copies)
        return;

    GV_ZONE("Lane: copy node pictures");

    for (const PictureAsk& ask : m_asked.asks)
    {
        if (ask.source == source)
            CopyFor(ask.node, texture, alpha, file);
    }

    std::erase_if(m_asked.asks, [&](const PictureAsk& ask) { return ask.source == source; });
}

void StepPictures::CopyFor(const std::string& node,
                           GLuint texture,
                           PictureAlpha alpha,
                           const std::string& file)
{
    const GLuint copy = m_pictures->TakeTexture();

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, copy, 0);
    m_chain.DrawSmall(texture, alpha == PictureAlpha::Opaque, m_fbo, NodePictures::kWidth,
                      NodePictures::kHeight);

    m_copies.push_back({node, {copy, m_aspect, alpha == PictureAlpha::SeeThrough, file}});
}

void StepPictures::FinishFrame()
{
    m_asked.asks.clear();

    if (m_copies.empty())
        return;

    // Signalled once the GPU has drawn them; the frame's hand-off flushes it.
    const GLsync fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    m_pictures->Publish(m_scene, m_asked.show, std::move(m_copies), fence);
    m_copies.clear();
}

} // namespace gv::engine
