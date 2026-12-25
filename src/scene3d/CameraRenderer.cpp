#include "scene3d/CameraRenderer.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "scene3d/ParticlesPass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace gv::scene3d {

namespace {

constexpr const char* kLogCategory = "scene3d";

// GLSL 3.30 that is also GLSL ES 3.00 but for its #version line.
constexpr const char* kVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
uniform mat4 uModel;
uniform vec3 uScale;      // MeshSize: the mesh is built at size one
uniform float uThickness;
uniform mat4 uViewProjection;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUv;
void main()
{
    vec4 world = uModel * vec4(aPosition * uScale + aNormal * uThickness, 1.0);
    vWorld = world.xyz;
    vNormal = transpose(inverse(mat3(uModel))) * aNormal;
    vUv = aUv;
    gl_Position = uViewProjection * world;
}
)GLSL";

// After its #version line and MaterialGlsl.
constexpr const char* kFragmentShader = R"GLSL(
const int kMaxLights = 8; // TrianglesPass::kMaxLights
const float kAmbient = 0.15;
uniform int uLightCount;
uniform int uLightKind[kMaxLights];    // 0: sun, 1: point
uniform vec3 uLightColour[kMaxLights];
uniform vec3 uLightVector[kMaxLights]; // sun: towards it; point: where it is
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec3 normal = normalize(gl_FrontFacing ? vNormal : -vNormal);
    vec3 light = vec3(kAmbient);
    for (int i = 0; i < kMaxLights; ++i)
    {
        if (i >= uLightCount)
            break;
        vec3 toLight = uLightVector[i];
        float falloff = 1.0;
        if (uLightKind[i] == 1)
        {
            vec3 offset = uLightVector[i] - vWorld;
            float distance = length(offset);
            toLight = offset / max(distance, 1e-4);
            falloff = 1.0 / (1.0 + 0.05 * distance * distance);
        }
        light += uLightColour[i] * max(dot(normal, toLight), 0.0) * falloff;
    }
    fragColor = vec4(clamp(gvSurface(light, vUv), 0.0, 1.0), 1.0);
}
)GLSL";

auto Link() -> GLuint
{
    const std::string fragment =
        std::string("#version 330 core\n") + MaterialGlsl() + kFragmentShader;
    const GLuint program = gl::CreateProgram();
    char log[1024] = {};
    for (const auto& [type, source] : {std::pair{GL_VERTEX_SHADER, kVertexShader},
                                       std::pair{GL_FRAGMENT_SHADER, fragment.c_str()}})
    {
        const GLuint shader = gl::CreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            GV_LOG_ERROR(kLogCategory, "shader failed to compile: %s", log);
        }
        glAttachShader(program, shader);
        gl::DeleteShader(shader); // freed with the program
    }
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        GV_LOG_ERROR(kLogCategory, "program failed to link: %s", log);
    }
    return program;
}

void DeleteMesh(GLuint vao, GLuint vbo)
{
    gl::DeleteVertexArrays(1, &vao);
    gl::DeleteBuffers(1, &vbo);
}

} // namespace

TrianglesPass::TrianglesPass()
    : m_program(Link())
    , m_model(glGetUniformLocation(m_program, "uModel"))
    , m_scale(glGetUniformLocation(m_program, "uScale"))
    , m_thickness(glGetUniformLocation(m_program, "uThickness"))
    , m_viewProjection(glGetUniformLocation(m_program, "uViewProjection"))
    , m_lightCount(glGetUniformLocation(m_program, "uLightCount"))
    , m_lightKind(glGetUniformLocation(m_program, "uLightKind[0]"))
    , m_lightColour(glGetUniformLocation(m_program, "uLightColour[0]"))
    , m_lightVector(glGetUniformLocation(m_program, "uLightVector[0]"))
    , m_material(m_program)
{
}

TrianglesPass::~TrianglesPass()
{
    for (auto& [node, mesh] : m_meshes)
        DeleteMesh(mesh.vao, mesh.vbo);
    gl::DeleteProgram(m_program);
}

auto TrianglesPass::MeshFor(const DrawnObject& object) -> const CachedMesh&
{
    CachedMesh& cached = m_meshes[object.nodeId];
    const int detail = MeshDetail(object);
    const bool isCurrent = cached.vao != 0 && cached.kind == object.kind && cached.detail == detail;

    if (isCurrent)
        return cached;

    if (cached.vao == 0)
    {
        gl::GenVertexArrays(1, &cached.vao);
        gl::GenBuffers(1, &cached.vbo);
    }
    const std::vector<float> mesh = MeshOf(object);
    glBindVertexArray(cached.vao);
    glBindBuffer(GL_ARRAY_BUFFER, cached.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.size() * sizeof(float)), mesh.data(), GL_STATIC_DRAW);
    constexpr GLsizei kStride = kVertexFloats * sizeof(float);
    for (GLuint attribute = 0; attribute < 3; ++attribute)
    {
        // position, normal, UV
        constexpr GLint kSizes[] = {3, 3, 2};
        constexpr size_t kOffsets[] = {0, 3, 6};
        glEnableVertexAttribArray(attribute);
        glVertexAttribPointer(attribute, kSizes[attribute], GL_FLOAT, GL_FALSE, kStride,
                              reinterpret_cast<const void*>(kOffsets[attribute] * sizeof(float)));
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    cached.kind = object.kind;
    cached.detail = detail;
    cached.count = static_cast<int>(mesh.size()) / kVertexFloats;
    ++m_uploads;
    return cached;
}

void TrianglesPass::DrawObject(const DrawnObject& object, const PictureTextures& pictures)
{
    const CachedMesh& mesh = MeshFor(object);

    if (mesh.count == 0)
        return;

    const MeshSize size = MeshSizeOf(object);
    glUniformMatrix4fv(m_model, 1, GL_FALSE, object.transform.data());
    glUniform3fv(m_scale, 1, size.scale.data());
    glUniform1f(m_thickness, size.thickness);
    m_material.Set(object.material, pictures);
    glBindVertexArray(mesh.vao);

    if (ShowsBack(object))
        glDisable(GL_CULL_FACE);

    glDrawArrays(GL_TRIANGLES, 0, mesh.count);
    glEnable(GL_CULL_FACE); // as CameraRenderer::Draw set it
}

void TrianglesPass::Draw(const PassFrame& frame)
{
    // Meshes of objects no longer seen go.
    std::erase_if(m_meshes, [&](auto& entry) {
        const bool seen = std::ranges::any_of(frame.scene.objects, [&](const DrawnObject& object) { return object.nodeId == entry.first; });
        if (!seen)
            DeleteMesh(entry.second.vao, entry.second.vbo);
        return !seen;
    });

    const int lights = std::min(static_cast<int>(frame.scene.lights.size()), kMaxLights);
    std::array<GLint, kMaxLights> kinds{};
    std::array<float, kMaxLights * 3> colours{};
    std::array<float, kMaxLights * 3> vectors{};
    for (size_t i = 0; i < static_cast<size_t>(lights); ++i)
    {
        const SceneLight& light = frame.scene.lights[i];
        const bool sun = light.kind == model::LightKind::Sun;
        kinds[i] = sun ? 0 : 1;
        std::copy_n(light.colour.begin(), 3, colours.begin() + static_cast<long>(i * 3));
        std::copy_n((sun ? light.direction : light.position).begin(), 3, vectors.begin() + static_cast<long>(i * 3));
    }
    const Matrix viewProjection = Multiply(frame.projection, frame.view);

    glUseProgram(m_program);
    glUniformMatrix4fv(m_viewProjection, 1, GL_FALSE, viewProjection.data());
    glUniform1i(m_lightCount, lights);
    if (lights > 0)
    {
        glUniform1iv(m_lightKind, lights, kinds.data());
        glUniform3fv(m_lightColour, lights, colours.data());
        glUniform3fv(m_lightVector, lights, vectors.data());
    }
    for (const DrawnObject& object : frame.scene.objects)
    {
        if (!object.particles) // those are dots: ParticlesPass
            DrawObject(object, frame.pictures);
    }

    MaterialUniforms::ReleasePicture();
    glBindVertexArray(0);
    glUseProgram(0);
}

CameraRenderer::CameraRenderer()
{
    auto triangles = std::make_unique<TrianglesPass>();
    m_triangles = triangles.get();
    m_passes.push_back(std::move(triangles));

    auto particles = std::make_unique<ParticlesPass>();
    m_particles = particles.get();
    m_passes.push_back(std::move(particles));
}

void CameraRenderer::DrawParticlesFrom(const ParticleSystems* systems)
{
    m_particles->DrawFrom(systems);
}

CameraRenderer::~CameraRenderer()
{
    gl::DeleteFramebuffers(1, &m_fbo);
    const GLuint textures[] = {m_colour, m_depth};
    gl::DeleteTextures(2, textures);
}

void CameraRenderer::Resize(int width, int height)
{
    if (width == m_width && height == m_height && m_fbo != 0)
        return;
    if (m_fbo == 0)
    {
        gl::GenFramebuffers(1, &m_fbo);
        gl::GenTextures(1, &m_colour);
        gl::GenTextures(1, &m_depth);
    }
    m_width = width;
    m_height = height;
    auto setUp = [&](GLuint texture, GLint format, GLenum layout, GLenum type) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, layout, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };
    setUp(m_colour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    // A texture, not a renderbuffer, so a later pass can read the depth.
    setUp(m_depth, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colour, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depth, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        GV_LOG_ERROR(kLogCategory, "camera framebuffer %dx%d is incomplete", width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void CameraRenderer::Draw(const Scene& scene, float timeDelta, long long frame, GLuint fbo, int width, int height, int divisor)
{
    if (frame < 0 || frame != m_lastFrame)
        m_distance += scene.camera.speed * timeDelta;
    m_lastFrame = frame;

    divisor = std::max(divisor, 1);
    Resize(std::max(width / divisor, 1), std::max(height / divisor, 1));
    const Vec3 eye = EyeOf(scene.camera, m_distance);
    const float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    const PassFrame pass{.scene = scene,
                         .eye = eye,
                         .view = ViewMatrix(scene.camera, eye),
                         .projection = ProjectionMatrix(scene.camera, aspect),
                         .width = m_width,
                         .height = m_height,
                         .framebuffer = m_fbo,
                         .depthTexture = m_depth,
                         .pictures = m_pictures};

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, m_width, m_height);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glClearColor(scene.camera.background[0], scene.camera.background[1], scene.camera.background[2], 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    for (const auto& each : m_passes)
        each->Draw(pass);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    // Scaled up to the picture's size.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void CameraRenderer::ShowPictures(PictureTextures pictures)
{
    m_pictures = std::move(pictures);
}

void CameraRenderer::Reset()
{
    m_distance = 0.0f;
    m_lastFrame = -1;
}

} // namespace gv::scene3d
