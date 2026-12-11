// The GL object counters (common/metrics/GlObjects.hpp) on a real context: made and deleted
// objects balance, zero ids aren't counted; and the GPU timer (engine/GpuTimer.hpp) reports a
// frame's time once its result arrives.

#include "common/metrics/GlObjects.hpp"
#include "engine/GpuTimer.hpp"
#include "gl/GlTestContext.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;

namespace {

auto Live(metrics::GlObject kind) -> long long
{
    return metrics::TakeReadings().liveGlObjects[static_cast<size_t>(kind)];
}

} // namespace

TEST_CASE("GL objects made and deleted through the wrappers balance")
{
    REQUIRE_GL();
    const long long textures = Live(metrics::GlObject::Texture);
    const long long programs = Live(metrics::GlObject::Program);
    const long long fences = Live(metrics::GlObject::Sync);

    GLuint made[3]{};
    gl::GenTextures(3, made);
    const GLuint program = gl::CreateProgram();
    GLsync fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);

    CHECK(Live(metrics::GlObject::Texture) == textures + 3);
    CHECK(Live(metrics::GlObject::Program) == programs + 1);
    CHECK(Live(metrics::GlObject::Sync) == fences + 1);

    const GLuint withZero[4] = {made[0], 0, made[1], made[2]};
    gl::DeleteTextures(4, withZero);
    gl::DeleteProgram(program);
    gl::DeleteProgram(0);
    gl::DeleteSync(fence);

    CHECK(Live(metrics::GlObject::Texture) == textures);
    CHECK(Live(metrics::GlObject::Program) == programs);
    CHECK(Live(metrics::GlObject::Sync) == fences);
}

TEST_CASE("the GPU timer reports a frame once its result has arrived")
{
    REQUIRE_GL();
    engine::GpuTimer timer;

    timer.Begin();
    glClear(GL_COLOR_BUFFER_BIT);
    timer.End();
    glFinish();

    const auto finished = timer.TakeFinishedMs();
    REQUIRE(finished.size() == 1);
    CHECK(finished[0] >= 0.0);
    CHECK(timer.TakeFinishedMs().empty());

    timer.Release();
}
