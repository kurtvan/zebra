// Field previews drawn in greyscale (FieldPreviewShaders.hpp): their shaders, kept by field
// function.

#include "common/metrics/GlObjects.hpp"
#include "thumbnails/FieldPreviewShaders.hpp"

#include <array>

namespace gv::thumbnails {

namespace {


// A full-screen triangle from gl_VertexID; vUv is 0..1 from the bottom left.
constexpr const char* kVertexShader = R"GLSL(#version 330 core
out vec2 vUv;
void main()
{
    vec2 position = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = position;
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// The field's value at each pixel's point, black at uRange.x and white at uRange.y.
constexpr const char* kGreyscaleMain = R"GLSL(
uniform vec2 uWindow; // half the window's width and height
uniform vec2 uRange;
in vec2 vUv;
out vec4 fragColour;
void main()
{
    vec3 p = vec3((vUv * 2.0 - 1.0) * uWindow, 0.0);
    float t = clamp((gvField(p).x - uRange.x) / (uRange.y - uRange.x), 0.0, 1.0);
    fragColour = vec4(vec3(t), 1.0);
}
)GLSL";

auto CompileStage(GLenum type, const std::string& source) -> GLuint
{
    const GLuint shader = gl::CreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    return shader;
}

/// The compiler's words about `pixel`, else the linker's about `program`.
auto LinkError(GLuint program, GLuint pixel) -> std::string
{
    std::array<char, 1024> log{};
    glGetShaderInfoLog(pixel, static_cast<GLsizei>(log.size()), nullptr, log.data());
    if (log[0] == '\0')
        glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());

    return log[0] != '\0' ? log.data() : "it didn't link";
}

/// The full-screen triangle linked with `fragment`; 0 with `error` set if it doesn't link.
auto LinkProgram(const std::string& fragment, std::string& error) -> GLuint
{
    GLuint program = gl::CreateProgram();
    const GLuint vertex = CompileStage(GL_VERTEX_SHADER, kVertexShader);
    const GLuint pixel = CompileStage(GL_FRAGMENT_SHADER, fragment);
    glAttachShader(program, vertex);
    glAttachShader(program, pixel);
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE)
    {
        error = LinkError(program, pixel);
        gl::DeleteProgram(program);
        program = 0;
    }
    gl::DeleteShader(vertex);
    gl::DeleteShader(pixel);
    return program;
}

} // namespace

FieldPreviewShaders::~FieldPreviewShaders()
{
    ForgetShaders();
    gl::DeleteVertexArrays(1, &m_vao); // 0 is ignored
}

void FieldPreviewShaders::ForgetShaders()
{
    for (const auto& [function, shader] : m_shaders)
        gl::DeleteProgram(shader.program);
    m_shaders.clear();
}

auto FieldPreviewShaders::Has(const std::string& function) const -> bool
{
    return m_shaders.contains(function);
}

void FieldPreviewShaders::Prepare(const std::string& function, double now)
{
    ShaderFor(function, now);
}

void FieldPreviewShaders::ForgetUnused(double now, double seconds)
{
    std::erase_if(m_shaders, [&](const auto& entry) {
        const bool unused = now - entry.second.usedAt > seconds;
        if (unused)
            gl::DeleteProgram(entry.second.program);
        return unused;
    });
}

auto FieldPreviewShaders::ShaderFor(const std::string& function, double now) -> Shader&
{
    auto known = m_shaders.find(function);
    if (known != m_shaders.end())
    {
        known->second.usedAt = now;
        return known->second;
    }

    Shader shader;
    const std::string source = std::string("#version 330 core\nprecision highp float;\n") +
                               field::Prelude() + function + kGreyscaleMain;
    shader.program = LinkProgram(source, shader.error);
    shader.window = glGetUniformLocation(shader.program, "uWindow");
    shader.range = glGetUniformLocation(shader.program, "uRange");
    shader.field = glGetUniformLocation(shader.program, "gvField_u");
    shader.usedAt = now;
    return m_shaders.emplace(function, shader).first->second;
}

auto FieldPreviewShaders::Draw(const FieldPreviewJob& job, GLuint fbo, double now) -> std::string
{
    const Shader& shader = ShaderFor(job.function, now);
    if (shader.program == 0)
        return shader.error;

    if (m_vao == 0)
        gl::GenVertexArrays(1, &m_vao);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, kPreviewWidth, kPreviewHeight);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(shader.program);

    const float aspect = static_cast<float>(kPreviewWidth) / kPreviewHeight;
    glUniform2f(shader.window, aspect, 1.0f);
    glUniform2f(shader.range, job.black, job.white);
    const bool hasSettings = shader.field >= 0 && !job.uniforms.empty();
    if (hasSettings)
        glUniform1fv(shader.field, static_cast<GLsizei>(job.uniforms.size()), job.uniforms.data());

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return {};
}

} // namespace gv::thumbnails
