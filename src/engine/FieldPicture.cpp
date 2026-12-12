// Draws Draw field and Raymarch nodes' fields as pictures: their shaders and their smaller pictures (FieldPicture.hpp).

#include "engine/FieldPicture.hpp"

#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace gv::engine {

namespace {

// A full-screen triangle from gl_VertexID, as the video chain draws; vUv is 0..1 from the bottom left.
constexpr const char* kVertexShader = R"GLSL(#version 330 core
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// Everything but the field: the window, the ramp, and main. The ramp mixes stop to stop, in order.
constexpr const char* kPictureMain = R"GLSL(
uniform vec2 uWindow;  // half the window's width and height, in field units
uniform vec3 uCentre;  // the point at the picture's centre
uniform vec2 uRange;   // the numbers the ramp spans
uniform int uStopCount;
uniform vec4 uStops[8]; // each: where it sits, then its colour
in vec2 vUv;
out vec4 fragColour;
vec3 gvRamp(float t)
{
    vec3 colour = uStops[0].yzw;
    for (int i = 1; i < 8 && i < uStopCount; ++i)
    {
        float span = uStops[i].x - uStops[i - 1].x;
        float k = span > 0.0 ? clamp((t - uStops[i - 1].x) / span, 0.0, 1.0) : step(uStops[i].x, t);
        colour = mix(colour, uStops[i].yzw, k);
    }
    return colour;
}
void main()
{
    vec3 p = vec3((vUv * 2.0 - 1.0) * uWindow, 0.0) + uCentre;
    float value = gvField(p).x;
    float t = uRange.y == uRange.x ? step(uRange.x, value) : (value - uRange.x) / (uRange.y - uRange.x);
    fragColour = vec4(gvRamp(t), 1.0);
}
)GLSL";

/// Compiles one stage of `program` and attaches it, to be linked (and its log read) together.
auto AttachStage(GLuint program, GLenum type, const std::string& source) -> GLuint
{
    const GLuint shader = gl::CreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    glAttachShader(program, shader);
    return shader;
}

/// Links the full-screen triangle with `fragment`; 0 with `error` set (the compiler's or linker's words) if it fails.
auto LinkProgram(const std::string& fragment, std::string& error) -> GLuint
{
    GLuint program = gl::CreateProgram();
    const GLuint vertex = AttachStage(program, GL_VERTEX_SHADER, kVertexShader);
    const GLuint pixel = AttachStage(program, GL_FRAGMENT_SHADER, fragment);
    glLinkProgram(program);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE)
    {
        std::array<char, 2048> log{};
        glGetShaderInfoLog(pixel, static_cast<GLsizei>(log.size()), nullptr, log.data()); // the field's own shader
        if (log[0] == '\0')
            glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        error = log[0] != '\0' ? log.data() : "it didn't link";
        gl::DeleteProgram(program);
        program = 0;
    }
    gl::DeleteShader(vertex);
    gl::DeleteShader(pixel);
    return program;
}

} // namespace

FieldShader::FieldShader(const std::string& function, bool terrain)
    : m_terrain(terrain)
{
    const char* main = terrain ? TerrainMainGlsl() : kPictureMain;
    m_program = LinkProgram(std::string("#version 330 core\nprecision highp float;\n") + field::Prelude() + function + main, m_error);
    if (m_program != 0)
        FindUniforms();
}

FieldShader::~FieldShader()
{
    gl::DeleteProgram(m_program); // 0 is ignored
}

void FieldShader::FindUniforms()
{
    m_window = glGetUniformLocation(m_program, "uWindow");
    m_centre = glGetUniformLocation(m_program, "uCentre");
    m_range = glGetUniformLocation(m_program, "uRange");
    m_stopCount = glGetUniformLocation(m_program, "uStopCount");
    m_stops = glGetUniformLocation(m_program, "uStops");
    m_field = glGetUniformLocation(m_program, "gvField_u");
}

void FieldShader::Draw(const FieldStep& step, int width, int height, float travelled) const
{
    if (m_terrain)
    {
        glUseProgram(m_program);
        SetTerrainUniforms(m_program, step, width, height, travelled);
        SetFieldUniforms(step);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glUseProgram(0);
        return;
    }
    const model::DrawFieldParams& look = step.look;
    // Scale 1 spans -1..1 bottom to top; the width follows the canvas's shape.
    const float half = 1.0f / std::max(look.scale, 1e-4f);
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    glUseProgram(m_program);
    glUniform2f(m_window, half * aspect, half);
    glUniform3f(m_centre, look.offsetX, look.offsetY, step.program.dims == 3 ? look.depth : 0.0f); // a 2D field: the slice z = 0
    glUniform2f(m_range, look.low, look.high);
    static_assert(sizeof(model::ColourStop) == 4 * sizeof(float)); // at, red, green, blue: one vec4 each
    const auto stops = static_cast<GLsizei>(std::min<size_t>(look.stops.size(), model::kMaxColourStops));
    glUniform1i(m_stopCount, stops);
    glUniform4fv(m_stops, stops, reinterpret_cast<const float*>(look.stops.data()));
    SetFieldUniforms(step);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(0);
}

void FieldShader::SetFieldUniforms(const FieldStep& step) const
{
    if (m_field >= 0 && !step.uniforms.empty())
        glUniform1fv(m_field, static_cast<GLsizei>(step.uniforms.size()), step.uniforms.data());
}

auto FieldShaderFor(FieldShaders& shaders, const FieldStep& step) -> std::shared_ptr<FieldShader>
{
    const bool terrain = step.terrain.has_value();
    auto& shader = shaders[(terrain ? "terrain\n" : "") + step.function];
    if (shader == nullptr)
        shader = std::make_shared<FieldShader>(step.function, terrain);
    return shader;
}

FieldPicture::~FieldPicture()
{
    // GL ignores the names that are still 0.
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteFramebuffers(1, &m_fbo);
    gl::DeleteTextures(1, &m_texture);
}

void FieldPicture::Use(std::shared_ptr<FieldShader> shader)
{
    if (shader != nullptr && shader->Ok())
        m_shader = std::move(shader);
}

void FieldPicture::Fly(const FieldStep& step, float timeDelta, long long frame)
{
    if (step.terrain && (frame < 0 || frame != m_lastFrame))
        m_travelled += step.terrain->speed * timeDelta;
    m_lastFrame = frame;
}

void FieldPicture::SizeSmallPicture(int width, int height)
{
    if (m_texture != 0 && m_width == width && m_height == height)
        return;
    if (m_texture == 0)
    {
        gl::GenTextures(1, &m_texture);
        gl::GenFramebuffers(1, &m_fbo);
    }
    m_width = width;
    m_height = height;
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
}

void FieldPicture::Draw(const FieldStep& step, GLuint fbo, int width, int height)
{
    const int divisor = std::max(step.divisor, 1);
    const int smallWidth = std::max(width / divisor, 1), smallHeight = std::max(height / divisor, 1);
    if (divisor > 1)
        SizeSmallPicture(smallWidth, smallHeight);
    glBindFramebuffer(GL_FRAMEBUFFER, divisor > 1 ? m_fbo : fbo);
    glViewport(0, 0, smallWidth, smallHeight);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (m_shader != nullptr)
    {
        if (m_vao == 0)
            gl::GenVertexArrays(1, &m_vao);
        glBindVertexArray(m_vao);
        m_shader->Draw(step, width, height, m_travelled);
        glBindVertexArray(0);
    }
    if (divisor > 1)
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glBlitFramebuffer(0, 0, smallWidth, smallHeight, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine
