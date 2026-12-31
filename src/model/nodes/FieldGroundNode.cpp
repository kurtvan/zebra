// The Field ground node's model side: a height field in, an endless ground out, as a 3D object for a Camera. The
// Camera finds it by marching rays (scene3d/FieldSurfaces); its canvas UI is app/nodes/FieldGroundNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float FieldGroundParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<FieldGroundParams>(node).*Member; };
template<float FieldGroundParams::* Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) {
    ParamsOf<FieldGroundParams>(node).*Member = value;
};

/// One 0..1 slider of a colour: "Low red", saved as "lowRed".
template<float FieldGroundParams::* Member>
constexpr auto Colour(const char* name, const char* label, const char* format, const char* tooltip)
    -> ParamDef
{
    return {.name = name,
            .label = label,
            .get = Get<Member>,
            .set = Set<Member>,
            .format = format,
            .tooltip = tooltip,
            .undo = "Change Ground Colour"};
}

constexpr ParamDef kParams[] = {
    {.name = "heightScale",
     .label = "Height scale",
     .high = 10.0f,
     .get = Get<&FieldGroundParams::heightScale>,
     .set = Set<&FieldGroundParams::heightScale>,
     .format = "height %.2f",
     .tooltip = "How tall the hills are: the ground's height is the field's number times this.",
     .undo = "Change Ground Height"},
    {.name = "ceiling",
     .label = "Highest ground",
     .high = 100.0f,
     .get = Get<&FieldGroundParams::ceiling>,
     .set = Set<&FieldGroundParams::ceiling>,
     .format = "highest ground %.1f",
     .tooltip = "Set this just above the highest hills. Lower cuts them off flat, and much "
                "higher is harder work for the Mac.",
     .undo = "Change Highest Ground"},
    {.name = "low",
     .label = "Low",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&FieldGroundParams::low>,
     .set = Set<&FieldGroundParams::low>,
     .format = "low %.2f",
     .tooltip = "Ground this high and below has the Low colour.",
     .undo = "Change Ground Colour Heights"},
    {.name = "high",
     .label = "High",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&FieldGroundParams::high>,
     .set = Set<&FieldGroundParams::high>,
     .format = "high %.2f",
     .tooltip = "Ground this high and above has the High colour.",
     .undo = "Change Ground Colour Heights"},
    Colour<&FieldGroundParams::lowRed>("lowRed",
                                       "Low red",
                                       "low red %.2f",
                                       "How much red is in the lowest ground."),
    Colour<&FieldGroundParams::lowGreen>("lowGreen",
                                         "Low green",
                                         "low green %.2f",
                                         "How much green is in the lowest ground."),
    Colour<&FieldGroundParams::lowBlue>("lowBlue",
                                        "Low blue",
                                        "low blue %.2f",
                                        "How much blue is in the lowest ground."),
    Colour<&FieldGroundParams::highRed>("highRed",
                                        "High red",
                                        "high red %.2f",
                                        "How much red is in the highest ground."),
    Colour<&FieldGroundParams::highGreen>("highGreen",
                                          "High green",
                                          "high green %.2f",
                                          "How much green is in the highest ground."),
    Colour<&FieldGroundParams::highBlue>("highBlue",
                                         "High blue",
                                         "high blue %.2f",
                                         "How much blue is in the highest ground."),
    Colour<&FieldGroundParams::steepRed>("steepRed",
                                         "Steep red",
                                         "steep red %.2f",
                                         "How much red is in steep ground."),
    Colour<&FieldGroundParams::steepGreen>("steepGreen",
                                           "Steep green",
                                           "steep green %.2f",
                                           "How much green is in steep ground."),
    Colour<&FieldGroundParams::steepBlue>("steepBlue",
                                          "Steep blue",
                                          "steep blue %.2f",
                                          "How much blue is in steep ground."),
    {.name = "steepness",
     .label = "Steepness",
     .get = Get<&FieldGroundParams::steepness>,
     .set = Set<&FieldGroundParams::steepness>,
     .format = "steepness %.2f",
     .tooltip =
         "How steep ground must be to take the Steep colour: 0 flat, 0.5 a 45° slope, 1 a cliff.",
     .undo = "Change Ground Steepness"},
};

constexpr ColourDef kColours[] = {
    {.name = "low",
     .label = "Low colour",
     .tooltip = "The colour of the lowest ground.",
     .red = "lowRed",
     .green = "lowGreen",
     .blue = "lowBlue"},
    {.name = "high",
     .label = "High colour",
     .tooltip = "The colour of the highest ground.",
     .red = "highRed",
     .green = "highGreen",
     .blue = "highBlue"},
    {.name = "steep",
     .label = "Steep colour",
     .tooltip = "The colour of steep ground.",
     .red = "steepRed",
     .green = "steepGreen",
     .blue = "steepBlue"},
};

} // namespace

constexpr const char* kInputHelp[] = {
    "How high the ground is at each point: a field, such as Noise through Octaves.",
};

constexpr NodeHelp kHelp{
    .what = "Endless ground that rises and falls with a field.",
    .next = "Wire Noise in for hills, and this into a Camera.",
    .inputs = kInputHelp,
    .outputs = kObjectOutputHelp,
};

/// The field wired in as the height of an endless ground: a 3D object for a Camera. Nothing wired: nothing.
auto FieldGroundDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldGround;
    def.jsonName = "fieldGround";
    def.idPrefix = "ground";
    def.displayName = "Field ground";
    def.help = kHelp;
    def.defaults = FieldGroundParams{};

    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
    def.params = kParams;
    def.colours = kColours;

    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        WriteParams(kParams, node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) { ReadParams(kParams, object, node, path, issues); };
    return def;
}

} // namespace gv::model::nodes
