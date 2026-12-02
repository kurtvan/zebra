// Field patches compiled to steps, written as GLSL, worked out on the CPU and bounded (FieldCompiler.hpp).
// Noise's maths lives in FieldNoise.cpp.

#include "field/FieldCompiler.hpp"

#include "field/FieldNoise.hpp"
#include "model/nodes/FieldMathNode.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>

namespace gv::field {

namespace {

using model::FieldOp;

/// Walks a field patch from its output upstream, each node once.
struct Compiler
{
    const model::Graph& graph;
    FieldProgram program{};
    std::map<std::string, int> done{};     //!< Node id -> its step.
    std::set<std::string> visiting{};      //!< On the walk now: meeting one again is a loop.

    auto Fail(std::string message) -> int
    {
        if (program.error.empty())
            program.error = std::move(message);
        return -1;
    }
    auto Push(Step step) -> int
    {
        program.steps.push_back(step);
        return static_cast<int>(program.steps.size()) - 1;
    }
    auto Uniform(const model::Node& node, const char* param) -> int
    {
        program.uniforms.push_back({node.id, param});
        return static_cast<int>(program.uniforms.size()) - 1;
    }

    /// `node`'s maths after its inputs': its step, or -1 on an error.
    auto Maths(const model::Node& node) -> int
    {
        const auto& params = model::ParamsOf<model::FieldMathParams>(node);
        static constexpr const char* kNumbers[] = {"a", "b", "by"};
        Step step{.op = static_cast<Op>(static_cast<int>(params.op) + static_cast<int>(Op::Add))};
        for (int i = 0; i < model::FieldInputCount(params.op); ++i)
        {
            const model::Wire* wire = graph.WireInto(node.id, i);
            step.in[static_cast<size_t>(i)] = wire != nullptr ? Visit(wire->fromNode) : Push({.op = Op::Uniform, .uniform = Uniform(node, kNumbers[i])});
            if (step.in[static_cast<size_t>(i)] < 0)
                return -1;
        }
        static constexpr const char* kRange[] = {"low", "high", "toLow", "toHigh"};
        const int settings = params.op == FieldOp::Remap ? 4 : params.op == FieldOp::Clamp || params.op == FieldOp::Smoothstep ? 2 : 0;
        for (int i = 0; i < settings; ++i)
        {
            const int uniform = Uniform(node, kRange[i]);
            if (i == 0)
                step.uniform = uniform;
        }
        return Push(step);
    }

    auto Noise(const model::Node& node, const model::NoiseParams& params) -> int
    {
        program.dims = params.threeD ? 3 : program.dims;
        const Step step{.op = Op::Noise, .uniform = Uniform(node, "scale"), .kind = static_cast<int>(params.kind), .dims = params.threeD ? 3 : 2};
        Uniform(node, "seed");
        return Push(step);
    }

    auto Visit(const std::string& id) -> int
    {
        if (const auto it = done.find(id); it != done.end())
            return it->second;
        const model::Node* node = graph.Find(id);
        if (node == nullptr)
            return Fail("A field comes from a node that isn't there.");
        if (!visiting.insert(id).second)
            return Fail(model::Label(*node) + ": its field goes round in a loop.");
        int step = -1;
        if (const auto* position = std::get_if<model::PositionParams>(&node->params))
        {
            program.dims = position->axis == model::Axis::Z ? 3 : program.dims;
            step = Push({.op = Op::Position, .axis = static_cast<int>(position->axis)});
        }
        else if (std::holds_alternative<model::ConstantParams>(node->params))
            step = Push({.op = Op::Uniform, .uniform = Uniform(*node, "value")});
        else if (std::holds_alternative<model::FieldMathParams>(node->params))
            step = Maths(*node);
        else if (const auto* noise = std::get_if<model::NoiseParams>(&node->params))
            step = Noise(*node, *noise);
        else
            return Fail(model::Label(*node) + " doesn't give a field.");
        visiting.erase(id);
        if (step >= 0)
            done[id] = step;
        return step;
    }
};

constexpr double kUnbounded = std::numeric_limits<double>::infinity();

auto Times(const Dual& d, double k) -> Dual
{
    return {d.value * k, {d.gradient[0] * k, d.gradient[1] * k, d.gradient[2] * k}};
}
auto Plus(const Dual& a, const Dual& b, double sign = 1.0) -> Dual
{
    return {a.value + sign * b.value, {a.gradient[0] + sign * b.gradient[0], a.gradient[1] + sign * b.gradient[1], a.gradient[2] + sign * b.gradient[2]}};
}

/// Every step's value and gradient at `p`: what the GLSL works out (the prelude's functions, line by line).
auto EvaluateSteps(const FieldProgram& program, std::span<const float> uniforms, std::array<double, 3> p) -> std::vector<Dual>
{
    std::vector<Dual> v;
    v.reserve(program.steps.size());
    const auto u = [&](int index) {
        return index >= 0 && static_cast<size_t>(index) < uniforms.size() ? static_cast<double>(uniforms[static_cast<size_t>(index)]) : 0.0;
    };
    for (const Step& step : program.steps)
    {
        const auto in = [&](int i) { return v[static_cast<size_t>(step.in[static_cast<size_t>(i)])]; };
        Dual d;
        switch (step.op)
        {
            case Op::Position:
                d.value = p[static_cast<size_t>(step.axis)];
                d.gradient[static_cast<size_t>(step.axis)] = 1.0;
                break;
            case Op::Uniform: d.value = u(step.uniform); break;
            case Op::Add: d = Plus(in(0), in(1)); break;
            case Op::Subtract: d = Plus(in(0), in(1), -1.0); break;
            case Op::Multiply: d = Plus(Times(in(0), in(1).value), Times(in(1), in(0).value)); d.value = in(0).value * in(1).value; break;
            case Op::Mix:
            {
                // a + (b - a) t, so its gradient is a' + (b' - a') t + (b - a) t'.
                const Dual ba = Plus(in(1), in(0), -1.0);
                d = Plus(Plus(in(0), Times(ba, in(2).value)), Times(in(2), ba.value));
                d.value = in(0).value + ba.value * in(2).value;
                break;
            }
            case Op::Remap:
            {
                const double low = u(step.uniform), high = u(step.uniform + 1), toLow = u(step.uniform + 2), toHigh = u(step.uniform + 3);
                const double k = high == low ? 0.0 : (toHigh - toLow) / (high - low);
                d = Times(in(0), k);
                d.value = toLow + (in(0).value - low) * k;
                break;
            }
            case Op::Clamp:
            {
                const double low = u(step.uniform), high = u(step.uniform + 1), x = in(0).value;
                d = x > low && x < high ? in(0) : Dual{};
                d.value = std::min(std::max(x, low), high);
                break;
            }
            case Op::Smoothstep:
            {
                const double low = u(step.uniform), high = u(step.uniform + 1), x = in(0).value;
                if (high == low)
                {
                    d.value = x < low ? 0.0 : 1.0;
                    break;
                }
                const double t = std::clamp((x - low) / (high - low), 0.0, 1.0);
                d = Times(in(0), 6.0 * t * (1.0 - t) / (high - low));
                d.value = t * t * (3.0 - 2.0 * t);
                break;
            }
            case Op::Noise: d = NoiseAt(step.kind, step.dims, u(step.uniform), u(step.uniform + 1), p); break;
        }
        v.push_back(d);
    }
    return v;
}

} // namespace

auto Compile(const model::Graph& graph, const std::string& output) -> FieldProgram
{
    Compiler compiler{graph};
    if (compiler.Visit(output) < 0)
        return {.dims = 2, .error = compiler.program.error};
    return std::move(compiler.program);
}

namespace {

/// The prelude's start: its guard, and the arithmetic steps' helpers.
auto ArithmeticGlsl() -> const char*
{
    // Dual numbers: vec4(value, d/dx, d/dy, d/dz). Add and subtract are vec4's own.
    return R"(#ifndef GV_FIELD_PRELUDE
#define GV_FIELD_PRELUDE
vec4 gvFieldMul(vec4 a, vec4 b)
{
    return vec4(a.x * b.x, a.x * b.yzw + b.x * a.yzw);
}
vec4 gvFieldMix(vec4 a, vec4 b, vec4 t)
{
    return a + (b - a) * t.x + (b.x - a.x) * vec4(0.0, t.yzw);
}
vec4 gvFieldRemap(vec4 x, float low, float high, float toLow, float toHigh)
{
    float k = high == low ? 0.0 : (toHigh - toLow) / (high - low);
    return vec4(toLow + (x.x - low) * k, x.yzw * k);
}
vec4 gvFieldClamp(vec4 x, float low, float high)
{
    return vec4(min(max(x.x, low), high), x.x > low && x.x < high ? x.yzw : vec3(0.0));
}
vec4 gvFieldSmoothstep(vec4 x, float low, float high)
{
    if (high == low)
        return vec4(x.x < low ? 0.0 : 1.0, vec3(0.0));
    float t = clamp((x.x - low) / (high - low), 0.0, 1.0);
    return vec4(t * t * (3.0 - 2.0 * t), x.yzw * (6.0 * t * (1.0 - t) / (high - low)));
}
)";
}

} // namespace

auto Prelude() -> const char*
{
    static const std::string prelude = std::string(ArithmeticGlsl()) + NoiseGlsl() + "#endif\n";
    return prelude.c_str();
}

auto FunctionGlsl(const FieldProgram& program, const std::string& name) -> std::string
{
    std::string glsl;
    const auto u = [&](int index) { return name + "_u[" + std::to_string(index) + "]"; };
    if (!program.uniforms.empty())
        glsl += "uniform float " + name + "_u[" + std::to_string(program.uniforms.size()) + "];\n";
    glsl += "vec4 " + name + "(vec3 p)\n{\n";
    for (size_t i = 0; i < program.steps.size(); ++i)
    {
        const Step& step = program.steps[i];
        const auto in = [&](int k) { return "v" + std::to_string(step.in[static_cast<size_t>(k)]); };
        const auto settings = [&](int count) {
            std::string list;
            for (int k = 0; k < count; ++k)
                list += ", " + u(step.uniform + k);
            return list + ")";
        };
        std::string expression;
        switch (step.op)
        {
            case Op::Position:
                expression = std::string("vec4(p.") + "xyz"[step.axis] + (step.axis == 0 ? ", 1.0, 0.0, 0.0)" : step.axis == 1 ? ", 0.0, 1.0, 0.0)" : ", 0.0, 0.0, 1.0)");
                break;
            case Op::Uniform: expression = "vec4(" + u(step.uniform) + ", 0.0, 0.0, 0.0)"; break;
            case Op::Add: expression = in(0) + " + " + in(1); break;
            case Op::Subtract: expression = in(0) + " - " + in(1); break;
            case Op::Multiply: expression = "gvFieldMul(" + in(0) + ", " + in(1) + ")"; break;
            case Op::Mix: expression = "gvFieldMix(" + in(0) + ", " + in(1) + ", " + in(2) + ")"; break;
            case Op::Remap: expression = "gvFieldRemap(" + in(0) + settings(4); break;
            case Op::Clamp: expression = "gvFieldClamp(" + in(0) + settings(2); break;
            case Op::Smoothstep: expression = "gvFieldSmoothstep(" + in(0) + settings(2); break;
            case Op::Noise:
                expression = "gvFieldNoise(p, " + std::to_string(step.kind) + ", " + std::to_string(step.dims) + settings(2);
                break;
        }
        glsl += "    vec4 v" + std::to_string(i) + " = " + expression + ";\n";
    }
    glsl += program.steps.empty() ? "    return vec4(0.0);\n}\n" : "    return v" + std::to_string(program.steps.size() - 1) + ";\n}\n";
    return glsl;
}

auto UniformValues(const FieldProgram& program, const model::Graph& graph, const model::SignalValues& signals) -> std::vector<float>
{
    std::map<std::string, model::Node> modulated;
    std::vector<float> values;
    for (const auto& source : program.uniforms)
    {
        float value = 0.0f;
        if (const model::Node* node = graph.Find(source.node))
        {
            auto it = modulated.try_emplace(source.node, model::ModulatedNode(graph, *node, signals)).first;
            if (const int param = model::ParamIndex(it->second, source.param); param >= 0)
            {
                const auto& def = model::ParamsFor(it->second)[static_cast<size_t>(param)];
                value = def.get(it->second, def);
            }
        }
        values.push_back(value);
    }
    return values;
}

auto Evaluate(const FieldProgram& program, std::span<const float> uniforms, std::array<double, 3> p) -> Dual
{
    const auto steps = EvaluateSteps(program, uniforms, p);
    return steps.empty() ? Dual{} : steps.back();
}

auto Bound(const FieldProgram& program, std::span<const float> uniforms) -> DistanceBound
{
    // A step whose bound is 0 is the same everywhere: its value at the origin is its value.
    const auto values = EvaluateSteps(program, uniforms, {0.0, 0.0, 0.0});
    std::vector<DistanceBound> b;
    for (size_t i = 0; i < program.steps.size(); ++i)
    {
        const Step& step = program.steps[i];
        const auto in = [&](int k) { return b[static_cast<size_t>(step.in[static_cast<size_t>(k)])]; };
        const auto value = [&](int k) { return values[static_cast<size_t>(step.in[static_cast<size_t>(k)])].value; };
        const auto u = [&](int k) { return static_cast<double>(uniforms[static_cast<size_t>(step.uniform + k)]); };
        DistanceBound d;
        switch (step.op)
        {
            case Op::Position: d = {1.0, true}; break;
            case Op::Uniform: break;
            case Op::Add:
            case Op::Subtract:
                // A distance moved by a constant is still one.
                d = {in(0).lipschitz + in(1).lipschitz, (in(0).exact && in(1).lipschitz == 0.0) || (in(1).exact && in(0).lipschitz == 0.0)};
                break;
            case Op::Multiply:
                if (in(0).lipschitz == 0.0 || in(1).lipschitz == 0.0)
                {
                    const int varying = in(0).lipschitz == 0.0 ? 1 : 0;
                    const double k = std::abs(value(1 - varying));
                    d = {k * in(varying).lipschitz, in(varying).exact && k == 1.0};
                }
                else
                    d.lipschitz = kUnbounded;
                break;
            case Op::Mix:
                if (in(2).lipschitz == 0.0)
                    d.lipschitz = std::abs(1.0 - value(2)) * in(0).lipschitz + std::abs(value(2)) * in(1).lipschitz;
                else if (in(0).lipschitz == 0.0 && in(1).lipschitz == 0.0)
                    d.lipschitz = std::abs(value(1) - value(0)) * in(2).lipschitz;
                else
                    d.lipschitz = kUnbounded;
                break;
            case Op::Remap:
            {
                const double k = u(1) == u(0) ? 0.0 : std::abs((u(3) - u(2)) / (u(1) - u(0)));
                d = {k * in(0).lipschitz, in(0).exact && k == 1.0};
                break;
            }
            case Op::Clamp: d.lipschitz = in(0).lipschitz; break;
            case Op::Smoothstep:
                d.lipschitz = in(0).lipschitz == 0.0 ? 0.0 : u(1) == u(0) ? kUnbounded : 1.5 / std::abs(u(1) - u(0)) * in(0).lipschitz;
                break;
            case Op::Noise: d.lipschitz = NoiseLipschitz(step.kind, step.dims, u(0)); break;
        }
        b.push_back(d);
    }
    return b.empty() ? DistanceBound{} : b.back();
}

} // namespace gv::field
