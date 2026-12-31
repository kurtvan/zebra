// The Draw field node's model side: a field in, a picture out, through a window and a colour ramp.
// The engine draws it as a picture source (engine/RenderPlan's FieldStep, engine/FieldPicture); its canvas UI
// is app/nodes/DrawFieldNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <array>
#include <iterator>

namespace gv::model::nodes {

namespace {

template <float DrawFieldParams::*Member>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<DrawFieldParams>(node).*Member; };
template <float DrawFieldParams::*Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<DrawFieldParams>(node).*Member = value; };

constexpr ParamDef kParams[] = {
    {.name = "scale", .label = "Scale", .low = 0.1f, .high = 10.0f, .get = Get<&DrawFieldParams::scale>, .set = Set<&DrawFieldParams::scale>,
     .format = "scale %.2f", .logarithmic = true, .tooltip = "How big the field is drawn. 2 is "
                                                             "twice as big. At 1 the picture "
                                                             "goes from -1 at the bottom to 1 "
                                                             "at the top.",
     .undo = "Change Draw Field Scale"},
    {.name = "offsetX", .label = "Offset x", .low = -10.0f, .high = 10.0f, .get = Get<&DrawFieldParams::offsetX>,
     .set = Set<&DrawFieldParams::offsetX>, .format = "x %.2f", .tooltip = "Looks at a part of the field "
                                                                           "further left (below 0) or "
                                                                           "right.",
     .undo = "Change Draw Field Offset"},
    {.name = "offsetY", .label = "Offset y", .low = -10.0f, .high = 10.0f, .get = Get<&DrawFieldParams::offsetY>,
     .set = Set<&DrawFieldParams::offsetY>, .format = "y %.2f", .tooltip = "Looks at a part of the field "
                                                                           "further down (below 0) or up.",
     .undo = "Change Draw Field Offset"},
    {.name = "depth", .label = "Depth", .low = -10.0f, .high = 10.0f, .get = Get<&DrawFieldParams::depth>, .set = Set<&DrawFieldParams::depth>,
     .format = "depth %.2f", .tooltip = "Which slice of a 3D field you see. A 2D field looks "
                                        "the same at every depth.",
     .undo = "Change Draw Field Depth"},
    {.name = "low", .label = "Low", .low = -10.0f, .high = 10.0f, .get = Get<&DrawFieldParams::low>, .set = Set<&DrawFieldParams::low>,
     .format = "low %.2f", .tooltip = "Points with this number or less get the first colour.", .undo = "Change Draw Field Range"},
    {.name = "high", .label = "High", .low = -10.0f, .high = 10.0f, .get = Get<&DrawFieldParams::high>, .set = Set<&DrawFieldParams::high>,
     .format = "high %.2f", .tooltip = "Points with this number or more get the last colour.", .undo = "Change Draw Field Range"},
};

auto StopAt(const Node& node, int index) -> const ColourStop&
{
    return ParamsOf<DrawFieldParams>(node).stops[static_cast<size_t>(index)];
}

constexpr ColourListDef kRamp{
    .name = "ramp",
    .label = "Colour",
    .tooltip = "One of the colours it draws with. Between two of them they blend.",
    .undo = "Change Ramp Colour",
    .count =
        [](const Node& node) {
            return static_cast<int>(ParamsOf<DrawFieldParams>(node).stops.size());
        },
    .get = [](const Node& node, int index) -> Rgb {
        const ColourStop& stop = StopAt(node, index);
        return {stop.red, stop.green, stop.blue};
    },
    .set =
        [](Node& node, int index, const Rgb& colour) {
            ColourStop& stop = ParamsOf<DrawFieldParams>(node).stops[static_cast<size_t>(index)];
            stop = {stop.at, colour.red, colour.green, colour.blue};
        },
};

constexpr const char* kResolutionNames[] = {"full", "half", "quarter"}; // by IsfResolution

/// Records why the ramp can't be drawn: too few or too many colours, or a number out of 0..1.
void CheckStops(const Node& node, std::vector<GraphError>& errors)
{
    const auto& stops = ParamsOf<DrawFieldParams>(node).stops;
    if (stops.size() < 2 || stops.size() > static_cast<size_t>(kMaxColourStops))
        errors.push_back({node.id, Label(node) + ": its colour ramp has 2 to 8 colours."});
    const auto outside = [](float value) { return !(value >= 0.0f && value <= 1.0f); };
    if (std::ranges::any_of(stops, [&](const ColourStop& stop) { return outside(stop.at) || outside(stop.red) || outside(stop.green) || outside(stop.blue); }))
        errors.push_back({node.id, Label(node) + ": its colour ramp's places and colours are between 0 and 1."});
}

auto StopsJson(const std::vector<ColourStop>& stops) -> nlohmann::json
{
    auto list = nlohmann::json::array();
    for (const ColourStop& stop : stops)
        list.push_back({stop.at, stop.red, stop.green, stop.blue});
    return list;
}

/// The ramp's colours from "stops": [[at, red, green, blue], ...]. Missing or wrong: the ramp stays as it was.
void ReadStops(const nlohmann::json& object, std::vector<ColourStop>& stops, const std::string& path, std::vector<Issue>& issues)
{
    std::vector<std::array<float, 4>> read;
    for (const ColourStop& stop : stops)
        read.push_back({stop.at, stop.red, stop.green, stop.blue});
    ReadField(object, "stops", read, path, issues);
    stops.clear();
    for (const auto& [at, red, green, blue] : read)
        stops.push_back({at, red, green, blue});
}

void ReadResolution(const nlohmann::json& object, IsfResolution& resolution, const std::string& path, std::vector<Issue>& issues)
{
    std::string name = kResolutionNames[static_cast<size_t>(resolution)];
    ReadField(object, "resolution", name, path, issues);
    if (const auto* it = std::ranges::find(kResolutionNames, name); it != std::end(kResolutionNames))
        resolution = static_cast<IsfResolution>(it - std::begin(kResolutionNames));
    else
        issues.push_back(JsonError(path + "/resolution", "unknown resolution \"" + name + "\" (expected full, half or quarter)"));
}

} // namespace

constexpr const char* kInputHelp[] = {
    "The field to draw: Noise, or anything else from the Add menu's Fields.",
};

constexpr NodeHelp kHelp{
    .what = "Turns a field into a picture. A field is a number at every point, and here each "
            "number gets a colour.",
    .next = "Wire Noise in for clouds.",
    .inputs = kInputHelp,
    .outputs = kPictureOutputHelp,
};

/// Draws the field wired into it as a picture: each point's number picks a colour along its ramp.
auto DrawFieldDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::DrawField;
    def.jsonName = "drawField";
    def.idPrefix = "draw-field";
    def.displayName = "Draw field";
    def.help = kHelp;
    def.defaults = DrawFieldParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
    def.params = kParams;
    def.colourList = &kRamp;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
        CheckStops(node, errors);
        const auto resolution = ParamsOf<DrawFieldParams>(node).resolution;
        if (resolution < IsfResolution::Full || resolution > IsfResolution::Quarter)
            errors.push_back(
                {node.id, Label(node) + ": its resolution is full, half or a quarter."});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<DrawFieldParams>(node);
        WriteParams(kParams, node, object);
        object["stops"] = StopsJson(params.stops);
        object["resolution"] = kResolutionNames[static_cast<size_t>(params.resolution)];
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        auto& params = ParamsOf<DrawFieldParams>(node);
        ReadParams(kParams, object, node, path, issues);
        ReadStops(object, params.stops, path, issues);
        ReadResolution(object, params.resolution, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
