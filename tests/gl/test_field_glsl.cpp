// A compiled field's GLSL (field/FieldCompiler.cpp, FieldMathsGlsl.cpp) compiles, and gives the
// CPU's value and gradient at every pixel. Its bodies keep to GLSL ES 3.00 (WebGL 2); macOS has no
// ES compiler, so they compile as GLSL 3.30 here.

#include "field/FieldCompiler.hpp"
#include "gl/GlTestContext.hpp"
#include "model/nodes/FieldDistanceNode.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "model/nodes/FieldSpaceNode.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace gv;
using model::FieldOp;
using model::NodeType;

namespace {

constexpr int kSize = 8;

auto Shader(GLenum type, const std::string& source) -> GLuint
{
    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    char log[2048] = {};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    INFO(log << "\n" << source);
    REQUIRE(ok == GL_TRUE);
    return shader;
}

auto Add(model::Graph& graph, NodeType type, std::vector<std::string> inputs = {}, FieldOp op = FieldOp::Add) -> std::string
{
    const std::string id = model::AddNode(graph, type, 0.f, 0.f);
    if (type == NodeType::FieldMath)
        graph.Find(id)->params = model::FieldMathDefaults(op);
    for (size_t i = 0; i < inputs.size(); ++i)
        model::Connect(graph, inputs[i], id, static_cast<int>(i));
    return id;
}

/// The field drawn on the GPU at kSize x kSize points over -2..2 (z = 0.7): value and gradient per pixel.
auto DrawOnGpu(const field::FieldProgram& program, const std::vector<float>& uniforms) -> std::vector<float>
{
    // The prelude twice, as a shader with two fields has it.
    const std::string fragment = std::string("#version 330 core\nprecision highp float;\n") + field::Prelude() + field::Prelude() +
                                 field::FunctionGlsl(program, "f") + "out vec4 colour;\nvoid main()\n{\n    colour = f(vec3(gl_FragCoord.xy / " +
                                 std::to_string(kSize) + ".0 * 4.0 - 2.0, 0.7));\n}\n";
    const GLuint vs = Shader(GL_VERTEX_SHADER, "#version 330 core\nvoid main()\n{\n    vec2 c = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
                                               "    gl_Position = vec4(c * 2.0 - 1.0, 0.0, 1.0);\n}\n");
    const GLuint fs = Shader(GL_FRAGMENT_SHADER, fragment);
    const GLuint gpu = glCreateProgram();
    glAttachShader(gpu, vs);
    glAttachShader(gpu, fs);
    glLinkProgram(gpu);
    GLint linked = 0;
    glGetProgramiv(gpu, GL_LINK_STATUS, &linked);
    REQUIRE(linked == GL_TRUE);

    GLuint texture = 0, fbo = 0, vao = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, kSize, kSize, 0, GL_RGBA, GL_FLOAT, nullptr);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glViewport(0, 0, kSize, kSize);
    glUseProgram(gpu);
    glUniform1fv(glGetUniformLocation(gpu, "f_u"), static_cast<GLsizei>(uniforms.size()), uniforms.data());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<float> pixels(kSize * kSize * 4);
    glReadPixels(0, 0, kSize, kSize, GL_RGBA, GL_FLOAT, pixels.data());
    CHECK(glGetError() == GL_NO_ERROR);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteVertexArrays(1, &vao);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    glDeleteProgram(gpu);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return pixels;
}

/// `got` is `want`, to within a thousandth of it (or of 1, for small numbers).
auto Close(double got, double want) -> bool
{
    return std::abs(got - want) < 1e-3 * std::max(1.0, std::abs(want));
}

/// Each pixel's value and gradient match the CPU's at that point.
void CheckMatchesCpu(const field::FieldProgram& program,
                     const std::vector<float>& uniforms,
                     const std::vector<float>& pixels)
{
    for (int j = 0; j < kSize; ++j)
    {
        for (int i = 0; i < kSize; ++i)
        {
            const double x = (i + 0.5) / kSize * 4.0 - 2.0;
            const double y = (j + 0.5) / kSize * 4.0 - 2.0;
            const field::Dual want = field::Evaluate(program, uniforms, {x, y, 0.7});
            const float* got = &pixels[static_cast<size_t>((j * kSize + i) * 4)];

            INFO("at " << x << ", " << y);
            CHECK(Close(got[0], want.value));
            for (size_t k = 0; k < 3; ++k)
                CHECK(Close(got[k + 1], want.gradient[k]));
        }
    }
}

} // namespace

TEST_CASE("a field with every node compiles to GLSL that matches the CPU's value and gradient", "[gl][field]")
{
    REQUIRE_GL();
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string x = Add(graph, NodeType::Position), y = Add(graph, NodeType::Position), z = Add(graph, NodeType::Position);
    model::ParamsOf<model::PositionParams>(*graph.Find(y)).axis = model::Axis::Y;
    model::ParamsOf<model::PositionParams>(*graph.Find(z)).axis = model::Axis::Z;
    const std::string xy = Add(graph, NodeType::FieldMath, {x, y}, FieldOp::Multiply);
    const std::string mix = Add(graph, NodeType::FieldMath, {xy, Add(graph, NodeType::FieldMath, {y, z}), Add(graph, NodeType::FieldMath, {y}, FieldOp::Smoothstep)}, FieldOp::Mix);
    const std::string remap = Add(graph, NodeType::FieldMath, {mix}, FieldOp::Remap);
    model::ParamsOf<model::FieldMathParams>(*graph.Find(remap)).toHigh = 3.f;
    const std::string out = Add(graph, NodeType::FieldMath, {Add(graph, NodeType::FieldMath, {remap, Add(graph, NodeType::Constant)}, FieldOp::Subtract)}, FieldOp::Clamp);
    model::ParamsOf<model::FieldMathParams>(*graph.Find(out)).low = -2.f;
    model::FollowWires(graph);
    const auto program = field::Compile(graph, out);
    REQUIRE(program.error.empty());
    const auto uniforms = field::UniformValues(program, graph, {});

    CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
}

TEST_CASE("noise and octaves compile to GLSL that matches the CPU's value and gradient", "[gl][field]")
{
    REQUIRE_GL();
    for (const bool threeD : {false, true})
    {
        INFO((threeD ? "3D" : "2D"));
        model::Graph graph;
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string gradient = Add(graph, NodeType::Noise), value = Add(graph, NodeType::Noise);
        graph.Find(gradient)->params = model::NoiseParams{.kind = model::NoiseKind::Gradient, .threeD = threeD, .scale = 0.6f, .seed = 5.f};
        graph.Find(value)->params = model::NoiseParams{.kind = model::NoiseKind::Value, .threeD = threeD, .scale = 1.3f, .seed = 9.f};
        const std::string octaves = Add(graph, NodeType::Octaves, {gradient});
        graph.Find(octaves)->params = model::OctavesParams{.count = 3.5f, .scaleStep = 2.f, .gain = 0.5f, .first = 1.f};
        const std::string out = Add(graph, NodeType::FieldMath, {octaves, Add(graph, NodeType::Octaves, {value})});
        model::FollowWires(graph);
        const auto program = field::Compile(graph, out);
        REQUIRE(program.error.empty());
        REQUIRE(program.functions.size() == 2);
        const auto uniforms = field::UniformValues(program, graph, {});
        CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
    }
}

TEST_CASE("every space operation compiles to GLSL that matches the CPU's value and gradient",
          "[gl][field]")
{
    REQUIRE_GL();
    for (int index = 0; index <= static_cast<int>(model::SpaceOp::Polar); ++index)
    {
        const auto op = static_cast<model::SpaceOp>(index);
        INFO(model::SpaceOpName(op));
        model::Graph graph;
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string x = Add(graph, NodeType::Position), y = Add(graph, NodeType::Position);
        model::ParamsOf<model::PositionParams>(*graph.Find(y)).axis = model::Axis::Y;
        const std::string noise = Add(graph, NodeType::Noise);
        graph.Find(noise)->params = model::NoiseParams{.kind = model::NoiseKind::Gradient,
                                                       .threeD = true,
                                                       .scale = 0.7f,
                                                       .seed = 4.f};
        const std::string input =
            Add(graph, NodeType::FieldMath,
                {Add(graph, NodeType::FieldMath, {x, y}, FieldOp::Multiply), noise});

        const std::string space = model::AddNode(graph, NodeType::FieldSpace, 0.f, 0.f);
        auto params = model::FieldSpaceDefaults(op);
        params.x = 0.7f, params.y = 1.3f, params.z = op == model::SpaceOp::Rotate ? 25.f : 2.5f;
        params.amount = op == model::SpaceOp::Polar ? 3.f : 0.6f;
        params.mirror = 1.f;
        graph.Find(space)->params = params;
        model::Connect(graph, input, space, 0);
        if (op == model::SpaceOp::Offset)
        {
            model::Connect(graph, y, space, 1);
            model::Connect(graph, noise, space, 2);
        }
        model::FollowWires(graph);
        const auto program = field::Compile(graph, space);
        REQUIRE(program.error.empty());
        const auto uniforms = field::UniformValues(program, graph, {});
        CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
    }
}

TEST_CASE("every distance shape compiles to GLSL that matches the CPU's value and gradient",
          "[gl][field]")
{
    REQUIRE_GL();
    for (int index = 0; index <= static_cast<int>(model::DistanceShape::Plane); ++index)
    {
        auto params = model::FieldDistanceDefaults(static_cast<model::DistanceShape>(index));
        INFO(model::DistanceShapeName(params.shape));
        params.x = params.faceX = params.along = 0.3f;
        params.sizeX = 2.5f;
        params.sizeZ = 1.2f; // the picture's slice is just outside it
        params.rounding = 0.2f;

        model::Graph graph;
        const std::string node = model::AddNode(graph, NodeType::FieldDistance, 0.f, 0.f);
        graph.Find(node)->params = params;
        const auto program = field::Compile(graph, node);
        REQUIRE(program.error.empty());
        const auto uniforms = field::UniformValues(program, graph, {});
        CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
    }
}

TEST_CASE("every output of Cells compiles to GLSL that matches the CPU's value and gradient",
          "[gl][field]")
{
    REQUIRE_GL();
    model::Graph graph;
    const std::string cells = model::AddNode(graph, NodeType::Cells, 0.f, 0.f);
    for (int index = 0; index < 8; ++index)
    {
        const bool threeD = index >= 4;
        INFO((threeD ? "3D, output " : "2D, output ") << index % 4);
        graph.Find(cells)->params = model::CellsParams{threeD, 0.7f, 0.95f, 5.f};
        const auto program = field::Compile(graph, cells, index % 4);
        REQUIRE(program.error.empty());
        const auto uniforms = field::UniformValues(program, graph, {});
        CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
    }
}

TEST_CASE("an expression compiles to GLSL that matches the CPU's value and gradient", "[gl][field]")
{
    REQUIRE_GL();
    model::Graph graph;
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const std::string noise = Add(graph, NodeType::Noise);
    const std::string expression = model::AddNode(graph, NodeType::Expression, 0.f, 0.f);
    model::ParamsOf<model::ExpressionParams>(*graph.Find(expression)).formula =
        "sin(x * 3.5) * y + mix(x, z, 0.3) ^ 2 + atan2(y, 4 + x) - a / 3 + min(b, -x)";
    model::Connect(graph, noise, expression, 0);
    model::FollowWires(graph);
    const auto program = field::Compile(graph, expression);
    REQUIRE(program.error.empty());
    const auto uniforms = field::UniformValues(program, graph, {});
    CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
}

TEST_CASE("every maths function compiles to GLSL that matches the CPU's value and gradient",
          "[gl][field]")
{
    REQUIRE_GL();
    for (int index = static_cast<int>(FieldOp::Abs); index <= static_cast<int>(FieldOp::Length);
         ++index)
    {
        const auto op = static_cast<FieldOp>(index);
        INFO(model::FieldOpName(op));

        // Curved inputs: a = x y, b = y z + x x (z is 0.7), the third y. No pixel is on a jump.
        model::Graph graph;
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string x = Add(graph, NodeType::Position);
        const std::string y = Add(graph, NodeType::Position);
        const std::string z = Add(graph, NodeType::Position);
        model::ParamsOf<model::PositionParams>(*graph.Find(y)).axis = model::Axis::Y;
        model::ParamsOf<model::PositionParams>(*graph.Find(z)).axis = model::Axis::Z;
        const std::string a = Add(graph, NodeType::FieldMath, {x, y}, FieldOp::Multiply);
        const std::string xx = Add(graph, NodeType::FieldMath, {x, x}, FieldOp::Multiply);
        const std::string yz = Add(graph, NodeType::FieldMath, {y, z}, FieldOp::Multiply);
        const std::string b = Add(graph, NodeType::FieldMath, {yz, xx});
        const std::string out = Add(graph, NodeType::FieldMath, {a, b, y}, op);
        model::ParamsOf<model::FieldMathParams>(*graph.Find(out)).smoothness = 1.f;

        model::FollowWires(graph);
        const auto program = field::Compile(graph, out);
        REQUIRE(program.error.empty());
        const auto uniforms = field::UniformValues(program, graph, {});
        CheckMatchesCpu(program, uniforms, DrawOnGpu(program, uniforms));
    }
}
