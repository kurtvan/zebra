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
    vec3 normal = gvNormal(hit.surface, p);
    vec3 colour = gvColour(hit.surface, p, normal) * gvLight(p, normal);
    fragColour = vec4(gvFogged(clamp(colour, 0.0, 1.0), p), 1.0);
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
    , m_rays(m_program)
    , m_surfaces(m_program)
    , m_lights(m_program)
    , m_projection(glGetUniformLocation(m_program, "uProjection"))
    , m_maxSteps(glGetUniformLocation(m_program, "uMaxSteps"))
    , m_maxDistance(glGetUniformLocation(m_program, "uMaxDistance"))
    , m_trianglesDepth(glGetUniformLocation(m_program, "uTrianglesDepth"))
    , m_shadowSteps(glGetUniformLocation(m_program, "uShadowSteps"))
    , m_shadowSoftness(glGetUniformLocation(m_program, "uShadowSoftness"))
    , m_pixelSize(glGetUniformLocation(m_program, "uPixelSize"))
{
}

FieldSurfacesShader::~FieldSurfacesShader()
{
    gl::DeleteProgram(m_program); // 0 is ignored
}

void FieldSurfacesShader::Draw(const PassFrame& frame) const
{
    glUseProgram(m_program);
    const CameraRays rays = RaysOf(frame.view, frame.projection);
    const Vec3 eye = Rounded(frame.eye);
    m_rays.Set(rays);
    m_surfaces.Set(FieldObjectsOf(frame.scene), frame.eye);
    m_lights.Set(frame.scene, eye, eye);

    glUniform2f(m_projection, frame.projection[10], frame.projection[14]);
    glUniform1i(m_maxSteps, frame.scene.camera.maxSteps);
    glUniform1f(m_maxDistance, frame.scene.camera.maxDistance);
    glUniform1i(m_trianglesDepth, 0);
    glUniform1f(m_pixelSize, 2.0f * rays.lens[1] / static_cast<float>(frame.height));
    glUniform1i(m_shadowSteps, frame.scene.camera.shadowSteps);
    glUniform1f(m_shadowSoftness, frame.scene.camera.shadowSoftness);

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
