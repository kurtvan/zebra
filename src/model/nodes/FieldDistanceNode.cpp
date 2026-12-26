// The distance shape node: one node type, FieldDistance, that gives how far every point is from a
// shape's surface (Sphere to Plane), its params and its saving. The maths is compiled to a shader
// in field/FieldDistance.cpp, not worked out here.

#include "model/nodes/FieldDistanceNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <span>

namespace gv::model {

namespace {

constexpr const char* kShapeNames[] = {
    "Sphere distance",
    "Box distance",
    "Cylinder distance",
    "Plane distance",
};
constexpr const char* kShapeJson[] = {"sphere", "box", "cylinder", "plane"};
static_assert(std::size(kShapeNames) == static_cast<size_t>(DistanceShape::Plane) + 1);
static_assert(std::size(kShapeJson) == std::size(kShapeNames));

using Params = FieldDistanceParams;

template<float Params::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<Params>(node).*Member; };
template<float Params::* Member>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<Params>(node).*Member = value; };

/// How far a kind of setting goes, and what undoing it is called.
struct Range {
    float low;
    float high;
    bool logarithmic;
    const char* undo;
};
constexpr Range kPlace{-10.0f, 10.0f, false, "Change Shape Centre"};
constexpr Range kSize{0.01f, 100.0f, true, "Change Shape Size"}; // as the 3D objects'
constexpr Range kRounding{0.0f, 10.0f, true, "Change Box Rounding"};
constexpr Range kFacing{-1.0f, 1.0f, false, "Change Plane Facing"};
constexpr Range kAlong{-10.0f, 10.0f, false, "Change Plane Position"};

template<float Params::* Member>
constexpr auto Setting(const Range& range,
                       const char* name,
                       const char* label,
                       const char* format,
                       const char* tooltip) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = range.low,
            .high = range.high,
            .get = Get<Member>,
            .set = Set<Member>,
            .format = format,
            .logarithmic = range.logarithmic,
            .tooltip = tooltip,
            .undo = range.undo};
}

// Each shape's params: three for where it is, then its sizes, in the order PlacedShape holds them
// (field/FieldDistance.hpp). The compiler makes them uniforms, in order. None is named x, y or z: in
// a show file those are the node's place on the canvas.
// clang-format off: a table.
constexpr ParamDef kCentreX = Setting<&Params::x>(kPlace, "centreX", "Centre x", "x %.2f",
    "Moves the shape right, or left below 0.");
constexpr ParamDef kCentreY = Setting<&Params::y>(kPlace, "centreY", "Centre y", "y %.2f",
    "Moves the shape up, or down below 0.");
constexpr ParamDef kCentreZ = Setting<&Params::z>(kPlace, "centreZ", "Centre z", "z %.2f",
    "Moves the shape nearer, or away below 0.");
constexpr ParamDef kSphere[] = {
    kCentreX, kCentreY, kCentreZ,
    Setting<&Params::radius>(kSize, "radius", "Radius", "radius %.2f", "How big the ball is."),
};
constexpr ParamDef kBox[] = {
    kCentreX, kCentreY, kCentreZ,
    Setting<&Params::sizeX>(kSize, "sizeX", "Width", "width %.2f", "How wide the box is."),
    Setting<&Params::sizeY>(kSize, "sizeY", "Height", "height %.2f", "How tall the box is."),
    Setting<&Params::sizeZ>(kSize, "sizeZ", "Depth", "depth %.2f", "How deep the box is."),
    Setting<&Params::rounding>(kRounding, "rounding", "Rounding", "rounding %.2f",
        "Rounds the edges. The box stays the same size, so half its shortest side is the most."),
};
constexpr ParamDef kCylinder[] = {
    kCentreX, kCentreY, kCentreZ,
    Setting<&Params::radius>(kSize, "radius", "Radius", "radius %.2f", "How thick it is."),
    Setting<&Params::sizeY>(kSize, "sizeY", "Height", "height %.2f", "How tall it is."),
};
constexpr ParamDef kPlane[] = {
    Setting<&Params::faceX>(kFacing, "faceX", "Facing x", "facing x %.2f",
        "Turns the flat side to the right, or to the left below 0."),
    Setting<&Params::faceY>(kFacing, "faceY", "Facing y", "facing y %.2f",
        "Turns the flat side up, or down below 0."),
    Setting<&Params::faceZ>(kFacing, "faceZ", "Facing z", "facing z %.2f",
        "Turns the flat side towards you, or away below 0."),
    Setting<&Params::along>(kAlong, "along", "Position", "at %.2f",
        "Moves the plane the way it faces. Facing up, this is its height."),
};
// clang-format on

auto ParamsOfShape(const Node& node) -> std::span<const ParamDef>
{
    static constexpr std::span<const ParamDef> kParams[] = {kSphere, kBox, kCylinder, kPlane};
    static_assert(std::size(kParams) == std::size(kShapeNames));

    const auto* params = std::get_if<Params>(&node.params);
    if (params == nullptr)
        return {};

    return kParams[static_cast<size_t>(params->shape)];
}

} // namespace

auto DistanceShapeName(DistanceShape shape) -> const char*
{
    return kShapeNames[static_cast<size_t>(shape)];
}

auto FieldDistanceDefaults(DistanceShape shape) -> FieldDistanceParams
{
    FieldDistanceParams params;
    params.shape = shape;

    if (shape == DistanceShape::Cylinder)
        params.radius = 0.5f;

    return params;
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

auto LabelOfShape(const Node& node) -> std::string
{
    const auto* params = std::get_if<FieldDistanceParams>(&node.params);
    return params != nullptr ? DistanceShapeName(params->shape) : "Distance shape";
}

void CheckRanges(const Node& node, std::vector<GraphError>& errors)
{
    CheckParamRanges(ParamsOfShape(node), node, errors);
}

void WriteShapeAndParams(const Node& node, nlohmann::json& object)
{
    const DistanceShape shape = ParamsOf<FieldDistanceParams>(node).shape;

    object["shape"] = kShapeJson[static_cast<size_t>(shape)];
    WriteParams(ParamsOfShape(node), node, object);
}

/// The shape a show file names, if it's one this version knows.
auto ShapeNamed(const std::string& name) -> std::optional<DistanceShape>
{
    const auto* found = std::ranges::find(kShapeJson, name);

    if (found == std::end(kShapeJson))
        return std::nullopt;

    return static_cast<DistanceShape>(found - std::begin(kShapeJson));
}

void ReadShapeAndParams(const nlohmann::json& object,
                        Node& node,
                        const std::string& path,
                        std::vector<Issue>& issues)
{
    std::string name = kShapeJson[0];
    ReadField(object, "shape", name, path, issues);

    const std::optional<DistanceShape> shape = ShapeNamed(name);
    if (!shape)
    {
        const char* expected = "(expected sphere, box, cylinder or plane)";
        issues.push_back(JsonError(path + "/shape", "unknown shape \"" + name + "\" " + expected));
    }

    node.params = FieldDistanceDefaults(shape.value_or(DistanceShape::Sphere));
    ReadParams(ParamsOfShape(node), object, node, path, issues);
}

constexpr const char* kDistanceOutputHelp[] = {
    "How far each point is from the surface, below 0 inside. Wire it into Field shape.",
};

constexpr NodeHelp kHelpByShape[] = {
    {.what = "How far every point is from a ball.",
     .next = "Wire it into Field shape, or join it to another shape with Smooth min to melt them "
             "together.",
     .outputs = kDistanceOutputHelp},
    {.what = "How far every point is from a box.",
     .next = "Wire it into Repeat, turn on Mirror, then wire that into Field shape for endless "
             "boxes.",
     .outputs = kDistanceOutputHelp},
    {.what = "How far every point is from a standing cylinder.",
     .next = "Wire it into Rotate to lay it down. Max keeps only where two shapes overlap.",
     .outputs = kDistanceOutputHelp},
    {.what = "How far every point is from an endless flat surface, solid behind it.",
     .next = "Join it to a shape with Min for a floor, or with Max to slice the shape.",
     .outputs = kDistanceOutputHelp},
};

} // namespace

/// How far every point is from a shape's surface, negative inside it: a field that a Field shape
/// makes solid, and that Min, Max and Smooth min join to others.
auto FieldDistanceDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldDistance;
    def.jsonName = "fieldDistance";
    def.idPrefix = "distance";
    def.displayName = "Distance shape";
    def.helpFor = [](const Node& node) {
        return kHelpByShape[static_cast<size_t>(ParamsOf<FieldDistanceParams>(node).shape)];
    };
    def.defaults = FieldDistanceParams{};

    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.paramsFor = ParamsOfShape;
    def.label = LabelOfShape;

    def.checkParams = CheckRanges;
    def.write = WriteShapeAndParams;
    def.read = ReadShapeAndParams;
    return def;
}

} // namespace gv::model::nodes
