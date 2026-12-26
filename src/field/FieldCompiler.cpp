// Field patches compiled to steps, written as GLSL, worked out on the CPU and bounded
// (FieldCompiler.hpp). The maths nodes' operations live in FieldMaths.cpp, Noise's in
// FieldNoise.cpp, Cells' in FieldCells.cpp, the distance shapes' in FieldDistance.cpp and Octaves'
// loop in FieldOctaves.cpp.

#include "field/FieldCompiler.hpp"

#include "field/FieldCells.hpp"
#include "field/FieldDistance.hpp"
#include "field/FieldExpression.hpp"
#include "field/FieldMaths.hpp"
#include "field/FieldNoise.hpp"
#include "field/FieldOctaves.hpp"
#include "field/FieldSpace.hpp"
#include "model/Groups.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "model/nodes/FieldSpaceNode.hpp"

#include <cstdio>

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <utility>

namespace gv::field {

namespace {

/// The step a FieldMath node of `op` compiles to: Op lists the maths ops in FieldOp's order.
auto MathsStepOp(model::FieldOp op) -> Op
{
    return static_cast<Op>(static_cast<int>(op) + static_cast<int>(Op::Add));
}
static_assert(static_cast<int>(Op::Length) - static_cast<int>(Op::Add) ==
              static_cast<int>(model::FieldOp::Length));

/// Walks a field patch from its output upstream, each node once per function.
struct Compiler
{
    const model::Graph& graph;
    FieldProgram program{};
    std::vector<Step> steps{};             //!< The function being compiled now.
    int dims{2};                           //!< Its dims.
    std::map<std::string, int> done{}; //!< SignalKey -> its step in the function being compiled.
    std::set<std::string> visiting{};  //!< SignalKeys on the walk now: meeting one again is a loop.

    auto Fail(std::string message) -> int
    {
        if (program.error.empty())
            program.error = std::move(message);
        return -1;
    }
    auto Push(Step step) -> int
    {
        steps.push_back(step);
        return static_cast<int>(steps.size()) - 1;
    }
    auto Uniform(const model::Node& node, const char* param) -> int
    {
        program.uniforms.push_back({node.id, param});
        return static_cast<int>(program.uniforms.size()) - 1;
    }

    /// A maths node's field input `index`: the field wired into it, or else its number (param
    /// `number`) everywhere.
    auto MathsInput(const model::Node& node, int index, const char* number) -> int
    {
        const model::Wire* wire = graph.WireInto(node.id, index);

        if (wire != nullptr)
            return VisitWire(*wire);

        return Push({.op = Op::Uniform, .uniform = Uniform(node, number)});
    }

    /// `node`'s maths after its inputs': its step, or -1 on an error. Its params list its field
    /// inputs' numbers first, then its settings, which become uniforms in that order.
    auto Maths(const model::Node& node) -> int
    {
        const model::FieldOp op = model::ParamsOf<model::FieldMathParams>(node).op;
        const std::span<const model::ParamDef> numbers = model::ParamsFor(node);
        const auto fieldCount = static_cast<size_t>(model::FieldInputCount(op));

        if (numbers.size() < fieldCount)
            return Fail(model::Label(node) + ": it doesn't know this operation.");

        Step step{.op = MathsStepOp(op)};
        for (size_t i = 0; i < fieldCount; ++i)
        {
            step.in[i] = MathsInput(node, static_cast<int>(i), numbers[i].name);
            if (step.in[i] < 0)
                return -1;
        }

        const auto settings = numbers.subspan(fieldCount);
        step.settings = static_cast<int>(settings.size());
        step.uniform = static_cast<int>(program.uniforms.size());
        for (const model::ParamDef& setting : settings)
            Uniform(node, setting.name);

        return Push(step);
    }

    auto Noise(const model::Node& node, const model::NoiseParams& params) -> int
    {
        dims = params.threeD ? 3 : dims;
        const Step step{.op = Op::Noise, .uniform = Uniform(node, "scale"), .kind = static_cast<int>(params.kind), .dims = params.threeD ? 3 : 2};
        Uniform(node, "seed");
        return Push(step);
    }

    /// A distance shape: its params become uniforms, in order.
    auto Distance(const model::Node& node, const model::FieldDistanceParams& params) -> int
    {
        dims = 3;

        const std::span<const model::ParamDef> settings = model::ParamsFor(node);
        const Step step{.op = Op::Distance,
                        .uniform = static_cast<int>(program.uniforms.size()),
                        .settings = static_cast<int>(settings.size()),
                        .kind = static_cast<int>(params.shape)};
        for (const model::ParamDef& setting : settings)
            Uniform(node, setting.name);

        return Push(step);
    }

    /// A Cells node's output `output`, after the search for the nearest point, which its outputs
    /// share (kept in `done` as output -1, which isn't a real one).
    auto Cells(const model::Node& node, const model::CellsParams& params, int output) -> int
    {
        dims = params.threeD ? 3 : dims;

        Step step{.op = Op::CellSearch, .dims = params.threeD ? 3 : 2};
        const auto [search, isNew] = done.try_emplace(model::SignalKey(node.id, -1));
        if (isNew)
        {
            step.uniform = Uniform(node, "cellSize");
            Uniform(node, "jitter");
            Uniform(node, "seed");
            search->second = Push(step);
        }

        step.op = Op::Cells;
        step.uniform = steps[static_cast<size_t>(search->second)].uniform;
        step.in[0] = search->second;
        step.kind = output;
        return Push(step);
    }

    /// The patch ending at `wire`'s output as a function of its own, or -1 on an error. Its nodes are compiled
    /// afresh: the same node gives a different number at a moved position.
    auto CompileFunction(const model::Wire& wire) -> int
    {
        std::vector<Step> outerSteps = std::exchange(steps, {});
        std::map<std::string, int> outerDone = std::exchange(done, {});
        const int outerDims = std::exchange(dims, 2);
        const int last = VisitWire(wire);
        FieldFunction function{std::exchange(steps, std::move(outerSteps)), dims};
        done = std::move(outerDone);
        dims = std::max(outerDims, dims);
        if (last < 0)
            return -1;
        program.functions.push_back(std::move(function));
        return static_cast<int>(program.functions.size()) - 1;
    }

    auto Octaves(const model::Node& node) -> int
    {
        const model::Wire* wire = graph.WireInto(node.id, 0);
        if (wire == nullptr)
            return Fail(model::Label(node) + ": wire a field into it to layer.");
        const int function = CompileFunction(*wire);
        if (function < 0)
            return -1;
        const Step step{.op = Op::Octaves, .uniform = Uniform(node, "count"), .function = function};
        for (const char* setting : {"scaleStep", "gain", "first"})
            Uniform(node, setting);
        return Push(step);
    }

    /// A FieldSpace node: its input compiled as a function, called at the moved position. Offset's
    /// fields are inputs 1 to 3 (their numbers are its first three params, then its settings).
    auto Space(const model::Node& node, const model::FieldSpaceParams& params) -> int
    {
        const model::Wire* wire = graph.WireInto(node.id, 0);
        if (wire == nullptr)
            return Fail(model::Label(node) + ": wire a field into it to move.");

        const int function = CompileFunction(*wire);
        if (function < 0)
            return -1;

        Step step{.op = Op::Space, .kind = static_cast<int>(params.op), .function = function};
        const std::span<const model::ParamDef> numbers = model::ParamsFor(node);
        const size_t offsetCount = model::SpaceFieldInputCount(params.op) - 1;
        for (size_t i = 0; i < offsetCount; ++i)
        {
            step.in[i] = MathsInput(node, static_cast<int>(i) + 1, numbers[i].name);
            if (step.in[i] < 0)
                return -1;
        }

        step.settings = static_cast<int>(numbers.size() - offsetCount);
        step.uniform = static_cast<int>(program.uniforms.size());
        for (const model::ParamDef& setting : numbers.subspan(offsetCount))
            Uniform(node, setting.name);

        return Push(step);
    }

    /// An Expression variable's step: x, y, z the point, a, b, c the node's field inputs.
    auto ExpressionVariable(const model::Node& node, char name, std::map<char, int>& made) -> int
    {
        if (const auto it = made.find(name); it != made.end())
            return it->second;

        int step = -1;
        if (name >= 'x')
        {
            const int axis = name - 'x';
            dims = axis == 2 ? 3 : dims;
            step = Push({.op = Op::Position, .axis = axis});
        }
        else
        {
            const int input = name - 'a';
            step = MathsInput(node, input, model::ParamsFor(node)[static_cast<size_t>(input)].name);
        }
        made[name] = step;
        return step;
    }

    /// An Expression node: its formula's terms as the steps Field maths nodes would make.
    auto Expression(const model::Node& node, const model::ExpressionParams& params) -> int
    {
        const ParsedExpression parsed = ParseExpression(params.formula);
        if (!parsed.error.empty())
            return Fail(model::Label(node) + ": " + parsed.error + ".");

        std::map<char, int> variables;
        std::vector<int> stepOf;
        for (const ExpressionTerm& term : parsed.terms)
        {
            const int step = ExpressionTermStep(node, term, stepOf, variables);
            if (step < 0)
                return -1;
            stepOf.push_back(step);
        }
        return stepOf.back();
    }

    /// The step for one term, given the steps of the terms before it.
    auto ExpressionTermStep(const model::Node& node,
                            const ExpressionTerm& term,
                            const std::vector<int>& stepOf,
                            std::map<char, int>& variables) -> int
    {
        if (term.kind == ExpressionTerm::Kind::Number)
            return Push({.op = Op::Literal, .value = static_cast<float>(term.number)});

        if (term.kind == ExpressionTerm::Kind::Variable)
            return ExpressionVariable(node, term.variable, variables);

        Step step{.op = MathsStepOp(term.op)};
        for (int i = 0; i < model::FieldInputCount(term.op); ++i)
            step.in[static_cast<size_t>(i)] =
                stepOf[static_cast<size_t>(term.args[static_cast<size_t>(i)])];
        return Push(step);
    }

    /// The step of `node`'s output `output`, after its inputs': -1 on an error.
    auto StepOf(const model::Node& node, int output) -> int
    {
        if (const auto* position = std::get_if<model::PositionParams>(&node.params))
        {
            dims = position->axis == model::Axis::Z ? 3 : dims;
            return Push({.op = Op::Position, .axis = static_cast<int>(position->axis)});
        }
        if (std::holds_alternative<model::ConstantParams>(node.params))
            return Push({.op = Op::Uniform, .uniform = Uniform(node, "value")});
        if (std::holds_alternative<model::FieldMathParams>(node.params))
            return Maths(node);
        if (const auto* noise = std::get_if<model::NoiseParams>(&node.params))
            return Noise(node, *noise);
        if (const auto* cells = std::get_if<model::CellsParams>(&node.params))
            return Cells(node, *cells, output);
        if (const auto* distance = std::get_if<model::FieldDistanceParams>(&node.params))
            return Distance(node, *distance);
        if (std::holds_alternative<model::OctavesParams>(node.params))
            return Octaves(node);
        if (const auto* space = std::get_if<model::FieldSpaceParams>(&node.params))
            return Space(node, *space);
        if (const auto* expression = std::get_if<model::ExpressionParams>(&node.params))
            return Expression(node, *expression);
        return Fail(model::Label(node) + " doesn't give a field.");
    }

    /// The step of node `id`'s output `output`, compiled once per function: -1 on an error.
    auto Visit(const std::string& id, int output = 0) -> int
    {
        const std::string key = model::SignalKey(id, output);
        if (const auto it = done.find(key); it != done.end())
            return it->second;

        const model::Node* node = graph.Find(id);
        if (node == nullptr)
            return Fail("A field comes from a node that isn't there.");
        if (output > 0 && model::OutputKind(*node, output) != model::PortKind::Field)
            return Fail(model::Label(*node) + ": this output doesn't give a field.");
        if (!visiting.insert(key).second)
            return Fail(model::Label(*node) + ": its field goes round in a loop.");

        const int step = StepOf(*node, output);
        visiting.erase(key);
        if (step >= 0)
            done[key] = step;
        return step;
    }

    /// Visit of the output `wire` comes from.
    auto VisitWire(const model::Wire& wire) -> int
    {
        return Visit(wire.fromNode, wire.fromOutput);
    }
};

auto EvaluateSteps(const FieldProgram& program,
                   const std::vector<Step>& steps,
                   std::span<const float> uniforms,
                   std::array<double, 3> p) -> std::vector<Dual>;

auto UniformAt(std::span<const float> uniforms, int index) -> double
{
    return index >= 0 && static_cast<size_t>(index) < uniforms.size() ? static_cast<double>(uniforms[static_cast<size_t>(index)]) : 0.0;
}

auto OctaveSettingsAt(std::span<const float> uniforms, int first) -> OctaveSettings
{
    return {UniformAt(uniforms, first), UniformAt(uniforms, first + 1), UniformAt(uniforms, first + 2), UniformAt(uniforms, first + 3)};
}

/// The value and gradient of function `index` at `p`.
auto EvaluateFunction(const FieldProgram& program, int index, std::span<const float> uniforms, std::array<double, 3> p) -> Dual
{
    const auto values = EvaluateSteps(program, program.functions[static_cast<size_t>(index)].steps, uniforms, p);
    return values.empty() ? Dual{} : values.back();
}

/// An Octaves step at `p`: its function called at each octave's moved position.
auto EvaluateOctaves(const FieldProgram& program, const Step& step, std::span<const float> uniforms, std::array<double, 3> p) -> Dual
{
    const int dims = program.functions[static_cast<size_t>(step.function)].dims;
    return LayerOctaves(OctaveSettingsAt(uniforms, step.uniform), dims, p,
                        [&](std::array<double, 3> moved) { return EvaluateFunction(program, step.function, uniforms, moved); });
}

/// A Space step at `p`: its function called at the moved position, its gradient pulled back.
auto EvaluateSpace(const FieldProgram& program,
                   const Step& step,
                   const MathsArguments& arguments,
                   std::span<const float> uniforms,
                   std::array<double, 3> p) -> Dual
{
    const auto op = static_cast<model::SpaceOp>(step.kind);
    const auto fieldAt = [&](std::array<double, 3> moved) {
        return EvaluateFunction(program, step.function, uniforms, moved);
    };
    const SpaceArguments space{arguments.fields, arguments.settings};

    if (op == model::SpaceOp::Periodic)
        return PeriodicAt(space, p, fieldAt);

    const MovedSpace moved = MoveSpace(op, space, p);
    return PullBack(fieldAt(moved.position), moved.jacobian);
}

/// A Cells or CellSearch step's grid, its numbers from its uniforms.
auto CellGridOf(const Step& step, std::span<const float> uniforms) -> CellGrid
{
    return {.dims = step.dims,
            .size = UniformAt(uniforms, step.uniform),
            .jitter = UniformAt(uniforms, step.uniform + 1),
            .seed = UniformAt(uniforms, step.uniform + 2)};
}

/// A Distance step's shape, its numbers from its uniforms.
auto DistanceShapeOf(const Step& step, std::span<const float> uniforms) -> PlacedShape
{
    PlacedShape placed{.shape = static_cast<model::DistanceShape>(step.kind)};
    for (int k = 0; k < step.settings; ++k)
        placed.numbers.at(static_cast<size_t>(k)) = UniformAt(uniforms, step.uniform + k);
    return placed;
}

auto PositionAt(int axis, std::array<double, 3> p) -> Dual
{
    const auto index = static_cast<size_t>(axis);

    Dual position{p[index], {}};
    position.gradient[index] = 1.0;
    return position;
}

/// A maths step's fields (from the steps before it) and settings (from the uniforms).
auto MathsArgumentsOf(const Step& step,
                      const std::vector<Dual>& values,
                      std::span<const float> uniforms) -> MathsArguments
{
    MathsArguments arguments;
    for (size_t i = 0; i < step.in.size(); ++i)
    {
        const int input = step.in[i];
        arguments.fields[i] = input >= 0 ? values[static_cast<size_t>(input)] : Dual{};
    }

    const int settingCount = std::min(step.settings, static_cast<int>(arguments.settings.size()));
    for (int k = 0; k < settingCount; ++k)
        arguments.settings[static_cast<size_t>(k)] = UniformAt(uniforms, step.uniform + k);

    return arguments;
}

/// One step's value and gradient at `p`, given the steps before: what its line of GLSL gives.
auto EvaluateStep(const FieldProgram& program,
                  const Step& step,
                  const std::vector<Dual>& values,
                  std::span<const float> uniforms,
                  std::array<double, 3> p) -> Dual
{
    switch (step.op)
    {
        case Op::Position:
            return PositionAt(step.axis, p);
        case Op::Uniform:
            return {UniformAt(uniforms, step.uniform), {}};
        case Op::Literal:
            return {static_cast<double>(step.value), {}};
        case Op::Noise: {
            const double scale = UniformAt(uniforms, step.uniform);
            const double seed = UniformAt(uniforms, step.uniform + 1);
            return NoiseAt(step.kind, step.dims, scale, seed, p);
        }
        case Op::Distance:
            return DistanceAt(DistanceShapeOf(step, uniforms), p);
        case Op::CellSearch:
            return SearchCells(CellGridOf(step, uniforms), p);
        case Op::Cells:
            return CellsAt(static_cast<model::CellsOutput>(step.kind), CellGridOf(step, uniforms),
                           values[static_cast<size_t>(step.in[0])], p);
        case Op::Octaves:
            return EvaluateOctaves(program, step, uniforms, p);
        case Op::Space:
            return EvaluateSpace(program, step, MathsArgumentsOf(step, values, uniforms), uniforms,
                                 p);
        default:
            break;
    }
    return MathsAt(step.op, MathsArgumentsOf(step, values, uniforms));
}

/// Every step's value and gradient at `p`: what the GLSL works out, line by line.
auto EvaluateSteps(const FieldProgram& program,
                   const std::vector<Step>& steps,
                   std::span<const float> uniforms,
                   std::array<double, 3> p) -> std::vector<Dual>
{
    std::vector<Dual> values;
    values.reserve(steps.size());
    for (const Step& step : steps)
        values.push_back(EvaluateStep(program, step, values, uniforms, p));
    return values;
}

/// Compile for a graph with groups: the flat graph's field, from the inner output a group's pin stands for.
auto CompileThroughGroups(const model::Graph& graph, const std::string& node, int output)
    -> FieldProgram
{
    const model::FlatGraph flat = model::FlattenGroups(graph);
    const auto groupOutput = flat.outputs.find(model::SignalKey(node, output));
    const bool fromGroup = groupOutput != flat.outputs.end();

    const auto& [from, fromOutput] = fromGroup ? groupOutput->second : std::pair{node, output};
    return Compile(flat.graph, from, fromOutput);
}

} // namespace

auto Compile(const model::Graph& graph, const std::string& node, int output) -> FieldProgram
{
    if (model::HasGroups(graph))
        return CompileThroughGroups(graph, node, output);

    Compiler compiler{graph};
    if (compiler.Visit(node, output) < 0)
        return {.dims = 2, .error = compiler.program.error};
    compiler.program.steps = std::move(compiler.steps);
    compiler.program.dims = compiler.dims;
    return std::move(compiler.program);
}

auto Prelude() -> const char*
{
    static const std::string prelude =
        std::string("#ifndef GV_FIELD_PRELUDE\n#define GV_FIELD_PRELUDE\n") + MathsGlsl() +
        NoiseGlsl() + CellsGlsl() + DistanceGlsl() + MovedPositionGlsl() + SpaceGlsl() + "#endif\n";
    return prelude.c_str();
}

namespace {

auto UniformGlsl(const std::string& name, int index) -> std::string
{
    return name + "_u[" + std::to_string(index) + "]";
}

/// ", <name>_u[first], <name>_u[first + 1], ...": `count` uniforms, as arguments after the first.
auto MoreUniformsGlsl(const std::string& name, int first, int count) -> std::string
{
    std::string arguments;
    for (int k = 0; k < count; ++k)
        arguments += ", " + UniformGlsl(name, first + k);
    return arguments;
}

auto PositionGlsl(int axis) -> std::string
{
    static constexpr const char* kPositions[] = {
        "vec4(p.x, 1.0, 0.0, 0.0)",
        "vec4(p.y, 0.0, 1.0, 0.0)",
        "vec4(p.z, 0.0, 0.0, 1.0)",
    };
    return kPositions[static_cast<size_t>(axis)];
}

auto NoiseCallGlsl(const Step& step, const std::string& name) -> std::string
{
    const std::string kindAndDims = std::to_string(step.kind) + ", " + std::to_string(step.dims);
    return "gvFieldNoise(p, " + kindAndDims + MoreUniformsGlsl(name, step.uniform, 2) + ")";
}

/// "vec3(<size>, <jitter>, <seed>)": a Cells or CellSearch step's settings.
auto CellGridGlsl(const Step& step, const std::string& name) -> std::string
{
    const std::string jitterAndSeed = MoreUniformsGlsl(name, step.uniform + 1, 2);
    return "vec3(" + UniformGlsl(name, step.uniform) + jitterAndSeed + ")";
}

auto DistanceStepGlsl(const Step& step, const std::string& name) -> std::string
{
    std::array<std::string, 7> u;
    u.fill("0.0");
    for (int k = 0; k < step.settings; ++k)
        u.at(static_cast<size_t>(k)) = UniformGlsl(name, step.uniform + k);

    const std::string centre = "vec3(" + u[0] + ", " + u[1] + ", " + u[2] + ")";
    const std::string sizes = "vec4(" + u[3] + ", " + u[4] + ", " + u[5] + ", " + u[6] + ")";
    return DistanceHelper(static_cast<model::DistanceShape>(step.kind)) + "(p, " + centre + ", " +
           sizes + ")";
}

auto OctavesCallGlsl(const Step& step, const std::string& name) -> std::string
{
    const std::string function = name + "_octaves" + std::to_string(step.function);
    return function + "(p" + MoreUniformsGlsl(name, step.uniform, 4) + ")";
}

/// A Space step: its function's moved lookup, with its offset fields and its settings (padded to four).
auto SpaceCallGlsl(const Step& step, const std::string& name) -> std::string
{
    const std::string function = name + "_f" + std::to_string(step.function);

    std::array<std::string, 4> setting{"0.0", "0.0", "0.0", "0.0"};
    for (int k = 0; k < std::min(step.settings, 4); ++k)
        setting[static_cast<size_t>(k)] = UniformGlsl(name, step.uniform + k);

    const bool periodic = step.kind == static_cast<int>(model::SpaceOp::Periodic);
    if (periodic)
        return function + "_periodic(p, vec3(" + setting[0] + ", " + setting[1] + ", " +
               setting[2] + "))";

    std::string offsets;
    for (const int input : step.in)
        offsets += ", " + (input >= 0 ? "v" + std::to_string(input) : "vec4(0.0)");

    const std::string settings =
        setting[0] + ", " + setting[1] + ", " + setting[2] + ", " + setting[3];
    return function + "_space(p, " + std::to_string(step.kind) + offsets + ", vec4(" + settings +
           "))";
}

/// A maths step's helper, called with its inputs (v<k>) and its settings' uniforms.
auto MathsStepGlsl(const Step& step, const std::string& name) -> std::string
{
    std::vector<std::string> fields;
    for (const int input : step.in)
    {
        if (input >= 0)
            fields.push_back("v" + std::to_string(input));
    }

    std::vector<std::string> settings;
    for (int k = 0; k < step.settings; ++k)
        settings.push_back(UniformGlsl(name, step.uniform + k));

    return MathsCallGlsl(step.op, fields, settings);
}

/// A number as GLSL spells it: always with a point or exponent, so it's a float.
auto LiteralGlsl(float value) -> std::string
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(value));

    std::string glsl = text;
    const bool looksWhole = glsl.find_first_of(".e") == std::string::npos;
    return looksWhole ? glsl + ".0" : glsl;
}

/// The GLSL expression for one step, whose uniforms are `<name>_u`.
auto StepGlsl(const Step& step, const std::string& name) -> std::string
{
    switch (step.op)
    {
        case Op::Position:
            return PositionGlsl(step.axis);
        case Op::Uniform:
            return "vec4(" + UniformGlsl(name, step.uniform) + ", 0.0, 0.0, 0.0)";
        case Op::Literal:
            return "vec4(" + LiteralGlsl(step.value) + ", 0.0, 0.0, 0.0)";
        case Op::Noise:
            return NoiseCallGlsl(step, name);
        case Op::Distance:
            return DistanceStepGlsl(step, name);
        case Op::CellSearch:
            return CellSearchCall(step.dims, CellGridGlsl(step, name));
        case Op::Cells:
            return CellsCall(static_cast<model::CellsOutput>(step.kind), step.dims,
                             "v" + std::to_string(step.in[0]), CellGridGlsl(step, name));
        case Op::Octaves:
            return OctavesCallGlsl(step, name);
        case Op::Space:
            return SpaceCallGlsl(step, name);
        default:
            break;
    }
    return MathsStepGlsl(step, name);
}

/// `vec4 <function>(vec3 p)` working out `steps`, whose uniforms are `<name>_u` and whose callees
/// are `<name>_octaves<k>`.
auto BodyGlsl(const std::vector<Step>& steps, const std::string& function, const std::string& name)
    -> std::string
{
    std::string glsl = "vec4 " + function + "(vec3 p)\n{\n";
    for (size_t i = 0; i < steps.size(); ++i)
        glsl += "    vec4 v" + std::to_string(i) + " = " + StepGlsl(steps[i], name) + ";\n";

    const std::string result = steps.empty() ? "vec4(0.0)" : "v" + std::to_string(steps.size() - 1);
    return glsl + "    return " + result + ";\n}\n";
}

/// Whether a step of `op` anywhere in the program calls function `index`.
auto IsCalledBy(const FieldProgram& program, int index, Op op) -> bool
{
    const auto calls = [&](const Step& step) { return step.op == op && step.function == index; };
    const auto anyCalls = [&](const std::vector<Step>& steps) {
        return std::ranges::any_of(steps, calls);
    };

    const bool inFunctions = std::ranges::any_of(
        program.functions, [&](const FieldFunction& function) { return anyCalls(function.steps); });
    return anyCalls(program.steps) || inFunctions;
}

/// What each kind of caller of function `index` needs: Octaves its loop, Space its moved lookups.
auto CallersGlsl(const FieldProgram& program, int index, const std::string& name) -> std::string
{
    const std::string function = name + "_f" + std::to_string(index);

    std::string glsl;
    if (IsCalledBy(program, index, Op::Octaves))
    {
        const std::string octaves = name + "_octaves" + std::to_string(index);
        glsl += OctavesGlsl(octaves, function, program.functions[static_cast<size_t>(index)].dims);
    }
    if (IsCalledBy(program, index, Op::Space))
        glsl += SpaceFunctionsGlsl(function, function);

    return glsl;
}

} // namespace

auto FunctionGlsl(const FieldProgram& program, const std::string& name) -> std::string
{
    std::string glsl;
    if (!program.uniforms.empty())
        glsl += "uniform float " + name + "_u[" + std::to_string(program.uniforms.size()) + "];\n";
    for (size_t k = 0; k < program.functions.size(); ++k)
    {
        const std::string function = name + "_f" + std::to_string(k);
        glsl += BodyGlsl(program.functions[k].steps, function, name);
        glsl += CallersGlsl(program, static_cast<int>(k), name);
    }
    return glsl + BodyGlsl(program.steps, name, name);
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
    const auto values = EvaluateSteps(program, program.steps, uniforms, p);
    return values.empty() ? Dual{} : values.back();
}

namespace {

auto BoundOfSteps(const FieldProgram& program,
                  const std::vector<Step>& steps,
                  std::span<const float> uniforms) -> DistanceBound;

/// An Octaves step's bound: its copies' bounds added up.
auto OctavesBound(const FieldProgram& program, const Step& step, std::span<const float> uniforms)
    -> DistanceBound
{
    const auto& function = program.functions[static_cast<size_t>(step.function)];
    const double input = BoundOfSteps(program, function.steps, uniforms).lipschitz;
    return {OctavesLipschitz(OctaveSettingsAt(uniforms, step.uniform), input)};
}

/// A Space step's bound: its function's, as the move stretches it.
auto SpaceBound(const FieldProgram& program,
                const Step& step,
                const std::vector<DistanceBound>& bounds,
                const std::vector<Dual>& values,
                std::span<const float> uniforms) -> DistanceBound
{
    const auto& function = program.functions[static_cast<size_t>(step.function)];
    const double input = BoundOfSteps(program, function.steps, uniforms).lipschitz;

    std::array<double, 3> offsets{};
    for (size_t i = 0; i < step.in.size(); ++i)
        offsets[i] = step.in[i] >= 0 ? bounds[static_cast<size_t>(step.in[i])].lipschitz : 0.0;

    const auto op = static_cast<model::SpaceOp>(step.kind);
    return {SpaceLipschitz(op, input, offsets, MathsArgumentsOf(step, values, uniforms).settings)};
}

/// A maths step's inputs' bounds and values (from the steps before it), and its settings.
auto MathsBoundArgumentsOf(const Step& step,
                           const std::vector<DistanceBound>& bounds,
                           const std::vector<Dual>& values,
                           std::span<const float> uniforms) -> MathsBoundArguments
{
    const MathsArguments atOrigin = MathsArgumentsOf(step, values, uniforms);

    MathsBoundArguments arguments{.settings = atOrigin.settings};
    for (size_t i = 0; i < step.in.size(); ++i)
    {
        const int input = step.in[i];
        arguments.bounds[i] = input >= 0 ? bounds[static_cast<size_t>(input)] : DistanceBound{};
        arguments.constants[i] = atOrigin.fields[i].value;
    }
    return arguments;
}

/// One step's bound, given the steps before it (their bounds, and their values at the origin).
auto BoundOfStep(const FieldProgram& program,
                 const Step& step,
                 const std::vector<DistanceBound>& bounds,
                 const std::vector<Dual>& values,
                 std::span<const float> uniforms) -> DistanceBound
{
    switch (step.op)
    {
        case Op::Position:
            return {1.0, true};
        case Op::Uniform:
        case Op::Literal:
        case Op::CellSearch: // not a field: its Cells steps have their own bounds
            return {};
        case Op::Noise: {
            const double scale = UniformAt(uniforms, step.uniform);
            return {NoiseLipschitz(step.kind, step.dims, scale)};
        }
        case Op::Distance:
            return {1.0, true};
        case Op::Cells:
            return CellsJump(static_cast<model::CellsOutput>(step.kind))
                       ? DistanceBound{std::numeric_limits<double>::infinity()}
                       : DistanceBound{1.0, true};
        case Op::Octaves:
            return OctavesBound(program, step, uniforms);
        case Op::Space:
            return SpaceBound(program, step, bounds, values, uniforms);
        default:
            break;
    }
    return MathsBound(step.op, MathsBoundArgumentsOf(step, bounds, values, uniforms));
}

/// The bound of the last of `steps` (the program's, or one of its functions').
auto BoundOfSteps(const FieldProgram& program,
                  const std::vector<Step>& steps,
                  std::span<const float> uniforms) -> DistanceBound
{
    // A step whose bound is 0 is the same everywhere: its value at the origin is its value.
    const auto values = EvaluateSteps(program, steps, uniforms, {0.0, 0.0, 0.0});

    std::vector<DistanceBound> bounds;
    for (const Step& step : steps)
        bounds.push_back(BoundOfStep(program, step, bounds, values, uniforms));

    return bounds.empty() ? DistanceBound{} : bounds.back();
}

} // namespace

auto Bound(const FieldProgram& program, std::span<const float> uniforms) -> DistanceBound
{
    return BoundOfSteps(program, program.steps, uniforms);
}

} // namespace gv::field
