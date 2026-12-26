// The Raymarch node's model side: a Height field in, a picture out, of the ground that field makes seen from a
// camera, lit by a sun. The engine draws it as a picture source (engine/RenderPlan's FieldStep,
// engine/FieldTerrain); its canvas UI is app/nodes/RaymarchNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

template <float RaymarchParams::*Member>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<RaymarchParams>(node).*Member; };
template <float RaymarchParams::*Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<RaymarchParams>(node).*Member = value; };

/// One 0..1 slider of a colour: "Sky red", saved as "skyRed".
template <float RaymarchParams::*Member>
constexpr auto ColourParam(const char* name, const char* label, const char* format, const char* tooltip, const char* undo) -> ParamDef
{
    return {.name = name, .label = label, .get = Get<Member>, .set = Set<Member>, .format = format, .tooltip = tooltip, .undo = undo};
}

constexpr ParamDef kParams[] = {
    {.name = "heightScale",
     .label = "Height scale",
     .high = 10.0f,
     .get = Get<&RaymarchParams::heightScale>,
     .set = Set<&RaymarchParams::heightScale>,
     .format = "height %.2f",
     .tooltip = "How tall the hills are: the ground's height is the field's number times this.",
     .undo = "Change Raymarch Height"},
    {.name = "ceiling",
     .label = "Highest ground",
     .high = 100.0f,
     .get = Get<&RaymarchParams::ceiling>,
     .set = Set<&RaymarchParams::ceiling>,
     .format = "highest ground %.1f",
     .tooltip = "Set this just above the highest hills. Lower "
                "cuts them off flat, and much higher is harder "
                "work for the Mac.",
     .undo = "Change Raymarch Highest Ground"},
    {.name = "positionX",
     .label = "X",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&RaymarchParams::x>,
     .set = Set<&RaymarchParams::x>,
     .format = "x %.2f",
     .tooltip = "Where the camera starts: left (below 0) or right.",
     .undo = "Change Raymarch Camera"},
    {.name = "positionY",
     .label = "Y",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&RaymarchParams::y>,
     .set = Set<&RaymarchParams::y>,
     .format = "y %.2f",
     .tooltip = "How high the camera is.",
     .undo = "Change Raymarch Camera"},
    {.name = "positionZ",
     .label = "Z",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&RaymarchParams::z>,
     .set = Set<&RaymarchParams::z>,
     .format = "z %.2f",
     .tooltip = "Where the camera starts: ahead (below 0) or behind.",
     .undo = "Change Raymarch Camera"},
    {.name = "turn",
     .label = "Turn",
     .low = -180.0f,
     .high = 180.0f,
     .get = Get<&RaymarchParams::turn>,
     .set = Set<&RaymarchParams::turn>,
     .format = "turn %.0f°",
     .tooltip = "Which way it looks: turned right (above 0) or left "
                "from straight ahead.",
     .undo = "Change Raymarch Camera"},
    {.name = "tilt",
     .label = "Tilt",
     .low = -89.0f,
     .high = 89.0f,
     .get = Get<&RaymarchParams::tilt>,
     .set = Set<&RaymarchParams::tilt>,
     .format = "tilt %.0f°",
     .tooltip = "Looking up (above 0) or down.",
     .undo = "Change Raymarch Camera"},
    {.name = "fieldOfView",
     .label = "Field of view",
     .low = 20.0f,
     .high = 120.0f,
     .get = Get<&RaymarchParams::fieldOfView>,
     .set = Set<&RaymarchParams::fieldOfView>,
     .format = "field of view %.0f°",
     .tooltip = "How much it sees. High is a wide view, low is "
                "zoomed in.",
     .undo = "Change Raymarch Camera"},
    {.name = "speed",
     .label = "Travel speed",
     .high = 20.0f,
     .get = Get<&RaymarchParams::speed>,
     .set = Set<&RaymarchParams::speed>,
     .format = "speed %.2f",
     .tooltip = "Flies over the ground the way it's turned. Higher is "
                "faster, 0 stays put.",
     .undo = "Change Raymarch Speed"},
    {.name = "sunTurn",
     .label = "Sun turn",
     .low = -180.0f,
     .high = 180.0f,
     .get = Get<&RaymarchParams::sunTurn>,
     .set = Set<&RaymarchParams::sunTurn>,
     .format = "sun turn %.0f°",
     .tooltip = "Where the sun is, round from straight ahead, clockwise seen from above.",
     .undo = "Change Raymarch Sun"},
    {.name = "sunTilt",
     .label = "Sun tilt",
     .low = -90.0f,
     .high = 90.0f,
     .get = Get<&RaymarchParams::sunTilt>,
     .set = Set<&RaymarchParams::sunTilt>,
     .format = "sun tilt %.0f°",
     .tooltip = "How high the sun is above the horizon: low suns cast long shadows.",
     .undo = "Change Raymarch Sun"},
    ColourParam<&RaymarchParams::sunRed>("sunRed",
                                         "Sun red",
                                         "sun red %.2f",
                                         "How much red is in the sunlight.",
                                         "Change Raymarch Sun"),
    ColourParam<&RaymarchParams::sunGreen>("sunGreen",
                                           "Sun green",
                                           "sun green %.2f",
                                           "How much green is in the sunlight.",
                                           "Change Raymarch Sun"),
    ColourParam<&RaymarchParams::sunBlue>("sunBlue",
                                          "Sun blue",
                                          "sun blue %.2f",
                                          "How much blue is in the sunlight.",
                                          "Change Raymarch Sun"),
    {.name = "sunStrength",
     .label = "Sun strength",
     .high = 10.0f,
     .get = Get<&RaymarchParams::sunStrength>,
     .set = Set<&RaymarchParams::sunStrength>,
     .format = "sun strength %.2f",
     .tooltip = "How bright the sunlight is.",
     .undo = "Change Raymarch Sun"},
    ColourParam<&RaymarchParams::skyRed>("skyRed",
                                         "Sky red",
                                         "sky red %.2f",
                                         "How much red is in the sky, its light and the fog.",
                                         "Change Raymarch Sky"),
    ColourParam<&RaymarchParams::skyGreen>("skyGreen",
                                           "Sky green",
                                           "sky green %.2f",
                                           "How much green is in the sky, its light and the fog.",
                                           "Change Raymarch Sky"),
    ColourParam<&RaymarchParams::skyBlue>("skyBlue",
                                          "Sky blue",
                                          "sky blue %.2f",
                                          "How much blue is in the sky, its light and the fog.",
                                          "Change Raymarch Sky"),
    {.name = "fog",
     .label = "Fog",
     .get = Get<&RaymarchParams::fog>,
     .set = Set<&RaymarchParams::fog>,
     .format = "fog %.3f",
     .logarithmic = true,
     .tooltip = "How thick the fog is: far ground fades into the sky's colour.",
     .undo = "Change Raymarch Fog"},
    {.name = "low",
     .label = "Low",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&RaymarchParams::low>,
     .set = Set<&RaymarchParams::low>,
     .format = "low %.2f",
     .tooltip = "Ground this high and below has the Low colour.",
     .undo = "Change Raymarch Colour Heights"},
    {.name = "high",
     .label = "High",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&RaymarchParams::high>,
     .set = Set<&RaymarchParams::high>,
     .format = "high %.2f",
     .tooltip = "Ground this high and above has the High colour.",
     .undo = "Change Raymarch Colour Heights"},
    ColourParam<&RaymarchParams::lowRed>("lowRed",
                                         "Low red",
                                         "low red %.2f",
                                         "How much red is in the lowest ground.",
                                         "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::lowGreen>("lowGreen",
                                           "Low green",
                                           "low green %.2f",
                                           "How much green is in the lowest ground.",
                                           "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::lowBlue>("lowBlue",
                                          "Low blue",
                                          "low blue %.2f",
                                          "How much blue is in the lowest ground.",
                                          "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::highRed>("highRed",
                                          "High red",
                                          "high red %.2f",
                                          "How much red is in the highest ground.",
                                          "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::highGreen>("highGreen",
                                            "High green",
                                            "high green %.2f",
                                            "How much green is in the highest ground.",
                                            "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::highBlue>("highBlue",
                                           "High blue",
                                           "high blue %.2f",
                                           "How much blue is in the highest ground.",
                                           "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::steepRed>("steepRed",
                                           "Steep red",
                                           "steep red %.2f",
                                           "How much red is in steep ground.",
                                           "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::steepGreen>("steepGreen",
                                             "Steep green",
                                             "steep green %.2f",
                                             "How much green is in steep ground.",
                                             "Change Raymarch Ground Colour"),
    ColourParam<&RaymarchParams::steepBlue>("steepBlue",
                                            "Steep blue",
                                            "steep blue %.2f",
                                            "How much blue is in steep ground.",
                                            "Change Raymarch Ground Colour"),
    {.name = "steepness",
     .label = "Steepness",
     .get = Get<&RaymarchParams::steepness>,
     .set = Set<&RaymarchParams::steepness>,
     .format = "steepness %.2f",
     .tooltip =
         "How steep ground must be to take the Steep colour: 0 flat, 0.5 a 45° slope, 1 a cliff.",
     .undo = "Change Raymarch Steepness"},
    {.name = "maxSteps",
     .label = "Max steps",
     .low = 20.0f,
     .high = 1000.0f,
     .get = Get<&RaymarchParams::maxSteps>,
     .set = Set<&RaymarchParams::maxSteps>,
     .format = "max steps %.0f",
     .integer = true,
     .tooltip = "How carefully it looks for the "
                "ground. Higher finds far, sharp "
                "hills, but is harder work for the "
                "Mac.",
     .undo = "Change Raymarch Quality"},
    {.name = "maxDistance",
     .label = "Max distance",
     .low = 10.0f,
     .high = 1000.0f,
     .get = Get<&RaymarchParams::maxDistance>,
     .set = Set<&RaymarchParams::maxDistance>,
     .format = "max distance %.0f",
     .logarithmic = true,
     .tooltip = "How far it sees: anything further is sky.",
     .undo = "Change Raymarch Quality"},
};

constexpr const char* kResolutionNames[] = {"full", "half", "quarter"}; // by IsfResolution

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
    "How high the ground is at each point: a field, such as Noise through Octaves.",
};

constexpr NodeHelp kHelp{
    .what = "Draws a field as hills and valleys in 3D, lit by a sun.",
    .next = "Wire Noise through Octaves into it for mountains.",
    .inputs = kInputHelp,
    .outputs = kPictureOutputHelp,
};

/// Draws the field wired into Height as a landscape: ground that high at each point, seen from its camera.
auto RaymarchDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Raymarch;
    def.jsonName = "raymarch";
    def.idPrefix = "raymarch";
    def.displayName = "Raymarch";
    def.help = kHelp;
    def.defaults = RaymarchParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
        const auto resolution = ParamsOf<RaymarchParams>(node).resolution;
        if (resolution < IsfResolution::Full || resolution > IsfResolution::Quarter)
            errors.push_back({node.id, Label(node) + ": its resolution is full, half or a quarter."});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        WriteParams(kParams, node, object);
        object["resolution"] = kResolutionNames[static_cast<size_t>(ParamsOf<RaymarchParams>(node).resolution)];
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
        ReadResolution(object, ParamsOf<RaymarchParams>(node).resolution, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
