// Marching rays to a Camera's field objects on the GPU: the shader, its uniforms each frame, and the copy of
// the triangles' depth that rays stop at (FieldSurfacesPass.hpp).

#include "scene3d/FieldSurfacesPass.hpp"

#include "common/metrics/GlObjects.hpp"
#include "scene3d/FieldSurfaces.hpp"
#include "scene3d/GlProgram.hpp"

namespace gv::scene3d {

namespace {

constexpr const char* kMain = R"GLSL(
uniform float uMaxDistance;
uniform sampler2D uTrianglesDepth;
uniform vec3 uSurfaceColour[gvSurfaceCount];
in vec2 vUv;
out vec4 fragColour;

void main()
{
    vec3 ray = gvRayThrough(vUv);
    float ahead = dot(ray, uForward);
    float triangles = gvForwardOfDepth(texture(uTrianglesDepth, vUv).r) / ahead;
    float start = gvForwardOfDepth(0.0) / ahead;
    GvHit hit = gvMarch(vec3(0.0), ray, start, min(triangles, uMaxDistance));
    if (hit.surface < 0)
        discard;

    vec3 p = ray * hit.t;
    vec3 light = gvLight(p, gvNormal(hit.surface, p));
    fragColour = vec4(clamp(uSurfaceColour[hit.surface] * light, 0.0, 1.0), 1.0);
    gl_FragDepth = gvDepthOfForward(hit.t * ahead);
}
)GLSL";

auto FragmentGlsl(const std::string& surfacesGlsl) -> std::string
{
    return "#version 330 core\nprecision highp float;\n" + surfacesGlsl + RaysGlsl() +
           LightingGlsl() + kMain;
}

} // namespace

FieldSurfacesShader::FieldSurfacesShader(const std::string& surfacesGlsl)
    : m_program(LinkProgram(FullScreenVertexGlsl(), FragmentGlsl(surfacesGlsl), m_error))
    , m_lights(m_program)
{
}

FieldSurfacesShader::~FieldSurfacesShader()
{
    gl::DeleteProgram(m_program); // 0 is ignored
}

auto FieldSurfacesShader::At(const std::string& name) const -> GLint
{
    return glGetUniformLocation(m_program, name.c_str());
}

void FieldSurfacesShader::SetCamera(const PassFrame& frame) const
{
    const CameraRays rays = RaysOf(frame.view, frame.projection);
    glUniform3fv(At("uForward"), 1, rays.forward.data());
    glUniform3fv(At("uRight"), 1, rays.right.data());
    glUniform3fv(At("uUp"), 1, rays.up.data());
    glUniform2fv(At("uLens"), 1, rays.lens.data());
    glUniform2f(At("uProjection"), frame.projection[10], frame.projection[14]);

    glUniform1i(At("uMaxSteps"), frame.scene.camera.maxSteps);
    glUniform1f(At("uMaxDistance"), frame.scene.camera.maxDistance);
    glUniform1i(At("uTrianglesDepth"), 0);
}

void FieldSurfacesShader::SetObjects(const PassFrame& frame) const
{
    const auto objects = FieldObjectsOf(frame.scene);
    for (size_t surface = 0; surface < objects.size(); ++surface)
    {
        const DrawnObject& object = *objects[surface];
        const SurfaceNumbers numbers = SurfaceNumbersOf(object, frame.eye);
        const std::string index = "[" + std::to_string(surface) + "]";
        glUniform3fv(At("uSurfaceEye" + index), 1, numbers.eye.data());
        glUniformMatrix3fv(At("uSurfaceTurn" + index), 1, GL_FALSE, numbers.turn.data());
        glUniform4fv(At("uSurfaceShape" + index), 1, numbers.shape.data());
        glUniform3fv(At("uSurfaceColour" + index), 1, object.material.colour.data());

        const std::vector<float>& settings = object.field->uniforms;
        if (!settings.empty())
        {
            glUniform1fv(At(FieldUniformName(surface)), static_cast<GLsizei>(settings.size()),
                         settings.data());
        }
    }
}

void FieldSurfacesShader::Draw(const PassFrame& frame) const
{
    glUseProgram(m_program);
    SetCamera(frame);
    SetObjects(frame);
    m_lights.Set(frame.scene.lights, frame.eye);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(0);
}

auto FieldSurfacesShaderFor(FieldSurfacesShaders& shaders, const Scene& scene)
    -> std::shared_ptr<FieldSurfacesShader>
{
    if (scene.surfacesGlsl.empty())
        return nullptr;

    auto& shader = shaders[scene.surfacesGlsl];
    if (shader == nullptr)
        shader = std::make_shared<FieldSurfacesShader>(scene.surfacesGlsl);
    return shader;
}

FieldSurfacesPass::~FieldSurfacesPass()
{
    // GL ignores the names that are still 0.
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteFramebuffers(1, &m_fbo);
    gl::DeleteTextures(1, &m_depth);
}

void FieldSurfacesPass::Use(std::shared_ptr<FieldSurfacesShader> shader)
{
    m_shader = std::move(shader);
}

void FieldSurfacesPass::Draw(const PassFrame& frame)
{
    const bool hasShader = m_shader != nullptr && m_shader->Ok();
    if (!hasShader || frame.scene.surfacesGlsl.empty())
        return;

    CopyDepth(frame);
    if (m_vao == 0)
        gl::GenVertexArrays(1, &m_vao);

    glBindTexture(GL_TEXTURE_2D, m_depth);
    glBindVertexArray(m_vao);
    m_shader->Draw(frame);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void FieldSurfacesPass::SizeDepthCopy(int width, int height)
{
    if (m_depth != 0 && m_width == width && m_height == height)
        return;

    if (m_depth == 0)
    {
        gl::GenTextures(1, &m_depth);
        gl::GenFramebuffers(1, &m_fbo);
    }
    m_width = width;
    m_height = height;

    // The same format as the Camera's own depth (CameraRenderer::Resize): a blit needs that.
    glBindTexture(GL_TEXTURE_2D, m_depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT,
                 GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
}

void FieldSurfacesPass::CopyDepth(const PassFrame& frame)
{
    SizeDepthCopy(frame.width, frame.height);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, frame.framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbo);
    glBlitFramebuffer(0, 0, frame.width, frame.height, 0, 0, frame.width, frame.height,
                      GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
}

} // namespace gv::scene3d
