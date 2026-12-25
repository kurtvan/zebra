// Noise and Octaves compiled to fields: field/FieldNoise.cpp, field/FieldOctaves.cpp. Exact gradients against
// finite differences, stable seeds, value ranges, the layering sum and its source. The GPU: gl/test_field_glsl.cpp.

#include "field/FieldCompiler.hpp"
#include "field/FieldNoise.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;

namespace {

auto AddNoise(test::NodeScene& scene, model::NoiseKind kind, bool threeD, float seed = 1.f) -> std::string
{
    return scene.Add(NodeType::Noise, [=](model::Node& n) { n.params = model::NoiseParams{.kind = kind, .threeD = threeD, .scale = 0.7f, .seed = seed}; });
}

auto AddOctaves(test::NodeScene& scene, const std::string& input, model::OctavesParams params = {}) -> std::string
{
    const std::string id = scene.Add(NodeType::Octaves, [&](model::Node& n) { n.params = params; });
    REQUIRE(model::Connect(scene.Graph(), input, id, 0));
    return id;
}

/// x times y: curved, so the chain rule through each octave's turn shows.
auto AddProduct(test::NodeScene& scene) -> std::string
{
    const std::string x = scene.Add(NodeType::Position);
    const std::string y = scene.Add(NodeType::Position, [](model::Node& n) { model::ParamsOf<model::PositionParams>(n).axis = model::Axis::Y; });
    const std::string product = scene.Add(NodeType::FieldMath, [](model::Node& n) { n.params = model::FieldMathDefaults(model::FieldOp::Multiply); });
    model::Connect(scene.Graph(), x, product, 0);
    model::Connect(scene.Graph(), y, product, 1);
    model::FollowWires(scene.Graph());
    return product;
}

struct Compiled
{
    field::FieldProgram program;
    std::vector<float> uniforms;
    auto At(std::array<double, 3> p) const -> field::Dual { return field::Evaluate(program, uniforms, p); }
};

auto CompileField(test::NodeScene& scene, const std::string& output) -> Compiled
{
    REQUIRE(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    Compiled compiled{field::Compile(scene.Graph(), output), {}};
    REQUIRE(compiled.program.error.empty());
    compiled.uniforms = field::UniformValues(compiled.program, scene.Graph(), {});
    return compiled;
}

void CheckSlopesAgainstFiniteDifferences(const Compiled& field)
{
    std::mt19937 random(11);
    std::uniform_real_distribution<double> coordinate(-3.0, 3.0);
    for (int sample = 0; sample < 60; ++sample)
    {
        const std::array<double, 3> p{coordinate(random), coordinate(random), coordinate(random)};
        const field::Dual d = field.At(p);
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const double h = 1e-6;
            auto plus = p, minus = p;
            plus[axis] += h;
            minus[axis] -= h;
            const double slope = (field.At(plus).value - field.At(minus).value) / (2 * h);
            CHECK_THAT(d.gradient[axis], WithinAbs(slope, 2e-5 * std::max(1.0, std::abs(slope))));
        }
    }
}

} // namespace

TEST_CASE("noise: value and gradient, 2D and 3D, have exact gradients", "[field][noise]")
{
    for (const auto kind : {model::NoiseKind::Value, model::NoiseKind::Gradient})
    {
        for (const bool threeD : {false, true})
        {
            INFO((kind == model::NoiseKind::Value ? "value" : "gradient") << (threeD ? " 3D" : " 2D"));
            test::NodeScene scene;
            const Compiled noise = CompileField(scene, AddNoise(scene, kind, threeD));
            CHECK(noise.program.dims == (threeD ? 3 : 2));
            CheckSlopesAgainstFiniteDifferences(noise);
            if (!threeD)
                CHECK(noise.At({0.3, 0.4, 0.0}).value == noise.At({0.3, 0.4, 5.0}).value); // a 2D field ignores z
        }
    }
}

TEST_CASE("noise: a seed always gives the same noise, and another seed other noise", "[field][noise]")
{
    // Integer hashing: these bits never change, on any machine. A change here changes every saved show's look.
    CHECK(field::HashBits(0u) == 0u);
    CHECK(field::HashBits(1u) == 0x688990c0u);
    CHECK_THAT(field::NoiseAt(0, 2, 1.0, 7.0, {0.25, 0.5, 0.0}).value, WithinAbs(-0.4594880919, 1e-9));
    CHECK_THAT(field::NoiseAt(1, 3, 1.0, 7.0, {0.25, 0.5, 0.75}).value, WithinAbs(0.1792964025, 1e-9));
    int differing = 0;
    for (int i = 0; i < 20; ++i)
    {
        const std::array<double, 3> p{i * 0.37, i * -0.21, 0.0};
        differing += field::NoiseAt(1, 2, 1.0, 1.0, p).value != field::NoiseAt(1, 2, 1.0, 2.0, p).value ? 1 : 0;
    }
    CHECK(differing >= 19);
    CHECK(field::NoiseAt(0, 2, 1.0, 3.4, {0.3, 0.6, 0.0}).value == field::NoiseAt(0, 2, 1.0, 3.0, {0.3, 0.6, 0.0}).value); // rounded
}

TEST_CASE("noise stays within -1..1 and its slope within its bound; octaves within the sum of their gains", "[field][noise]")
{
    test::NodeScene scene;
    std::mt19937 random(3);
    std::uniform_real_distribution<double> coordinate(-50.0, 50.0);
    for (const auto kind : {model::NoiseKind::Value, model::NoiseKind::Gradient})
    {
        for (const bool threeD : {false, true})
        {
            const std::string noise = AddNoise(scene, kind, threeD);
            const Compiled single = CompileField(scene, noise);
            const Compiled layered = CompileField(scene, AddOctaves(scene, noise, {.count = 4.f, .gain = 0.5f}));
            const double slopeBound = field::Bound(single.program, single.uniforms).lipschitz;
            double highest = 0.0;
            for (int sample = 0; sample < 4000; ++sample)
            {
                const std::array<double, 3> p{coordinate(random), coordinate(random), coordinate(random)};
                const field::Dual d = single.At(p);
                highest = std::max(highest, std::abs(d.value));
                CHECK(std::hypot(d.gradient[0], d.gradient[1], d.gradient[2]) <= slopeBound);
                CHECK(std::abs(layered.At(p).value) <= 1.0 + 0.5 + 0.25 + 0.125);
            }
            CHECK(highest <= 1.0);
            CHECK(highest > 0.4); // and it does vary
        }
    }
}

TEST_CASE("noise: its source calls the prelude's noise with its kind and dims, its settings as uniforms", "[field][noise]")
{
    test::NodeScene scene;
    const std::string noise = AddNoise(scene, model::NoiseKind::Value, true);
    const auto program = field::Compile(scene.Graph(), noise);
    CHECK(program.uniforms == std::vector<field::UniformSource>{{noise, "scale"}, {noise, "seed"}});
    CHECK(field::FunctionGlsl(program, "g") == "uniform float g_u[2];\n"
                                               "vec4 g(vec3 p)\n{\n"
                                               "    vec4 v0 = gvFieldNoise(p, 0, 3, g_u[0], g_u[1]);\n"
                                               "    return v0;\n}\n");
    // No sine-based hashing.
    CHECK(std::string(field::NoiseGlsl()).find("sin(") == std::string::npos);
}

TEST_CASE("octaves: of noise and of a curved field, with a band and a fading last copy, have exact gradients", "[field][octaves]")
{
    const model::OctavesParams band{.count = 3.5f, .scaleStep = 2.1f, .gain = 0.6f, .first = 1.f};
    for (const bool threeD : {false, true})
    {
        INFO((threeD ? "3D" : "2D"));
        test::NodeScene scene;
        const Compiled layered = CompileField(scene, AddOctaves(scene, AddNoise(scene, model::NoiseKind::Gradient, threeD), band));
        CHECK(layered.program.dims == (threeD ? 3 : 2));
        CheckSlopesAgainstFiniteDifferences(layered);
    }
    test::NodeScene scene;
    CheckSlopesAgainstFiniteDifferences(CompileField(scene, AddOctaves(scene, AddProduct(scene), band)));
}

TEST_CASE("octaves of x y is the hand-written sum of turned, finer, fainter copies", "[field][octaves]")
{
    test::NodeScene scene;
    const Compiled layered = CompileField(scene, AddOctaves(scene, AddProduct(scene), {.count = 2.5f, .scaleStep = 3.f, .gain = 0.5f, .first = 1.f}));
    const double turn = std::atan2(0.6, 0.8); // each copy is turned this much more about z
    const std::array<double, 3> p{0.4, -0.7, 0.2};
    double want = 0.0;
    for (const auto& [octave, weight] : {std::pair{1, 1.0}, {2, 1.0}, {3, 0.5}}) // octaves 1, 2 and half of 3
    {
        const double scale = std::pow(3.0, octave), c = std::cos(octave * turn), s = std::sin(octave * turn);
        const double x = scale * (c * p[0] - s * p[1]), y = scale * (s * p[0] + c * p[1]);
        want += weight * std::pow(0.5, octave) * x * y;
    }
    CHECK_THAT(layered.At(p).value, WithinAbs(want, 1e-9));
    CHECK(layered.At({0.4, -0.7, 9.0}).value == layered.At(p).value); // a 2D field turns about z, so stays 2D
}

TEST_CASE("octaves of a single sine is the hand-written sum of turned, finer, fainter sines",
          "[field][octaves]")
{
    test::NodeScene scene;
    const std::string x = scene.Add(NodeType::Position);
    const std::string sine = scene.Add(NodeType::FieldMath, [](model::Node& n) {
        n.params = model::FieldMathDefaults(model::FieldOp::Sin);
    });
    REQUIRE(model::Connect(scene.Graph(), x, sine, 0));
    model::FollowWires(scene.Graph());
    const Compiled layered = CompileField(
        scene,
        AddOctaves(scene, sine, {.count = 3.f, .scaleStep = 2.f, .gain = 0.5f, .first = 0.f}));

    const double turn = std::atan2(0.6, 0.8);
    const std::array<double, 3> p{0.4, -0.7, 0.2};
    field::Dual want;
    for (int octave = 0; octave < 3; ++octave)
    {
        const double scale = std::pow(2.0, octave), amplitude = std::pow(0.5, octave);
        const double across =
            scale * (std::cos(octave * turn) * p[0] - std::sin(octave * turn) * p[1]);
        want.value += amplitude * std::sin(across);
        want.gradient[0] += amplitude * std::cos(across) * scale * std::cos(octave * turn);
        want.gradient[1] += amplitude * std::cos(across) * scale * -std::sin(octave * turn);
    }
    CHECK_THAT(layered.At(p).value, WithinAbs(want.value, 1e-9));
    CHECK_THAT(layered.At(p).gradient[0], WithinAbs(want.gradient[0], 1e-9));
    CHECK_THAT(layered.At(p).gradient[1], WithinAbs(want.gradient[1], 1e-9));
}

TEST_CASE("octaves: its source calls the layered patch as a function; errors in plain words", "[field][octaves]")
{
    test::NodeScene scene;
    const std::string x = scene.Add(NodeType::Position);
    const std::string octaves = AddOctaves(scene, x);
    const auto program = field::Compile(scene.Graph(), octaves);
    REQUIRE(program.functions.size() == 1);
    CHECK(program.uniforms == std::vector<field::UniformSource>{{octaves, "count"}, {octaves, "scaleStep"}, {octaves, "gain"}, {octaves, "first"}});
    CHECK(field::FunctionGlsl(program, "f") == "uniform float f_u[4];\n"
                                               "vec4 f_f0(vec3 p)\n{\n"
                                               "    vec4 v0 = vec4(p.x, 1.0, 0.0, 0.0);\n"
                                               "    return v0;\n}\n"
                                               "vec4 f_octaves0(vec3 p, float count, float scaleStep, float gain, float first)\n{\n"
                                               "    first = clamp(floor(first + 0.5), 0.0, 16.0);\n"
                                               "    count = clamp(count, 0.0, 16.0);\n"
                                               "    mat3 move = mat3(1.0);\n"
                                               "    float amplitude = 1.0;\n"
                                               "    vec4 sum = vec4(0.0);\n"
                                               "    float blur = gvFieldBlur;\n"
                                               "    for (int octave = 0; octave < 32; ++octave)\n    {\n"
                                               "        float o = float(octave);\n"
                                               "        if (o >= first + count)\n            break;\n"
                                               "        if (o >= first)\n"
                                               "            sum += clamp(first + count - o, 0.0, 1.0) * amplitude * gvFieldPullBack(f_f0(move * p), move);\n"
                                               "        move = gvFieldTurn2 * move * scaleStep;\n"
                                               "        amplitude *= gain;\n"
                                               "        gvFieldBlur *= scaleStep;\n    }\n"
                                               "    gvFieldBlur = blur;\n"
                                               "    return sum;\n}\n"
                                               "vec4 f(vec3 p)\n{\n"
                                               "    vec4 v0 = f_octaves0(p, f_u[0], f_u[1], f_u[2], f_u[3]);\n"
                                               "    return v0;\n}\n");
    CHECK(field::Compile(scene.Graph(), scene.Add(NodeType::Octaves)).error == "Octaves: wire a field into it to layer.");
    const std::string add = scene.Add(NodeType::FieldMath);
    const std::string loop = AddOctaves(scene, add);
    model::Connect(scene.Graph(), loop, add, 0);
    CHECK(field::Compile(scene.Graph(), loop).error.find("goes round in a loop") != std::string::npos);
}

TEST_CASE("octaves: its distance bound adds up each copy's", "[field][octaves]")
{
    test::NodeScene scene;
    const Compiled layered = CompileField(scene, AddOctaves(scene, scene.Add(NodeType::Position), {.count = 3.f, .scaleStep = 2.f, .gain = 0.5f}));
    const auto bound = field::Bound(layered.program, layered.uniforms);
    CHECK(bound.lipschitz == 3.0); // 1 + 0.5 * 2 + 0.25 * 4
    CHECK_FALSE(bound.exact);
}
