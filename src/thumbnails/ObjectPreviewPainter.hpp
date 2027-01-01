#pragma once

// Draws object previews (ObjectPreview.hpp) on the preview renderer's GL thread with the Camera's
// own renderer (scene3d::CameraRenderer), at twice the size and brought down to it, so edges are
// smooth.

#include "scene3d/CameraRenderer.hpp"
#include "scene3d/FieldSurfacesPass.hpp"
#include "thumbnails/ObjectPreview.hpp"

#include <OpenGL/gl3.h>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// Created, used and destroyed on one thread with its context current. One for every object
/// preview: what it keeps between them is only what makes the next one quicker.
class ObjectPreviewPainter
{
public:
    ObjectPreviewPainter() = default;
    ~ObjectPreviewPainter();
    ObjectPreviewPainter(const ObjectPreviewPainter&) = delete;
    auto operator=(const ObjectPreviewPainter&) -> ObjectPreviewPainter& = delete;

    /// Whether every shader `job` needs has been compiled already (or failed to).
    [[nodiscard]] auto Has(const ObjectPreviewJob& job) const -> bool;
    /// Compiles those that are new. Slow (tens of ms), so the renderer spaces it.
    void Prepare(const ObjectPreviewJob& job);
    /// Draws `job` over all of `fbo`, kObjectPreviewWidth x kObjectPreviewHeight. Returns why it
    /// can't be drawn (the compiler's words), or "" once drawn. Leaves framebuffer 0 bound.
    auto Draw(const ObjectPreviewJob& job, GLuint fbo, double now) -> std::string;
    /// Frees the shaders of field objects, and forgets the framing of dots, that no preview has
    /// drawn with for `seconds`.
    void ForgetUnused(double now, double seconds);

private:
    /// The ball a preview of moving dots last showed, kept so that its picture holds still.
    struct ShownBall {
        scene3d::Ball ball;
        double usedAt{0.0};
    };

    void MakeLargePicture();
    /// Copies of `pictures` with the mipmaps that Materials read, until the next call.
    auto WithMipmaps(const scene3d::PictureTextures& pictures) -> scene3d::PictureTextures;
    void CopyPicture(GLuint from, GLuint to) const;
    /// What to frame `job` to. Reads some of its dots back to see where they are.
    auto BallFor(const ObjectPreviewJob& job, double now) -> std::optional<scene3d::Ball>;

    std::unique_ptr<scene3d::CameraRenderer> m_camera; //!< Made for the first preview.
    scene3d::FieldSurfacesShaders m_shaders;           //!< By Scene::surfacesGlsl.
    std::map<std::string, double> m_usedAt; //!< When each of those last drew, in seconds.
    bool m_drawsDots{false};                //!< Its Camera is ready for particles.
    std::map<std::string, ShownBall> m_balls; //!< By preview key: those with dots.
    std::vector<GLuint> m_pictures;           //!< WithMipmaps'.
    std::array<GLuint, 2> m_copyFbos{};       //!< To copy those from, and into.
    GLuint m_large{0}, m_largeFbo{0};       //!< What it's brought down from.
};

} // namespace gv::thumbnails
