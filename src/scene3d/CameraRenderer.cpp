#include "scene3d/CameraRenderer.hpp"

#include "scene3d/Ride.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "scene3d/FieldSurfacesPass.hpp"
#include "scene3d/GlProgram.hpp"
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

// After its #version line, MaterialGlsl and LightingGlsl.
constexpr const char* kFragmentShader = R"GLSL(
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec3 normal = normalize(gl_FrontFacing ? vNormal : -vNormal);
    vec3 light = gvLight(vWorld, normal);
    vec3 colour = clamp(gvSurface(light, vUv), 0.0, 1.0);
    fragColor = vec4(gvFogged(colour, vWorld), 1.0);
}
)GLSL";

auto LinkTriangles() -> GLuint
{
    const std::string fragment = std::string("#version 330 core\n") + MaterialGlsl() +
                                 NoShadowsGlsl() + LightingGlsl() + kFragmentShader;
    std::string error;
    const GLuint program = LinkProgram(kVertexShader, fragment, error);

    if (program == 0)
        GV_LOG_ERROR(kLogCategory, "the triangles' shader failed: %s", error.c_str());

    return program;
}

void DeleteMesh(GLuint vao, GLuint vbo)
{
    gl::DeleteVertexArrays(1, &vao);
    gl::DeleteBuffers(1, &vbo);
}

} // namespace

TrianglesPass::TrianglesPass()
    : m_program(LinkTriangles())
    , m_model(glGetUniformLocation(m_program, "uModel"))
    , m_scale(glGetUniformLocation(m_program, "uScale"))
    , m_thickness(glGetUniformLocation(m_program, "uThickness"))
    , m_viewProjection(glGetUniformLocation(m_program, "uViewProjection"))
    , m_lights(m_program)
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

void TrianglesPass::DropUnseenMeshes(const Scene& scene)
{
    std::erase_if(m_meshes, [&](auto& entry) {
        const bool seen = std::ranges::any_of(scene.objects, [&](const DrawnObject& object) {
            return object.nodeId == entry.first && !object.field;
        });
        if (!seen)
            DeleteMesh(entry.second.vao, entry.second.vbo);
        return !seen;
    });
}

void TrianglesPass::Draw(const PassFrame& frame)
{
    DropUnseenMeshes(frame.scene);

    const Matrix viewProjection = Multiply(frame.projection, frame.view);
    glUseProgram(m_program);
    glUniformMatrix4fv(m_viewProjection, 1, GL_FALSE, viewProjection.data());
    m_lights.Set(frame.scene, Rounded(frame.eye));

    for (const DrawnObject& object : frame.scene.objects)
    {
        // Rays find the fields (FieldSurfacesPass); particles are dots (ParticlesPass).
        if (!object.field && !object.particles)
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

    auto fields = std::make_unique<FieldSurfacesPass>();
    m_fields = fields.get();
    m_passes.push_back(std::move(fields));

    auto particles = std::make_unique<ParticlesPass>();
    m_particles = particles.get();
    m_passes.push_back(std::move(particles));
}

void CameraRenderer::UseFieldShader(std::shared_ptr<FieldSurfacesShader> shader)
{
    m_fields->Use(std::move(shader));
}

void CameraRenderer::DrawParticlesFrom(const ParticleSystems* systems)
{
    m_particles->DrawFrom(systems);
}

void CameraRenderer::ShowCopiedDots(DotsByNode copies)
{
    m_particles->ShowCopies(std::move(copies));
}

void CameraRenderer::PrepareForParticles()
{
    m_particles->LinkPrograms();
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

void CameraRenderer::Draw(const Scene& scene,
                          float timeDelta,
                          long long frame,
                          GLuint fbo,
                          int width,
                          int height,
                          int divisor)
{
    const float seconds = FlyOnce(scene.camera, timeDelta, frame);

    divisor = std::max(divisor, 1);
    Resize(std::max(width / divisor, 1), std::max(height / divisor, 1));

    const auto [seated, eye] = SeatCamera(scene.camera);
    const CameraView aimed = AimView(seated, eye, seconds);
    const float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    DrawPasses({.scene = scene,
                .eye = eye,
                .view = ViewMatrix(aimed, Rounded(eye)),
                .projection = ProjectionMatrix(scene.camera, aspect),
                .width = m_width,
                .height = m_height,
                .framebuffer = m_fbo,
                .depthTexture = m_depth,
                .pictures = m_pictures});

    // Scaled up to the picture's size.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto CameraRenderer::FlyOnce(const CameraView& camera, float timeDelta, long long frame) -> float
{
    const bool hasFlownThisFrame = frame >= 0 && frame == m_lastFrame;
    m_lastFrame = frame;

    if (hasFlownThisFrame)
        return 0.0f;

    const double distance = static_cast<double>(camera.speed) * timeDelta;
    m_flight.Fly(camera.turn, camera.tilt, distance);
    return timeDelta;
}

auto CameraRenderer::SeatCamera(const CameraView& camera) const -> std::pair<CameraView, WorldPoint>
{
    const WorldPoint offset = EyeOf(camera, m_flight.Offset());

    if (!camera.ride)
        return {camera, offset};

    const Seat seat = SeatOn(*camera.ride, offset, {camera.turn, camera.tilt, camera.roll});
    CameraView seated = camera;
    seated.turn = seat.facing.turn;
    seated.tilt = seat.facing.tilt;
    seated.roll = seat.facing.roll;
    return {seated, seat.eye};
}

auto CameraRenderer::AimView(const CameraView& camera, const WorldPoint& eye, float seconds)
    -> CameraView
{
    // Getting on or off moves the eye at once, so the view doesn't come round from where it was.
    const bool isRiding = camera.ride.has_value();

    if (isRiding != m_wasRiding)
        m_aim = {};

    m_wasRiding = isRiding;

    if (!camera.lookAt)
    {
        m_aim = {};
        return camera;
    }

    const WorldPoint& target = *camera.lookAt;
    const WorldPoint toTarget{target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    const Facing own{camera.turn, camera.tilt, camera.roll};
    const Aim aim = AimAt(own, toTarget, camera.lookAtAmount, seconds, m_aim);
    m_aim = aim.memory;

    CameraView aimed = camera;
    aimed.turn = aim.facing.turn;
    aimed.tilt = aim.facing.tilt;
    aimed.roll = aim.facing.roll;
    return aimed;
}

void CameraRenderer::DrawPasses(const PassFrame& frame)
{
    const Vec3& background = frame.scene.camera.background;
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, m_width, m_height);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glClearColor(background[0], background[1], background[2], 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    for (const auto& pass : m_passes)
        pass->Draw(frame);

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

void CameraRenderer::ShowPictures(PictureTextures pictures)
{
    m_pictures = std::move(pictures);
}

void CameraRenderer::Reset()
{
    m_flight.Reset();
    m_aim = {};
    m_wasRiding = false;
    m_lastFrame = -1;
}

} // namespace gv::scene3d
