// The two textures behind a Feedback node (see KeptPicture.hpp).

#include "engine/KeptPicture.hpp"

#include "common/metrics/GlObjects.hpp"

namespace gv::engine {

KeptPicture::~KeptPicture()
{
    for (const Side& side : m_sides)
    {
        if (side.target.fbo == 0)
            continue;

        gl::DeleteFramebuffers(1, &side.target.fbo);
        gl::DeleteTextures(1, &side.target.texture);
    }
}

auto KeptPicture::ThisFrame(int width, int height) -> RenderTarget
{
    Side& side = m_sides[1 - m_last];

    if (side.target.fbo == 0)
    {
        gl::GenTextures(1, &side.target.texture);
        gl::GenFramebuffers(1, &side.target.fbo);
    }

    const bool sizeChanged = side.width != width || side.height != height;

    if (sizeChanged)
    {
        SizeTarget(side.target, width, height, TexelFormat::HalfFloats);
        side.width = width;
        side.height = height;
    }

    m_isDrawn = true;
    return side.target;
}

void KeptPicture::EndFrame()
{
    if (!m_isDrawn)
        return;

    m_last = 1 - m_last;
    m_hasPicture = true;
    m_isDrawn = false;
}

void KeptPicture::Clear()
{
    m_hasPicture = false;
    m_isDrawn = false;
}

} // namespace gv::engine
