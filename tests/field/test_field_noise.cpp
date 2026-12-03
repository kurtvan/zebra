// Noise compiled to fields: field/FieldNoise.cpp. Exact gradients against finite differences, stable seeds,
// value ranges and its source. The GPU: gl/test_field_glsl.cpp.

#include "field/FieldCompiler.hpp"
#include "field/FieldNoise.hpp"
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

TEST_CASE("noise stays within -1..1, and its slope within its bound", "[field][noise]")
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
            const double slopeBound = field::Bound(single.program, single.uniforms).lipschitz;
            double highest = 0.0;
            for (int sample = 0; sample < 4000; ++sample)
            {
                const std::array<double, 3> p{coordinate(random), coordinate(random), coordinate(random)};
                const field::Dual d = single.At(p);
                highest = std::max(highest, std::abs(d.value));
                CHECK(std::hypot(d.gradient[0], d.gradient[1], d.gradient[2]) <= slopeBound);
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
    CHECK(std::string(field::Prelude()).find("sin(") == std::string::npos); // no sine-based hashing
}
