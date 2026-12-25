// The space operations compiled to fields: field/FieldSpace.cpp. Exact gradients against finite differences,
// each operation's values, its source and its distance bound. The node: nodes/test_field_space.cpp; the GPU:
// gl/test_field_glsl.cpp.

#include "field/FieldCompiler.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "model/nodes/FieldSpaceNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <random>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;
using model::SpaceOp;

namespace {

using Point = std::array<double, 3>;

auto AddPosition(test::NodeScene& scene, model::Axis axis) -> std::string
{
    return scene.Add(NodeType::Position, [axis](model::Node& n) {
        model::ParamsOf<model::PositionParams>(n).axis = axis;
    });
}

auto AddMaths(test::NodeScene& scene, model::FieldOp op, std::vector<std::string> inputs)
    -> std::string
{
    const std::string id = scene.Add(
        NodeType::FieldMath, [op](model::Node& n) { n.params = model::FieldMathDefaults(op); });
    for (size_t i = 0; i < inputs.size(); ++i)
        REQUIRE(model::Connect(scene.Graph(), inputs[i], id, static_cast<int>(i)));
    return id;
}

/// A space node of `op` looking up `input`, with `change` applied to its settings, and `offsets` wired in.
auto AddSpace(test::NodeScene& scene,
              SpaceOp op,
              const std::string& input,
              const std::function<void(model::FieldSpaceParams&)>& change = {},
              std::vector<std::string> offsets = {}) -> std::string
{
    const std::string id = scene.Add(NodeType::FieldSpace, [&](model::Node& n) {
        n.params = model::FieldSpaceDefaults(op);
        if (change)
            change(model::ParamsOf<model::FieldSpaceParams>(n));
    });
    REQUIRE(model::Connect(scene.Graph(), input, id, 0));
    for (size_t i = 0; i < offsets.size(); ++i)
        REQUIRE(model::Connect(scene.Graph(), offsets[i], id, static_cast<int>(i) + 1));
    model::FollowWires(scene.Graph());
    return id;
}

/// x * y + noise: curved, with slopes that change in every direction, so each chain rule shows.
auto AddCurvedField(test::NodeScene& scene) -> std::string
{
    const std::string product =
        AddMaths(scene, model::FieldOp::Multiply,
                 {AddPosition(scene, model::Axis::X), AddPosition(scene, model::Axis::Y)});
    const std::string noise = scene.Add(NodeType::Noise, [](model::Node& n) {
        n.params = model::NoiseParams{.kind = model::NoiseKind::Gradient,
                                      .threeD = true,
                                      .scale = 0.8f,
                                      .seed = 3.f};
    });
    return AddMaths(scene, model::FieldOp::Add, {product, noise});
}

struct Compiled {
    field::FieldProgram program;
    std::vector<float> uniforms;
    auto At(Point p) const -> field::Dual
    {
        return field::Evaluate(program, uniforms, p);
    }
};

auto CompileField(test::NodeScene& scene, const std::string& output) -> Compiled
{
    REQUIRE(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    Compiled compiled{field::Compile(scene.Graph(), output), {}};
    REQUIRE(compiled.program.error.empty());
    compiled.uniforms = field::UniformValues(compiled.program, scene.Graph(), {});
    return compiled;
}

/// Sample points -3..3, leaving out those `skip` says (near a seam or an axis the maths can't be stepped over).
void CheckSlopesAgainstFiniteDifferences(const Compiled& field,
                                         const std::function<bool(const Point&)>& skip = {})
{
    std::mt19937 random(11);
    std::uniform_real_distribution<double> coordinate(-3.0, 3.0);
    for (int sample = 0; sample < 60; ++sample)
    {
        const Point p{coordinate(random), coordinate(random), coordinate(random)};
        if (skip && skip(p))
            continue;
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

auto AwayFromAxis(const Point& p) -> bool
{
    return std::hypot(p[0], p[1]) < 0.4;
}

} // namespace

TEST_CASE("space: every operation has exact gradients", "[field][space]")
{
    const std::vector<std::pair<SpaceOp, std::function<void(model::FieldSpaceParams&)>>> cases{
        {SpaceOp::Move, [](auto& p) { p.x = 0.3f, p.y = -0.2f, p.z = 0.5f; }},
        {SpaceOp::Rotate, [](auto& p) { p.x = 30.f, p.y = 20.f, p.z = 40.f; }},
        {SpaceOp::Scale, [](auto& p) { p.x = 1.5f, p.y = 0.7f, p.z = 2.f; }},
        {SpaceOp::Repeat, [](auto& p) { p.x = 1.3f, p.y = 0.9f, p.z = 2.f; }},
        {SpaceOp::Repeat, [](auto& p) { p.x = 1.3f, p.y = 0.9f, p.z = 2.f, p.mirror = 1.f; }},
        {SpaceOp::Periodic, [](auto& p) { p.x = 2.f, p.y = 1.5f, p.z = 0.f; }},
        {SpaceOp::Periodic, [](auto& p) { p.x = 2.f, p.y = 1.5f, p.z = 2.5f; }},
    };
    for (const auto& [op, change] : cases)
    {
        INFO(model::SpaceOpName(op));
        test::NodeScene scene;
        CheckSlopesAgainstFiniteDifferences(
            CompileField(scene, AddSpace(scene, op, AddCurvedField(scene), change)));
    }
}

TEST_CASE("space: offset and polar have exact gradients", "[field][space]")
{
    test::NodeScene scene;
    const std::string push =
        AddMaths(scene, model::FieldOp::Sin, {AddPosition(scene, model::Axis::Y)});
    const std::string offset =
        AddSpace(scene, SpaceOp::Offset, AddCurvedField(scene), [](auto& p) { p.amount = 0.6f; },
                 {push, AddCurvedField(scene), AddPosition(scene, model::Axis::Z)});
    CheckSlopesAgainstFiniteDifferences(CompileField(scene, offset));

    test::NodeScene round;
    const std::string polar =
        AddSpace(round, SpaceOp::Polar, AddCurvedField(round), [](auto& p) { p.amount = 3.f; });
    CheckSlopesAgainstFiniteDifferences(CompileField(round, polar), AwayFromAxis);
}

TEST_CASE("space: move, rotate and scale look the field up where it was", "[field][space]")
{
    test::NodeScene scene;
    const std::string x = AddPosition(scene, model::Axis::X);
    const auto moved =
        CompileField(scene, AddSpace(scene, SpaceOp::Move, x, [](auto& p) { p.x = 1.f; }));
    CHECK_THAT(moved.At({3.0, 0.0, 0.0}).value, WithinAbs(2.0, 1e-12)); // slid along: x - 1

    const auto turned =
        CompileField(scene, AddSpace(scene, SpaceOp::Rotate, x, [](auto& p) { p.z = 90.f; }));
    CHECK_THAT(turned.At({0.5, 2.0, 0.0}).value,
               WithinAbs(2.0, 1e-9)); // x turned a quarter turn is y

    const auto scaled =
        CompileField(scene, AddSpace(scene, SpaceOp::Scale, x, [](auto& p) { p.x = 2.f; }));
    CHECK_THAT(scaled.At({3.0, 0.0, 0.0}).value, WithinAbs(1.5, 1e-12)); // twice as big: x / 2

    // A scale of 0 is out of the slider's range, but a show file (or a wire) can still ask for it.
    const std::string flat = AddSpace(scene, SpaceOp::Scale, x, [](auto& p) { p.x = 0.f; });
    const auto flatProgram = field::Compile(scene.Graph(), flat);
    const auto flatUniforms = field::UniformValues(flatProgram, scene.Graph(), {});
    CHECK(std::isfinite(field::Evaluate(flatProgram, flatUniforms, {3.0, 0.0, 0.0}).value));
}

TEST_CASE("space: offset pushes by the fields, repeat tiles, polar goes round", "[field][space]")
{
    test::NodeScene scene;
    const std::string x = AddPosition(scene, model::Axis::X),
                      y = AddPosition(scene, model::Axis::Y);
    const auto pushed = CompileField(
        scene, AddSpace(scene, SpaceOp::Offset, x, [](auto& p) { p.amount = 2.f; }, {y}));
    CHECK_THAT(pushed.At({1.0, 0.25, 0.0}).value, WithinAbs(1.5, 1e-12)); // x + 2 * y

    const auto tiled =
        CompileField(scene, AddSpace(scene, SpaceOp::Repeat, x, [](auto& p) { p.x = 2.f; }));
    CHECK_THAT(tiled.At({3.5, 0.0, 0.0}).value, WithinAbs(1.5, 1e-12));
    CHECK_THAT(tiled.At({-0.5, 0.0, 0.0}).value, WithinAbs(1.5, 1e-12));
    const auto mirrored = CompileField(
        scene, AddSpace(scene, SpaceOp::Repeat, x, [](auto& p) { p.x = 2.f, p.mirror = 1.f; }));
    CHECK_THAT(mirrored.At({3.5, 0.0, 0.0}).value,
               WithinAbs(0.5, 1e-12)); // the second tile runs backwards
    CHECK_THAT(mirrored.At({1.5, 0.0, 0.0}).value, WithinAbs(1.5, 1e-12));
    const auto sideways =
        CompileField(scene, AddSpace(scene, SpaceOp::Repeat, y, [](auto& p) { p.x = 2.f; }));
    CHECK_THAT(sideways.At({3.5, 0.7, 0.0}).value,
               WithinAbs(0.7, 1e-12)); // no period along y: not repeated

    const auto rings = CompileField(scene, AddSpace(scene, SpaceOp::Polar, y));
    CHECK_THAT(rings.At({3.0, 4.0, 0.0}).value,
               WithinAbs(5.0, 1e-12)); // its y is the distance from the centre
    const auto angle =
        CompileField(scene, AddSpace(scene, SpaceOp::Polar, x, [](auto& p) { p.amount = 4.f; }));
    CHECK_THAT(angle.At({0.0, 2.0, 0.0}).value,
               WithinAbs(1.0, 1e-9));                    // a quarter turn of 4 copies is 1
    CHECK(angle.At({0.0, 0.0, 0.0}).gradient[0] == 0.0); // on the axis: no angle, no slope
}

TEST_CASE("space: made periodic, the field joins up at its ends", "[field][space]")
{
    test::NodeScene scene;
    const auto periodic =
        CompileField(scene, AddSpace(scene, SpaceOp::Periodic, AddCurvedField(scene),
                                     [](auto& p) { p.x = 2.f, p.y = 1.5f, p.z = 0.f; }));
    for (const Point p : {Point{0.3, 0.2, 0.5}, Point{-1.1, 0.9, -0.4}})
    {
        const field::Dual a = periodic.At(p);
        const field::Dual shiftedX = periodic.At({p[0] + 2.0, p[1], p[2]});
        const field::Dual shiftedY = periodic.At({p[0], p[1] - 1.5, p[2]});
        CHECK_THAT(shiftedX.value, WithinAbs(a.value, 1e-9));
        CHECK_THAT(shiftedY.value, WithinAbs(a.value, 1e-9));
        CHECK_THAT(shiftedX.gradient[1], WithinAbs(a.gradient[1], 1e-9));
    }
    const double atSeam = periodic.At({1.999999999, 0.3, 0.2}).value;
    CHECK_THAT(atSeam,
               WithinAbs(periodic.At({0.0, 0.3, 0.2}).value, 1e-6)); // no jump where it wraps
}

TEST_CASE("space: its source calls the input as a function; errors in plain words",
          "[field][space]")
{
    test::NodeScene scene;
    const std::string x = AddPosition(scene, model::Axis::X);
    const std::string move = AddSpace(scene, SpaceOp::Move, x, [](auto& p) { p.x = 1.f; });
    const auto program = field::Compile(scene.Graph(), move);
    REQUIRE(program.functions.size() == 1);
    CHECK(program.uniforms ==
          std::vector<field::UniformSource>{{move, "alongX"}, {move, "alongY"}, {move, "alongZ"}});
    const std::string source = field::FunctionGlsl(program, "f");
    CHECK(source.find("vec4 f_f0_space(vec3 p, int kind") != std::string::npos);
    CHECK(source.find("f_f0_space(p, 0, vec4(0.0), vec4(0.0), vec4(0.0), vec4(f_u[0], f_u[1], "
                      "f_u[2], 0.0))") != std::string::npos);
    CHECK(source.find("_octaves") == std::string::npos);
    CHECK(field::FunctionGlsl(program, "f") == source); // the same patch, the same text

    test::NodeScene empty;
    const std::string alone = empty.Add(NodeType::FieldSpace);
    CHECK(field::Compile(empty.Graph(), alone).error == "Move: wire a field into it to move.");
}

TEST_CASE("space: its distance bound follows how the move stretches space", "[field][space]")
{
    test::NodeScene scene;
    const std::string x = AddPosition(scene, model::Axis::X);
    const auto bound = [&](SpaceOp op, const std::function<void(model::FieldSpaceParams&)>& change,
                           std::vector<std::string> offsets = {}) {
        const Compiled compiled =
            CompileField(scene, AddSpace(scene, op, x, change, std::move(offsets)));
        return field::Bound(compiled.program, compiled.uniforms).lipschitz;
    };
    CHECK(bound(SpaceOp::Move, {}) == 1.0);
    CHECK(bound(SpaceOp::Rotate, [](auto& p) { p.z = 40.f; }) == 1.0);
    CHECK(bound(SpaceOp::Scale, [](auto& p) { p.x = 2.f, p.y = 4.f, p.z = 5.f; }) ==
          0.5); // the field is x / 2 at most
    CHECK(bound(SpaceOp::Repeat, {}) == 1.0);
    CHECK(bound(SpaceOp::Offset, [](auto& p) { p.amount = 2.f; }, {x}) == 3.0); // 1 + 2 * 1
    CHECK(std::isinf(bound(SpaceOp::Polar, {})));
    CHECK(std::isinf(bound(SpaceOp::Periodic, {})));
}

TEST_CASE("space: how far a field goes before it repeats", "[field][space]")
{
    using Period = std::array<double, 3>;
    constexpr double kNeverChanges = std::numeric_limits<double>::infinity();
    test::NodeScene scene;
    const auto periodOf = [&](const std::string& node) {
        const Compiled compiled = CompileField(scene, node);
        return field::PeriodOf(compiled.program, compiled.uniforms);
    };
    const std::string noise = scene.Add(NodeType::Noise); // 2D: the same all along z
    const std::string tiles =
        AddSpace(scene, SpaceOp::Periodic, noise, [](auto& p) { p.x = 2.f, p.y = 3.f, p.z = 0.f; });
    CHECK(periodOf(noise) == Period{0.0, 0.0, kNeverChanges});
    CHECK(periodOf(tiles) == Period{2.0, 3.0, kNeverChanges});

    // Sliding it, and maths with a number, change nothing; maths with a field that never repeats does.
    const std::string slid = AddSpace(scene, SpaceOp::Move, tiles, [](auto& p) { p.x = 0.7f; });
    CHECK(periodOf(AddMaths(scene, model::FieldOp::Abs, {slid})) == periodOf(tiles));
    const std::string x = AddPosition(scene, model::Axis::X);
    CHECK(periodOf(AddMaths(scene, model::FieldOp::Add, {tiles, x})) ==
          Period{0.0, 3.0, kNeverChanges});
    CHECK(periodOf(AddSpace(scene, SpaceOp::Rotate, tiles)) == Period{});
}
