// Drawing object previews (ObjectPreviewPainter.hpp).

#include "thumbnails/ObjectPreviewPainter.hpp"

#include "common/metrics/GlObjects.hpp"

namespace gv::thumbnails {

namespace {

constexpr int kLargeWidth = kObjectPreviewWidth * 2;
constexpr int kLargeHeight = kObjectPreviewHeight * 2;

} // namespace

ObjectPreviewPainter::~ObjectPreviewPainter()
{
    gl::DeleteFramebuffers(1, &m_largeFbo);
    gl::DeleteTextures(1, &m_large);
}

auto ObjectPreviewPainter::Has(const ObjectPreviewJob& job) const -> bool
{
    const std::string& surfaces = job.scene.surfacesGlsl;
    return m_camera != nullptr && (surfaces.empty() || m_shaders.contains(surfaces));
}

void ObjectPreviewPainter::Prepare(const ObjectPreviewJob& job)
{
    if (m_camera == nullptr)
        m_camera = std::make_unique<scene3d::CameraRenderer>();

    scene3d::FieldSurfacesShaderFor(m_shaders, job.scene);
}

void ObjectPreviewPainter::MakeLargePicture()
{
    if (m_large != 0)
        return;

    gl::GenTextures(1, &m_large);
    gl::GenFramebuffers(1, &m_largeFbo);
    glBindTexture(GL_TEXTURE_2D, m_large);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kLargeWidth, kLargeHeight, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_largeFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_large, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto ObjectPreviewPainter::Draw(const ObjectPreviewJob& job, GLuint fbo, double now) -> std::string
{
    Prepare(job);
    MakeLargePicture();

    const auto shader = scene3d::FieldSurfacesShaderFor(m_shaders, job.scene);
    if (shader != nullptr)
        m_usedAt[job.scene.surfacesGlsl] = now;

    if (shader != nullptr && !shader->Ok())
        return shader->Error();

    m_camera->UseFieldShader(shader);
    m_camera->Draw(FramedScene(job), 0.0f, -1, m_largeFbo, kLargeWidth, kLargeHeight);

    // Each pixel is the average of the four under it.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_largeFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBlitFramebuffer(0, 0, kLargeWidth, kLargeHeight, 0, 0, kObjectPreviewWidth,
                      kObjectPreviewHeight, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return {};
}

void ObjectPreviewPainter::ForgetUnused(double now, double seconds)
{
    std::erase_if(m_usedAt, [&](const auto& used) {
        const bool isUnused = now - used.second > seconds;
        if (isUnused)
            m_shaders.erase(used.first);
        return isUnused;
    });
}

} // namespace gv::thumbnails
