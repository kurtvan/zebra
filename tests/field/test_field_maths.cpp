// The field maths ops on the CPU: field/FieldMaths.cpp. Every op's gradient against finite
// differences, the values where a function isn't defined, the smooth minimum, and distance bounds.
// The GPU giving the same: gl/test_field_glsl.cpp. The node itself: nodes/test_field_math.cpp.

#include "field/FieldCompiler.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::FieldMathParams;
using model::FieldOp;
using model::NodeType;

namespace {

using Point = std::array<double, 3>;

auto AllOps() -> std::vector<FieldOp>
{
    std::vector<FieldOp> ops;
    for (int op = 0; op <= static_cast<int>(FieldOp::Length); ++op)
        ops.push_back(static_cast<FieldOp>(op));
    return ops;
}

auto Position(test::NodeScene& scene, model::Axis axis) -> std::string
{
    return scene.Add(NodeType::Position, [axis](model::Node& n) {
        model::ParamsOf<model::PositionParams>(n).axis = axis;
    });
}

/// A field maths node of `op` with `inputs` wired into its field inputs, in order ("" leaves one
/// unwired), and `configure` applied to its settings.
auto Maths(test::NodeScene& scene,
           FieldOp op,
           const std::vector<std::string>& inputs,
           const std::function<void(FieldMathParams&)>& configure = {}) -> std::string
{
    const std::string id = scene.Add(NodeType::FieldMath, [&](model::Node& n) {
        n.params = model::FieldMathDefaults(op);
        if (configure)
            configure(model::ParamsOf<FieldMathParams>(n));
    });

    const size_t count = std::min(inputs.size(), static_cast<size_t>(model::FieldInputCount(op)));
    for (size_t i = 0; i < count; ++i)
    {
        if (!inputs[i].empty())
            model::Connect(scene.Graph(), inputs[i], id, static_cast<int>(i));
    }

    model::FollowWires(scene.Graph());
    REQUIRE(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    return id;
}

struct Compiled
{
    field::FieldProgram program;
    std::vector<float> uniforms;

    auto At(Point p) const -> field::Dual
    {
        return field::Evaluate(program, uniforms, p);
    }
    auto Bound() const -> field::DistanceBound
    {
        return field::Bound(program, uniforms);
    }
};

auto CompileField(test::NodeScene& scene, const std::string& output) -> Compiled
{
    Compiled compiled{field::Compile(scene.Graph(), output), {}};
    REQUIRE(compiled.program.error.empty());
    compiled.uniforms = field::UniformValues(compiled.program, scene.Graph(), {});
    return compiled;
}

/// `op` with curved inputs, so the chain rule is tested: a = x y (or x z), b = y + x x, and the
/// third smoothstep(y). Settings are moved off their defaults where that tests more.
auto CurvedPatch(test::NodeScene& scene, FieldOp op, bool threeD) -> std::string
{
    const std::string x = Position(scene, model::Axis::X);
    const std::string y = Position(scene, model::Axis::Y);
    const std::string other = threeD ? Position(scene, model::Axis::Z) : y;

    const std::string a = Maths(scene, FieldOp::Multiply, {x, other});
    const std::string b = Maths(scene, FieldOp::Add, {y, Maths(scene, FieldOp::Multiply, {x, x})});
    const std::string c = Maths(scene, FieldOp::Smoothstep, {y});

    return Maths(scene, op, {a, b, c}, [](FieldMathParams& params) {
        params.toHigh = -3.f;
        params.low = -1.f;
        params.smoothness = 1.f;
    });
}

/// `op` with inputs whose slopes are bounded: a = 2 x, b = y - x and the third sin(z).
auto BoundedPatch(test::NodeScene& scene, FieldOp op) -> std::string
{
    const std::string x = Position(scene, model::Axis::X);
    const std::string y = Position(scene, model::Axis::Y);
    const std::string z = Position(scene, model::Axis::Z);

    const std::string a =
        Maths(scene, FieldOp::Multiply, {x}, [](FieldMathParams& params) { params.b = 2.f; });
    const std::string b = Maths(scene, FieldOp::Subtract, {y, x});
    const std::string c = Maths(scene, FieldOp::Sin, {z});

    return Maths(scene, op, {a, b, c}, [](FieldMathParams& params) { params.low = -1.f; });
}

/// The slope along `axis` at `p`, by central differences.
auto FiniteDifference(const Compiled& field, Point p, size_t axis) -> double
{
    const double h = 1e-6;
    Point plus = p;
    Point minus = p;
    plus[axis] += h;
    minus[axis] -= h;
    return (field.At(plus).value - field.At(minus).value) / (2 * h);
}

void CheckGradientsAgainstFiniteDifferences(const Compiled& field)
{
    std::mt19937 random(7);
    std::uniform_real_distribution<double> coordinate(-2.0, 2.0);
    for (int sample = 0; sample < 50; ++sample)
    {
        const Point p{coordinate(random), coordinate(random), coordinate(random)};
        const field::Dual d = field.At(p);
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const double slope = FiniteDifference(field, p, axis);
            CHECK_THAT(d.gradient[axis], WithinAbs(slope, 1e-5 * std::max(1.0, std::abs(slope))));
        }
    }
}

/// `op` with numbers set on its inputs: its value and gradient (0: nothing varies).
auto OpOfNumbers(FieldOp op, float a, float b = 0.f, float c = 0.f) -> field::Dual
{
    test::NodeScene scene;
    const std::string id = Maths(scene, op, {}, [&](FieldMathParams& params) {
        params.a = a;
        params.b = b;
        params.c = c;
    });
    return CompileField(scene, id).At({0.0, 0.0, 0.0});
}

} // namespace

TEST_CASE("field maths: every op's gradient matches finite differences, in 2D and 3D", "[field]")
{
    for (const FieldOp op : AllOps())
    {
        for (const bool threeD : {false, true})
        {
            INFO(model::FieldOpName(op) << (threeD ? " 3D" : " 2D"));
            test::NodeScene scene;
            const Compiled field = CompileField(scene, CurvedPatch(scene, op, threeD));

            CHECK(field.program.dims == (threeD ? 3 : 2));
            CheckGradientsAgainstFiniteDifferences(field);
        }
    }
}

TEST_CASE("field maths: where a function isn't defined it gives a safe number, flat", "[field]")
{
    CHECK(OpOfNumbers(FieldOp::Log, 0.f).value == std::log(1e-6));
    CHECK(OpOfNumbers(FieldOp::Sqrt, -1.f).value == 0.0);
    CHECK(OpOfNumbers(FieldOp::Atan2, 0.f, 0.f).value == 0.0);
    CHECK(OpOfNumbers(FieldOp::Length, 0.f, 0.f, 0.f).value == 0.0);
    CHECK(OpOfNumbers(FieldOp::Pow, 0.f, 2.f).value == 0.0);
    CHECK(OpOfNumbers(FieldOp::Pow, 0.f, 0.f).value == 1.0);
    CHECK(OpOfNumbers(FieldOp::Mod, 2.5f, 0.f).value == 2.5); // wrapped round 0: left as it is

    CHECK_THAT(OpOfNumbers(FieldOp::Mod, -0.5f, 2.f).value, WithinAbs(1.5, 1e-9));
    CHECK_THAT(OpOfNumbers(FieldOp::Pow, -2.f, 3.f).value, WithinAbs(8.0, 1e-6));
    CHECK_THAT(OpOfNumbers(FieldOp::Atan2, 1.f, 0.f).value, WithinAbs(M_PI / 2, 1e-6));
    CHECK_THAT(OpOfNumbers(FieldOp::Length, 2.f, 3.f, 6.f).value, WithinAbs(7.0, 1e-9));
}

TEST_CASE("field maths: smooth min and max blend only where the fields are close", "[field]")
{
    // Far apart: the same as Min and Max. Equal: a quarter of the smoothness past them.
    const auto smooth = [](FieldOp op, float a, float b, float smoothness) {
        test::NodeScene scene;
        const std::string id = Maths(scene, op, {}, [&](FieldMathParams& params) {
            params.a = a;
            params.b = b;
            params.smoothness = smoothness;
        });
        return CompileField(scene, id).At({0.0, 0.0, 0.0}).value;
    };

    CHECK(smooth(FieldOp::SmoothMin, 1.f, 3.f, 0.5f) == 1.0);
    CHECK(smooth(FieldOp::SmoothMax, 1.f, 3.f, 0.5f) == 3.0);
    CHECK_THAT(smooth(FieldOp::SmoothMin, 2.f, 2.f, 1.f), WithinAbs(1.75, 1e-6));
    CHECK_THAT(smooth(FieldOp::SmoothMax, 2.f, 2.f, 1.f), WithinAbs(2.25, 1e-6));
    CHECK(smooth(FieldOp::SmoothMin, 2.f, 2.1f, 0.f) == 2.0); // no smoothness: a sharp Min
}

TEST_CASE("field maths: each op's distance bound, never below its steepest slope", "[field]")
{
    test::NodeScene scene;
    const std::string x = Position(scene, model::Axis::X);
    const std::string y = Position(scene, model::Axis::Y);
    const std::string twiceX =
        Maths(scene, FieldOp::Multiply, {x}, [](FieldMathParams& params) { params.b = 2.f; });
    const auto bound = [&](const std::string& id) { return CompileField(scene, id).Bound(); };

    CHECK(bound(Maths(scene, FieldOp::Sin, {twiceX})).lipschitz == 2.0);
    CHECK(bound(Maths(scene, FieldOp::SmoothMin, {twiceX, y})).lipschitz == 2.0);
    CHECK_THAT(bound(Maths(scene, FieldOp::Length, {x, y})).lipschitz,
               WithinAbs(std::sqrt(2.0), 1e-12));
    CHECK(std::isinf(bound(Maths(scene, FieldOp::Floor, {x})).lipschitz));
    CHECK(bound(Maths(scene, FieldOp::Floor, {})).lipschitz == 0.0); // the same everywhere

    CHECK(std::isinf(bound(Maths(scene, FieldOp::Exp, {x})).lipschitz));
}

TEST_CASE("field maths: wherever an op's bound is finite, no gradient is steeper", "[field]")
{
    int bounded = 0;
    for (const FieldOp op : AllOps())
    {
        INFO(model::FieldOpName(op));
        test::NodeScene scene;
        const Compiled field = CompileField(scene, BoundedPatch(scene, op));
        const double lipschitz = field.Bound().lipschitz;

        if (!std::isfinite(lipschitz))
            continue;

        ++bounded;
        std::mt19937 random(3);
        std::uniform_real_distribution<double> coordinate(-2.0, 2.0);
        for (int sample = 0; sample < 200; ++sample)
        {
            const Point p{coordinate(random), coordinate(random), coordinate(random)};
            const auto g = field.At(p).gradient;
            CHECK(std::hypot(g[0], g[1], g[2]) <= lipschitz + 1e-9);
        }
    }
    CHECK(bounded == 13); // not jumps, endless slopes, or two varying fields multiplied or mixed
}

TEST_CASE("field maths: a smooth min's source calls its helper with its smoothness uniform",
          "[field]")
{
    test::NodeScene scene;
    const std::string x = Position(scene, model::Axis::X);
    const auto program = field::Compile(scene.Graph(), Maths(scene, FieldOp::SmoothMin, {x}));

    CHECK(field::FunctionGlsl(program, "f") == "uniform float f_u[2];\n"
                                               "vec4 f(vec3 p)\n{\n"
                                               "    vec4 v0 = vec4(p.x, 1.0, 0.0, 0.0);\n"
                                               "    vec4 v1 = vec4(f_u[0], 0.0, 0.0, 0.0);\n"
                                               "    vec4 v2 = gvFieldSmoothMin(v0, v1, f_u[1]);\n"
                                               "    return v2;\n}\n");
    CHECK(program.uniforms[1] == field::UniformSource{"field-1", "smoothness"});
}
