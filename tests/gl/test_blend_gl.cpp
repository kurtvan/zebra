// What a Blend node draws (engine/PictureBlender): each mode on known colours, the ends of the
// amount, see-through pictures, and its place in a lane's frame.

#include "engine/PictureBlender.hpp"
#include "engine/PictureSources.hpp"
#include "engine/RenderPlan.hpp"
#include "gl/TestLane.hpp"
#include "model/nodes/BlendNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <ostream>

using namespace gv;
using engine::PictureAlpha;
using model::BlendMode;
using model::NodeType;

namespace {

/// Red, green, blue, alpha: 0..255.
struct Colour {
    std::array<int, 4> rgba{};

    /// Within what rounding to 8 bits can change.
    auto operator==(const Colour& other) const -> bool
    {
        for (size_t i = 0; i < rgba.size(); ++i)
        {
            if (std::abs(rgba[i] - other.rgba[i]) > 2)
                return false;
        }

        return true;
    }
};

auto operator<<(std::ostream& out, const Colour& colour) -> std::ostream&
{
    for (const int channel : colour.rgba)
        out << channel << ' ';

    return out;
}

auto OnePixel(const Colour& colour) -> GLuint
{
    std::vector<std::uint8_t> bytes;

    for (const int channel : colour.rgba)
        bytes.push_back(static_cast<std::uint8_t>(channel));

    return test::Texture(1, 1, bytes);
}

struct Blender {
    /// `a` and `b` blended: one pixel of each.
    auto Blend(const Colour& a,
               const Colour& b,
               BlendMode mode,
               float amount,
               PictureAlpha alpha = PictureAlpha::SeeThrough) -> Colour
    {
        const GLuint textureA = OnePixel(a);
        const GLuint textureB = OnePixel(b);
        blender.Draw({textureA, alpha}, {textureB, alpha}, {mode, amount}, target.fbo, 1, 1);
        glDeleteTextures(1, &textureA);
        glDeleteTextures(1, &textureB);
        return Drawn();
    }

    auto Drawn() -> Colour
    {
        std::array<std::uint8_t, 4> pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return {{pixel[0], pixel[1], pixel[2], pixel[3]}};
    }

    engine::PictureBlender blender;
    engine::TargetStack targets;
    engine::RenderTarget target = targets.Take(1, 1);
};

const Colour kColourA{{204, 102, 51, 255}}; // 0.8, 0.4, 0.2
const Colour kColourB{{128, 153, 26, 255}}; // 0.5, 0.6, 0.1

} // namespace

TEST_CASE("blend: each mode on two solid colours", "[gl]")
{
    REQUIRE_GL();
    Blender gl;
    const std::vector<std::pair<BlendMode, Colour>> expected = {
        {BlendMode::Crossfade, kColourB},           {BlendMode::OnTop, kColourB},
        {BlendMode::Add, {{255, 255, 77, 255}}},    {BlendMode::Screen, {{230, 194, 72, 255}}},
        {BlendMode::Multiply, {{102, 61, 5, 255}}}, {BlendMode::Difference, {{76, 51, 25, 255}}},
        {BlendMode::Subtract, {{76, 0, 25, 255}}},  {BlendMode::Lighten, {{204, 153, 51, 255}}},
        {BlendMode::Darken, {{128, 102, 26, 255}}}, {BlendMode::Overlay, {{204, 122, 10, 255}}},
    };
    REQUIRE(expected.size() == model::BlendModes().size());

    for (const auto& [mode, colour] : expected)
    {
        INFO(model::BlendModes()[static_cast<size_t>(mode)].label);
        CHECK(gl.Blend(kColourA, kColourB, mode, 0.f) == kColourA);
        CHECK(gl.Blend(kColourA, kColourB, mode, 1.f) == colour);

        Colour half;
        for (size_t i = 0; i < 4; ++i)
            half.rgba[i] = (kColourA.rgba[i] + colour.rgba[i]) / 2;
        CHECK(gl.Blend(kColourA, kColourB, mode, 0.5f) == half);
    }
}

TEST_CASE("blend: where B is cut away A shows as it is, and the other way round", "[gl]")
{
    REQUIRE_GL();
    Blender gl;
    const Colour cutAway{{255, 255, 255, 0}}; // its leftover colour mustn't show

    for (size_t i = 0; i < model::BlendModes().size(); ++i)
    {
        const auto mode = static_cast<BlendMode>(i);
        INFO(model::BlendModes()[i].label);
        const bool fades = mode == BlendMode::Crossfade;

        CHECK(gl.Blend(cutAway, kColourB, mode, 1.f) == kColourB);
        CHECK(gl.Blend(cutAway, cutAway, mode, 1.f) == Colour{});
        // Half way through a crossfade, A is half gone and nothing has come in its place.
        CHECK(gl.Blend(kColourA, cutAway, mode, 0.5f) ==
              (fades ? Colour{{204, 102, 51, 128}} : kColourA));
        CHECK(gl.Blend(kColourA, cutAway, mode, 1.f) == (fades ? Colour{} : kColourA));
    }
}

TEST_CASE("blend: two pictures both partly see-through", "[gl]")
{
    REQUIRE_GL();
    Blender gl;
    const Colour red{{255, 0, 0, 128}};
    const Colour green{{0, 255, 0, 128}};

    // As solid as the two layers together: 0.5 + 0.5 * 0.5. Of that, green is 2 parts, red 1.
    CHECK(gl.Blend(red, green, BlendMode::OnTop, 1.f) == Colour{{85, 170, 0, 191}});
    // Screened over the half of red that's there, yellow; over the other half, green.
    CHECK(gl.Blend(red, green, BlendMode::Screen, 1.f) == Colour{{170, 170, 0, 191}});
    // Half the amount: B covers a quarter.
    CHECK(gl.Blend(red, green, BlendMode::OnTop, 0.5f) == Colour{{153, 102, 0, 159}});
    // A crossfade between two half-solid pictures stays half solid.
    CHECK(gl.Blend(red, green, BlendMode::Crossfade, 0.5f) == Colour{{128, 128, 0, 128}});
}

TEST_CASE("blend: an opaque picture's alpha is ignored, and no picture is transparent", "[gl]")
{
    REQUIRE_GL();
    Blender gl;
    const Colour junkA{{204, 102, 51, 0}};
    const Colour junkB{{128, 153, 26, 90}};
    CHECK(gl.Blend(junkA, junkB, BlendMode::Darken, 1.f, PictureAlpha::Opaque) ==
          Colour{{128, 102, 26, 255}});

    gl.blender.Draw({}, {}, {BlendMode::Add, 1.f}, gl.target.fbo, 1, 1);
    CHECK(gl.Drawn() == Colour{});
}

namespace {

/// Two presets, one that draws red on A and one that feeds back (black) on B, into a Blend.
struct PresetPatch {
    PresetPatch()
    {
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        red = AddPreset("red.milk");
        black = AddPreset("feedback.milk");
        blend = model::AddNode(graph, NodeType::Blend, 0.f, 0.f);
        model::Connect(graph, blend, "viewport", 0);
    }

    auto AddPreset(const std::string& fixture) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
        model::ParamsOf<model::MilkdropPresetParams>(*graph.Find(id)).path =
            test::kPresets + fixture;
        return id;
    }

    /// The centre of the finished frame.
    auto Show(BlendMode mode, float amount) -> Colour
    {
        graph.Find(blend)->params = model::BlendParams{mode, amount};
        const engine::RenderProgram program = engine::CompileProgram(graph);
        const std::string top = program.Top() != nullptr ? program.Top()->presetPath.string() : "";
        const engine::InstanceId instance = ++instances;
        REQUIRE(lane.Prepare(instance, top, engine::LanePlanOf(program, "scene")).ok);
        const auto pixel = lane.CentreOf(instance);
        return {{pixel[0], pixel[1], pixel[2], pixel[3]}};
    }

    model::Graph graph;
    std::string red, black, blend;
    test::TestLane lane;
    engine::InstanceId instances{0};
};

} // namespace

TEST_CASE("blend: on a lane, two presets", "[gl]")
{
    REQUIRE_GL();
    PresetPatch patch;
    model::Connect(patch.graph, patch.black, patch.blend, 0);
    model::Connect(patch.graph, patch.red, patch.blend, 1);

    CHECK(patch.Show(BlendMode::Screen, 1.f).rgba[0] > 200);
    CHECK(patch.Show(BlendMode::Screen, 0.f).rgba[0] < 40);
    CHECK(patch.Show(BlendMode::Multiply, 1.f).rgba[0] < 40);
}

TEST_CASE("blend: on a lane, a gated B leaves the preset on A showing", "[gl]")
{
    REQUIRE_GL();
    PresetPatch patch;
    const std::string gate = model::AddNode(patch.graph, NodeType::LumaGate, 0.f, 0.f);
    patch.graph.Find(gate)->params = model::LumaGateParams{.threshold = 0.5f};
    model::Connect(patch.graph, patch.red, patch.blend, 0);
    model::Connect(patch.graph, patch.black, gate, 0);

    // Straight in, the black preset covers the red one; gated, it's cut away.
    model::Connect(patch.graph, patch.black, patch.blend, 1);
    CHECK(patch.Show(BlendMode::OnTop, 1.f).rgba[0] < 40);
    model::Connect(patch.graph, gate, patch.blend, 1);
    CHECK(patch.Show(BlendMode::OnTop, 1.f).rgba[0] > 200);
    CHECK(patch.Show(BlendMode::Multiply, 1.f).rgba[0] > 200);
}

TEST_CASE("blend: on a lane, with only B wired it draws B over nothing", "[gl]")
{
    REQUIRE_GL();
    PresetPatch patch;
    model::Connect(patch.graph, patch.red, patch.blend, 1);
    CHECK(patch.Show(BlendMode::Screen, 1.f).rgba[0] > 200);
    CHECK(patch.Show(BlendMode::Screen, 0.f) == Colour{{0, 0, 0, 255}});
}
