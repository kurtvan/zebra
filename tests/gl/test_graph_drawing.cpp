// What the 3D node graph is drawn with (src/graphview/draw/), as Zebra will while a show plays: a
// broken shader ends nothing, OpenGL's state can be left alone, and every object is freed.

#include "gl/GlCheckup.hpp"
#include "gl/GlTestContext.hpp"
#include "graphview/draw/BigPixels.hpp"
#include "graphview/draw/GlStateGuard.hpp"
#include "graphview/draw/GraphPicture.hpp"
#include "graphview/draw/Lettering.hpp"
#include "graphview/draw/Paper.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace gv::graphview;
using gv::test::CountObjects;
using gv::test::ReadAllState;

namespace {

const char* const kVertex = "void main() { gl_Position = vec4(0.0); }";
const char* const kFragment = "out vec4 colour; void main() { colour = vec4(1.0); }";

/// Makes everything a frame is drawn with, and uses what binds the most.
void DrawSomething()
{
    const GraphPicture shapes;
    const BigPixels bigPixels;
    Lettering lettering;
    Paper paper{Paper::Kind::Plain};
    Paper small{Paper::Kind::Small};
    small.Begin(30, 20);
    bigPixels.DrawOutlines(small, true);
    paper.Begin(60, 40);
    bigPixels.Enlarge(small, 2);
    lettering.Write("Zebra", {}, {}, {});
    lettering.Draw({});
}

} // namespace

TEST_CASE("3D graph: a shader that doesn't compile or link says so, and leaves nothing behind")
{
    REQUIRE_GL();
    const int before = CountObjects();
    {
        const Program good("wires", kVertex, kFragment);
        CHECK(good.Problem().empty());

        const Program broken("wires", kVertex, "void main() { nonsense(); }");
        INFO(broken.Problem());
        CHECK(broken.Problem().starts_with(
            "The 3D graph can't draw its wires: a shader doesn't compile.\n"));
        CHECK(broken.Problem().find("nonsense") != std::string::npos);

        const Program apart("text", kVertex,
                            "in vec3 vMissing; out vec4 colour;"
                            "void main() { colour = vec4(vMissing, 1.0); }");
        CHECK(apart.Problem().starts_with("The 3D graph can't draw its text: its shaders"));
    }
    CHECK(CountObjects() == before);
}

TEST_CASE("3D graph: a state guard lets it draw, and then puts OpenGL's state back")
{
    REQUIRE_GL();
    const gv::test::Mess mess;
    while (glGetError() != GL_NO_ERROR)
        ;
    const auto before = ReadAllState();
    {
        const GlStateGuard guard;
        CHECK(ReadAllState() != before);
        DrawSomething();
    }
    CHECK(ReadAllState() == before);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("3D graph: what it's drawn with is freed, every time")
{
    REQUIRE_GL();
    const int before = CountObjects();
    for (int time = 0; time < 5; ++time)
    {
        const GlStateGuard guard;
        DrawSomething();
    }
    CHECK(CountObjects() == before);
}
