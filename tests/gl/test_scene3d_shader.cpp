// The 3D scene shaders (scene3d/Scene3dShader.hpp) compile and link, and draw ground below a sky.

#include "gl/GlTestContext.hpp"
#include "scene3d/Scene3dShader.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using gv::model::NodeType;

constexpr int kWidth = 32;
constexpr int kHeight = 18;

constexpr const char* kVertexShader = R"GLSL(#version 410
void main()
{
    vec2 corner = vec2(float(gl_VertexID & 1) * 4.0 - 1.0, float(gl_VertexID >> 1) * 4.0 - 1.0);
    gl_Position = vec4(corner, 0.0, 1.0);
}
)GLSL";

auto Compile(GLenum type, const std::string& source) -> GLuint
{
    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    std::string log(4096, '\0');
    glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
    INFO(log.c_str());
    REQUIRE(ok);
    return shader;
}

/// The 3D View's shader in `graph`, drawn at kWidth x kHeight, 10 units along an endless path, as RGBA8 rows from the bottom.
auto Draw(const gv::model::Graph& graph) -> std::vector<std::uint8_t>
{
    const auto shader = gv::scene3d::GenerateShader(graph, *graph.Find("view3d-1"));
    const GLuint program = glCreateProgram();
    const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment = Compile(GL_FRAGMENT_SHADER, shader.text);
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    REQUIRE(ok);

    const GLuint target = gv::test::Texture(kWidth, kHeight, {});
    GLuint framebuffer = 0, vertices = 0;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    glGenVertexArrays(1, &vertices);
    glBindVertexArray(vertices);
    glViewport(0, 0, kWidth, kHeight);
    glUseProgram(program);
    glUniform2f(glGetUniformLocation(program, "RENDERSIZE"), kWidth, kHeight);
    glUniform1f(glGetUniformLocation(program, "uDistance"), 10.f);
    const auto values = gv::scene3d::UniformValues(graph, shader, {});
    for (size_t i = 0; i < values.size(); ++i)
        glUniform1f(glGetUniformLocation(program, shader.uniforms[i].name.c_str()), values[i]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<std::uint8_t> pixels(static_cast<size_t>(kWidth * kHeight * 4));
    glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    CHECK(glGetError() == GL_NO_ERROR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteVertexArrays(1, &vertices);
    glDeleteTextures(1, &target);
    glDeleteProgram(program);
    return pixels;
}

auto Pixel(const std::vector<std::uint8_t>& pixels, int x, int y) -> std::vector<int>
{
    const auto* at = &pixels[static_cast<size_t>((y * kWidth + x) * 4)];
    return {at[0], at[1], at[2]};
}

} // namespace

TEST_CASE("3d shader: compiles and draws: ground below a hazy sky with a Terrain, sky alone without", "[gl][scene3d]")
{
    REQUIRE_GL();
    gv::model::Graph graph;
    gv::model::AddNode(graph, NodeType::Viewport, 0, 0);
    const std::string view = gv::model::AddNode(graph, NodeType::View3d, 0, 0);

    const auto sky = Draw(graph);
    const auto top = Pixel(sky, kWidth / 2, kHeight - 1);
    CHECK(std::ranges::all_of(top, [](int c) { return c > 100; })); // a bright sky

    gv::model::Connect(graph, gv::model::AddNode(graph, NodeType::Terrain, 0, 0), view, static_cast<int>(gv::model::View3dInput::Shape));
    gv::model::Connect(graph, gv::model::AddNode(graph, NodeType::Camera, 0, 0), view, static_cast<int>(gv::model::View3dInput::Camera));
    const auto land = Draw(graph);
    CHECK(std::ranges::all_of(Pixel(land, kWidth / 2, kHeight - 1), [](int c) { return c > 100; })); // still sky above
    CHECK(Pixel(land, 2, 0) != Pixel(sky, 2, 0)); // and ground (or water) below
}

