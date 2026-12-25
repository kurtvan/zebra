#pragma once

// A Camera drawing into a small picture of its own, and simple scenes for it: for the tests of what it draws.

#include "gl/GlTestContext.hpp"
#include "scene3d/CameraRenderer.hpp"
#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/FieldSurfacesPass.hpp"

namespace gv::test {

using scene3d::Vec3;

constexpr int kPictureSize = 32;

/// A picture to draw into and read back.
struct CameraPicture {
    CameraPicture()
    {
        texture = Texture(kPictureSize, kPictureSize, {});
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    ~CameraPicture()
    {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }
    /// The pixel at x, y (from the bottom left): red, green, blue.
    auto At(int x, int y) const -> Vec3
    {
        std::uint8_t pixel[4] = {};
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return {pixel[0] / 255.f, pixel[1] / 255.f, pixel[2] / 255.f};
    }
    GLuint texture{0}, fbo{0};
};

/// A Camera drawing into a picture.
struct DrawnCamera {
    void Draw(const scene3d::Scene& scene, int divisor = 1)
    {
        camera.Draw(scene, 0.f, -1, picture.fbo, kPictureSize, kPictureSize, divisor);
    }
    CameraPicture picture;
    scene3d::CameraRenderer camera;
};

inline auto
BoxObject(const std::string& id, float size, Vec3 at = {}, Vec3 colour = {0.8f, 0.8f, 0.8f})
    -> scene3d::DrawnObject
{
    scene3d::DrawnObject box{model::NodeType::Box,
                             id,
                             {{"sizeX", size}, {"sizeY", size}, {"sizeZ", size}}};
    std::copy(at.begin(), at.end(), box.transform.begin() + 12);
    box.material.colour = colour;
    return box;
}

/// A camera 5 ahead of the origin, looking at it, under a sun behind it.
inline auto LookingAtOrigin() -> scene3d::Scene
{
    scene3d::Scene scene;
    scene.camera.position = {0.f, 0.f, 5.f};
    scene.camera.background = {0.f, 0.f, 1.f};
    scene.lights.push_back({.direction = {0.f, 0.f, 1.f}});
    return scene;
}

} // namespace gv::test
