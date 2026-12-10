// Field patches compiled to GLSL: field/FieldCompiler.cpp. The source text, its uniforms and
// distance bounds. Each maths op's gradient: test_field_maths.cpp. GPU against CPU:
// gl/test_field_glsl.cpp.

#include "field/FieldCompiler.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <cmath>

using namespace gv;
using model::FieldOp;
using model::NodeType;

namespace {

auto Position(test::NodeScene& scene, model::Axis axis) -> std::string
{
    return scene.Add(NodeType::Position, [axis](model::Node& n) { model::ParamsOf<model::PositionParams>(n).axis = axis; });
}

/// A field maths node of `op` with `inputs` wired into its field inputs, in order ("" leaves one unwired).
auto Maths(test::NodeScene& scene, FieldOp op, const std::vector<std::string>& inputs) -> std::string
{
    const std::string id = scene.Add(NodeType::FieldMath, [op](model::Node& n) { n.params = model::FieldMathDefaults(op); });
    for (size_t i = 0; i < std::min(inputs.size(), static_cast<size_t>(model::FieldInputCount(op))); ++i)
    {
        if (!inputs[i].empty())
            model::Connect(scene.Graph(), inputs[i], id, static_cast<int>(i));
    }
    model::FollowWires(scene.Graph());
    REQUIRE(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    return id;
}

auto Source(test::NodeScene& scene, const std::string& output) -> std::string
{
    const auto program = field::Compile(scene.Graph(), output);
    REQUIRE(program.error.empty());
    return field::FunctionGlsl(program, "f");
}

} // namespace

TEST_CASE("field compiler: a small patch's source, settings as uniforms, each node once", "[field]")
{
    test::NodeScene scene;
    const std::string x = Position(scene, model::Axis::X);
    CHECK(Source(scene, Maths(scene, FieldOp::Add, {x, scene.Add(NodeType::Constant)})) == "uniform float f_u[1];\n"
                                                                                           "vec4 f(vec3 p)\n{\n"
                                                                                           "    vec4 v0 = vec4(p.x, 1.0, 0.0, 0.0);\n"
                                                                                           "    vec4 v1 = vec4(f_u[0], 0.0, 0.0, 0.0);\n"
                                                                                           "    vec4 v2 = v0 + v1;\n"
                                                                                           "    return v2;\n}\n");
    // x used twice is worked out once; an unwired input is its number; settings follow it.
    const std::string square = Maths(scene, FieldOp::Multiply, {x, x});
    CHECK(Source(scene, Maths(scene, FieldOp::Smoothstep, {square})) == "uniform float f_u[2];\n"
                                                                        "vec4 f(vec3 p)\n{\n"
                                                                        "    vec4 v0 = vec4(p.x, 1.0, 0.0, 0.0);\n"
                                                                        "    vec4 v1 = gvFieldMul(v0, v0);\n"
                                                                        "    vec4 v2 = gvFieldSmoothstep(v1, f_u[0], f_u[1]);\n"
                                                                        "    return v2;\n}\n");
    const auto clamp = field::Compile(scene.Graph(), Maths(scene, FieldOp::Clamp, {}));
    CHECK(clamp.uniforms == std::vector<field::UniformSource>{{"field-4", "a"}, {"field-4", "low"}, {"field-4", "high"}});
    CHECK(clamp.dims == 2);
    CHECK(field::Compile(scene.Graph(), Maths(scene, FieldOp::Add, {Position(scene, model::Axis::Z)})).dims == 3);
}

TEST_CASE("field compiler: moving a slider or a Number wire changes uniforms, never the source; rewiring does", "[field]")
{
    test::NodeScene scene;
    const std::string constant = scene.Add(NodeType::Constant);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string mix = Maths(scene, FieldOp::Mix, {Position(scene, model::Axis::X), constant});
    model::Connect(scene.Graph(), lfo, mix, model::ParamInput(scene.Node(mix), 2)); // into "by"
    const auto before = field::Compile(scene.Graph(), mix);
    CHECK(field::UniformValues(before, scene.Graph(), {{lfo, 0.25f}}) == std::vector<float>{1.f, 0.25f});

    model::ParamsOf<model::ConstantParams>(scene.Node(constant)).value = 3.f;
    const auto after = field::Compile(scene.Graph(), mix);
    CHECK(field::FunctionGlsl(after, "f") == field::FunctionGlsl(before, "f"));
    CHECK(field::UniformValues(after, scene.Graph(), {{lfo, 0.75f}}) == std::vector<float>{3.f, 0.75f});

    model::Connect(scene.Graph(), Position(scene, model::Axis::Y), mix, 2);
    model::FollowWires(scene.Graph());
    CHECK(field::FunctionGlsl(field::Compile(scene.Graph(), mix), "f") != field::FunctionGlsl(before, "f"));
}

TEST_CASE("field compiler: what isn't a field doesn't compile, in plain words", "[field]")
{
    test::NodeScene scene;
    CHECK(field::Compile(scene.Graph(), scene.Add(NodeType::Lfo)).error == "LFO doesn't give a field.");
    CHECK(field::Compile(scene.Graph(), "nothing").error == "A field comes from a node that isn't there.");
    const auto program = field::Compile(scene.Graph(), "nothing");
    CHECK(field::FunctionGlsl(program, "f") == "vec4 f(vec3 p)\n{\n    return vec4(0.0);\n}\n");
}

TEST_CASE("field compiler: how far a field can be trusted as a distance", "[field]")
{
    test::NodeScene scene;
    const std::string x = Position(scene, model::Axis::X);
    const auto bound = [&](const std::string& node) {
        const auto program = field::Compile(scene.Graph(), node);
        return field::Bound(program, field::UniformValues(program, scene.Graph(), {}));
    };
    CHECK(bound(x).exact);
    CHECK(bound(Maths(scene, FieldOp::Add, {x})).exact); // moved by a constant: still a distance
    const std::string twice = Maths(scene, FieldOp::Multiply, {x});
    model::ParamsOf<model::FieldMathParams>(scene.Node(twice)).b = -2.f;
    CHECK(bound(twice).lipschitz == 2.0);
    CHECK_FALSE(bound(twice).exact);
    CHECK(bound(Maths(scene, FieldOp::Smoothstep, {twice})).lipschitz == 3.0); // 1.5 / (high - low) * 2
    CHECK(std::isinf(bound(Maths(scene, FieldOp::Multiply, {x, Position(scene, model::Axis::Y)})).lipschitz));
}
