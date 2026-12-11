// The Expression node's formula: field/FieldExpression.cpp reads it, field/FieldCompiler.cpp makes steps of it.
// The node: nodes/test_expression.cpp; the GPU: gl/test_field_glsl.cpp.

#include "field/FieldCompiler.hpp"
#include "field/FieldExpression.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;

namespace {

using Point = std::array<double, 3>;

struct Compiled {
    field::FieldProgram program;
    std::vector<float> uniforms;
    auto At(Point p) const -> field::Dual
    {
        return field::Evaluate(program, uniforms, p);
    }
};

/// An Expression node with `formula` (and, if given, fields wired into a, b, c), compiled.
auto CompileFormula(test::NodeScene& scene,
                    const std::string& formula,
                    std::vector<std::string> inputs = {}) -> Compiled
{
    const std::string id = scene.Add(NodeType::Expression, [&](model::Node& n) {
        model::ParamsOf<model::ExpressionParams>(n).formula = formula;
    });
    for (size_t i = 0; i < inputs.size(); ++i)
        REQUIRE(model::Connect(scene.Graph(), inputs[i], id, static_cast<int>(i)));
    model::FollowWires(scene.Graph());

    Compiled compiled{field::Compile(scene.Graph(), id), {}};
    compiled.uniforms = field::UniformValues(compiled.program, scene.Graph(), {});
    return compiled;
}

auto ValueOf(const std::string& formula, Point p = {0.4, -0.7, 0.2}) -> double
{
    test::NodeScene scene;
    const Compiled compiled = CompileFormula(scene, formula);
    REQUIRE(compiled.program.error.empty());
    return compiled.At(p).value;
}

} // namespace

TEST_CASE("expression: reads numbers, variables, brackets and the usual order of sums",
          "[field][expression]")
{
    CHECK(field::ParseExpression("1 + 2 * 3").terms.size() == 5);
    CHECK_THAT(ValueOf("1 + 2 * 3"), WithinAbs(7.0, 1e-6));
    CHECK_THAT(ValueOf("(1 + 2) * 3"), WithinAbs(9.0, 1e-6));
    CHECK_THAT(ValueOf("10 - 4 - 3"), WithinAbs(3.0, 1e-6)); // left to right
    CHECK_THAT(ValueOf("-x"), WithinAbs(-0.4, 1e-6));
    CHECK_THAT(ValueOf("2 ^ 3 ^ 2"), WithinAbs(512.0, 1e-3)); // right to left
    CHECK_THAT(ValueOf("-2 ^ 2"), WithinAbs(-4.0, 1e-6));     // the minus is outside the power
    CHECK_THAT(ValueOf("x / 4"), WithinAbs(0.1, 1e-6));
    CHECK_THAT(ValueOf("  .5e1 * x "), WithinAbs(2.0, 1e-6));
    CHECK_THAT(ValueOf("pi"), WithinAbs(3.14159265, 1e-6));
    CHECK_THAT(ValueOf("e"), WithinAbs(2.71828183, 1e-6));
}

TEST_CASE("expression: its functions are the Field maths operations", "[field][expression]")
{
    const Point p{0.4, -0.7, 0.2};
    CHECK_THAT(ValueOf("sin(x * 3) + cos(y)"), WithinAbs(std::sin(1.2) + std::cos(-0.7), 1e-6));
    CHECK_THAT(ValueOf("abs(y) * sign(y)"), WithinAbs(-0.7, 1e-6));
    CHECK_THAT(ValueOf("min(x, y) + max(x, z)"), WithinAbs(-0.7 + 0.4, 1e-6));
    CHECK_THAT(ValueOf("mix(x, y, 0.25)"), WithinAbs(0.4 + 0.25 * (-0.7 - 0.4), 1e-6));
    CHECK_THAT(ValueOf("pow(x, 2) + x ^ 2"), WithinAbs(0.32, 1e-6));
    CHECK_THAT(ValueOf("atan2(y, x)"), WithinAbs(std::atan2(-0.7, 0.4), 1e-6));
    CHECK_THAT(ValueOf("sqrt(exp(log(4)))"), WithinAbs(2.0, 1e-5));
    CHECK_THAT(ValueOf("fract(y) + floor(y)"), WithinAbs(-0.7, 1e-6));
    CHECK_THAT(ValueOf("mod(7, 3)"), WithinAbs(1.0, 1e-6));
    CHECK_THAT(ValueOf("z", p), WithinAbs(0.2, 1e-12));
}

TEST_CASE("expression: a, b, c are its field inputs, or their numbers while unwired",
          "[field][expression]")
{
    test::NodeScene scene;
    const std::string y = scene.Add(NodeType::Position, [](model::Node& n) {
        model::ParamsOf<model::PositionParams>(n).axis = model::Axis::Y;
    });
    const Compiled wired = CompileFormula(scene, "a * 2 + b", {y});
    CHECK_THAT(wired.At({0.0, 3.0, 0.0}).value, WithinAbs(6.0, 1e-9)); // b is its own number, 0
    CHECK(wired.program.uniforms.size() == 1);                         // only the one that's used
    CHECK(wired.At({0.0, 3.0, 0.0}).gradient[1] == 2.0);
    CHECK(wired.program.dims == 2);

    CHECK(CompileFormula(scene, "x + z").program.dims == 3);
}

TEST_CASE("expression: its gradients are exact", "[field][expression]")
{
    test::NodeScene scene;
    const Compiled field =
        CompileFormula(scene, "sin(x * 3) * y + mix(x, z, 0.3) ^ 2 + atan2(y, 2 + x)");
    REQUIRE(field.program.error.empty());

    std::mt19937 random(5);
    std::uniform_real_distribution<double> coordinate(-2.0, 2.0);
    for (int sample = 0; sample < 40; ++sample)
    {
        const Point p{coordinate(random), coordinate(random), coordinate(random)};
        for (size_t axis = 0; axis < 3; ++axis)
        {
            auto plus = p, minus = p;
            plus[axis] += 1e-6;
            minus[axis] -= 1e-6;
            const double slope = (field.At(plus).value - field.At(minus).value) / 2e-6;
            CHECK_THAT(field.At(p).gradient[axis],
                       WithinAbs(slope, 2e-5 * std::max(1.0, std::abs(slope))));
        }
    }
}

TEST_CASE("expression: a formula that doesn't read says where, in plain words",
          "[field][expression]")
{
    const auto error = [](const std::string& formula) {
        return field::ParseExpression(formula).error;
    };
    CHECK(error("") == "The formula stops too soon (at character 1)");
    CHECK(error("x +") == "The formula stops too soon (at character 4)");
    CHECK(error("(x + 1") == "A bracket is never closed (at character 7)");
    CHECK(error("x $ 1") == "I didn't expect '$' here (at character 3)");
    CHECK(error("w + 1") == "I don't know \"w\". Use x, y, z, a, b, c, pi or e (at character 1)");
    CHECK(error("sine(x)") == "I don't know a function called \"sine\" (at character 1)");
    CHECK(error("min(x)") == "min needs 2 numbers (at character 6)");
    CHECK(error("sin(x") == "sin needs 1 number, then a closing bracket (at character 6)");
    CHECK(error("x / y") == "You can only divide by a number, like x / 2 (at character 6)");
    CHECK(error("x / 0") == "You can't divide by 0 (at character 6)");

    test::NodeScene scene;
    const Compiled broken = CompileFormula(scene, "x +");
    CHECK(broken.program.error == "Expression: The formula stops too soon (at character 4).");
}

TEST_CASE("expression: its numbers become literals in the source, so one formula gives one text",
          "[field][expression]")
{
    test::NodeScene scene;
    const Compiled compiled = CompileFormula(scene, "x * 3 - 0.25");
    const std::string source = field::FunctionGlsl(compiled.program, "f");
    CHECK(source.find("vec4(3.0, 0.0, 0.0, 0.0)") != std::string::npos);
    CHECK(source.find("vec4(0.25, 0.0, 0.0, 0.0)") != std::string::npos);
    CHECK(source.find("f_u") == std::string::npos); // no settings to move: no uniforms
    CHECK(field::FunctionGlsl(compiled.program, "f") == source);
}
