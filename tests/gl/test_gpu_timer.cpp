// GPU zones: a zone around real GL work reports a time above zero, collecting never waits for
// the GPU, and zones are skipped (not queued) while tracing is off.

#include "gl/GlTestContext.hpp"

#include "common/GpuTimer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace gv::profiler;

namespace {

constexpr int kSize = 1024;

const char* kVertexShader = R"(#version 410 core
void main()
{
    vec2 corner = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    gl_Position = vec4(corner, 0.0, 1.0);
})";

/// Slow on purpose: many dependent sines per pixel, so the GPU takes tens of milliseconds.
const char* kFragmentShader = R"(#version 410 core
out vec4 colour;
void main()
{
    float value = gl_FragCoord.x * 0.001;
    for (int i = 0; i < 2000; ++i)
        value = sin(value * 1.7 + 0.3);
    colour = vec4(value, 0.0, 0.0, 1.0);
})";

auto CompileShader(GLenum type, const char* source) -> GLuint
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    return shader;
}

auto MakeSlowProgram() -> GLuint
{
    const GLuint program = glCreateProgram();
    const GLuint vertex = CompileShader(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return program;
}

/// Draws the slow shader over a large target: GL work that takes measurable GPU time.
void DrawSomething(GLuint fbo, GLuint program, GLuint vertexArray)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, kSize, kSize);
    glUseProgram(program);
    glBindVertexArray(vertexArray);

    for (int i = 0; i < 4; ++i)
        glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto MakeTarget() -> GLuint
{
    const GLuint texture = gv::test::Texture(kSize, kSize, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return fbo;
}

auto GpuZonesOn(const std::string& trackName) -> std::vector<ZoneRecord>
{
    for (const TrackSnapshot& track : SnapshotTracks())
    {
        if (track.name == trackName)
            return track.zones;
    }
    return {};
}

auto MillisecondsSince(std::chrono::steady_clock::time_point start) -> double
{
    const auto elapsed = std::chrono::steady_clock::now() - start;
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

} // namespace

TEST_CASE("a GPU zone around a draw reports more than 0 ms, without ever waiting")
{
    REQUIRE_GL();
    const GLuint fbo = MakeTarget();
    const GLuint program = MakeSlowProgram();
    GLuint vertexArray = 0;
    glGenVertexArrays(1, &vertexArray);
    GpuTimer timer("GPU timer test");
    StartRecording();

    {
        GV_GPU_ZONE(&timer, "draw");
        DrawSomething(fbo, program, vertexArray);
    }

    // Right after the draw the result isn't ready, and collecting must not wait for it.
    const auto start = std::chrono::steady_clock::now();
    timer.Collect();
    const double collectMs = MillisecondsSince(start);
    const bool readyAtOnce = !GpuZonesOn("GPU timer test").empty();

    for (int frame = 0; frame < 200 && GpuZonesOn("GPU timer test").empty(); ++frame)
    {
        glFlush();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        timer.Collect();
    }
    StopRecording();

    const auto zones = GpuZonesOn("GPU timer test");
    REQUIRE(zones.size() == 1);
    CHECK(std::string(zones.front().name) == "draw");

    const double gpuMs = static_cast<double>(zones.front().endNs - zones.front().startNs) / 1e6;
    CHECK(gpuMs > 0.0);
    CHECK_FALSE(readyAtOnce);
    CHECK(collectMs < gpuMs / 2);

    timer.Release();
    glDeleteVertexArrays(1, &vertexArray);
    glDeleteProgram(program);
    glDeleteFramebuffers(1, &fbo);
}

TEST_CASE("GPU zones don't nest, and time nothing while tracing is off")
{
    REQUIRE_GL();
    GpuTimer timer("GPU nesting test");

    StopRecording();
    CHECK_FALSE(timer.Begin("off"));

    StartRecording();
    REQUIRE(timer.Begin("outer"));
    CHECK_FALSE(timer.Begin("inner"));
    timer.End();
    glFinish();
    timer.Collect();
    StopRecording();

    CHECK(GpuZonesOn("GPU nesting test").size() == 1);
    timer.Release();
}
