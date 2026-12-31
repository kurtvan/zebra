#include "model/SceneObjects.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

template <float CameraParams::*Field>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<CameraParams>(node).*Field; };
template <float CameraParams::*Field>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<CameraParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "positionX",
     .label = "X",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&CameraParams::x>,
     .set = Set<&CameraParams::x>,
     .format = "x %.2f",
     .tooltip = "Where the camera starts: left (below 0) or right. With something wired into "
                "Ride on, how far it sits from that object's middle.",
     .undo = "Change Camera Position"},
    {.name = "positionY",
     .label = "Y",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&CameraParams::y>,
     .set = Set<&CameraParams::y>,
     .format = "y %.2f",
     .tooltip = "Where the camera starts: down (below 0) or up. With something wired into "
                "Ride on, how far it sits from that object's middle.",
     .undo = "Change Camera Position"},
    {.name = "positionZ",
     .label = "Z",
     .low = -100.0f,
     .high = 100.0f,
     .get = Get<&CameraParams::z>,
     .set = Set<&CameraParams::z>,
     .format = "z %.2f",
     .tooltip = "Where the camera starts: ahead (below 0) or behind. With something wired into "
                "Ride on, how far it sits from that object's middle.",
     .undo = "Change Camera Position"},
    {.name = "turn",
     .label = "Turn",
     .low = -180.0f,
     .high = 180.0f,
     .get = Get<&CameraParams::turn>,
     .set = Set<&CameraParams::turn>,
     .format = "turn %.0f°",
     .tooltip = "Which way it looks: turned right (above 0) or left from straight ahead. "
                "With something wired into Look at, that steers the view, and this only "
                "steers flying.",
     .undo = "Change Camera Look"},
    {.name = "tilt",
     .label = "Tilt",
     .low = -89.0f,
     .high = 89.0f,
     .get = Get<&CameraParams::tilt>,
     .set = Set<&CameraParams::tilt>,
     .format = "tilt %.0f°",
     .tooltip = "Looking up (above 0) or down. With something wired into Look at, that "
                "steers the view, and this only steers flying.",
     .undo = "Change Camera Look"},
    {.name = "fieldOfView",
     .label = "Field of view",
     .low = 20.0f,
     .high = 120.0f,
     .get = Get<&CameraParams::fieldOfView>,
     .set = Set<&CameraParams::fieldOfView>,
     .format = "field of view %.0f°",
     .tooltip = "How much it sees. High is a wide view, low is zoomed in.",
     .undo = "Change Camera Field of View"},
    {.name = "speed",
     .label = "Travel speed",
     .high = 20.0f,
     .get = Get<&CameraParams::speed>,
     .set = Set<&CameraParams::speed>,
     .format = "speed %.2f",
     .tooltip = "Flies forward the way it looks, so turning as it flies steers it round a "
                "corner. Higher is faster, 0 stays put.",
     .undo = "Change Camera Speed"},
    {.name = "lookAtAmount",
     .label = "Look at amount",
     .get = Get<&CameraParams::lookAtAmount>,
     .set = Set<&CameraParams::lookAtAmount>,
     .format = "look at %.2f",
     .tooltip = "How far it turns to what's wired into Look at: 0 faces its own way, 1 keeps "
                "it in the middle. It does nothing with nothing wired in there.",
     .undo = "Change Camera Look At",
     .shownWithInput = kCameraLookAtInput},
    {.name = "turnWithIt",
     .label = "Turn with it",
     .get = [](const Node& node,
               const ParamDef&) { return ParamsOf<CameraParams>(node).turnWithIt ? 1.0f : 0.0f; },
     .set = [](Node& node,
               const ParamDef&,
               float value) { ParamsOf<CameraParams>(node).turnWithIt = value >= 0.5f; },
     .tooltip = "While riding what's wired into Ride on: it turns as the object turns, like "
                "sitting in a car. Off, it's carried along but keeps facing its own way.",
     .undo = "Turn On Turn With It",
     .shownWithInput = kCameraRideOnInput,
     .kind = ParamKind::Checkbox,
     .undoOff = "Turn Off Turn With It"},
    {.name = "red",
     .label = "Background red",
     .get = Get<&CameraParams::red>,
     .set = Set<&CameraParams::red>,
     .format = "background red %.2f",
     .tooltip = "How much red is in the background, behind the objects.",
     .undo = "Change Camera Background"},
    {.name = "green",
     .label = "Background green",
     .get = Get<&CameraParams::green>,
     .set = Set<&CameraParams::green>,
     .format = "background green %.2f",
     .tooltip = "How much green is in the background, behind the objects.",
     .undo = "Change Camera Background"},
    {.name = "blue",
     .label = "Background blue",
     .get = Get<&CameraParams::blue>,
     .set = Set<&CameraParams::blue>,
     .format = "background blue %.2f",
     .tooltip = "How much blue is in the background, behind the objects.",
     .undo = "Change Camera Background"},
    {.name = "fog",
     .label = "Fog",
     .get = Get<&CameraParams::fog>,
     .set = Set<&CameraParams::fog>,
     .format = "fog %.3f",
     .logarithmic = true,
     .tooltip = "How thick the fog is: far things fade into the background's colour.",
     .undo = "Change Camera Fog"},
    {.name = "shadowSteps",
     .label = "Shadow steps",
     .high = 200.0f,
     .get = Get<&CameraParams::shadowSteps>,
     .set = Set<&CameraParams::shadowSteps>,
     .format = "shadow steps %.0f",
     .integer = true,
     .tooltip = "Shadows that shapes and ground made from fields cast on each other. Higher is "
                "longer and cleaner, but harder work for the Mac. 0 is none.",
     .undo = "Change Camera Shadows"},
    {.name = "shadowSoftness",
     .label = "Shadow softness",
     .get = Get<&CameraParams::shadowSoftness>,
     .set = Set<&CameraParams::shadowSoftness>,
     .format = "softness %.2f",
     .tooltip = "How soft a shadow's edge gets the further it falls. 0 is sharp.",
     .undo = "Change Camera Shadows"},
    {.name = "maxSteps",
     .label = "Max steps",
     .low = 20.0f,
     .high = 1000.0f,
     .get = Get<&CameraParams::maxSteps>,
     .set = Set<&CameraParams::maxSteps>,
     .format = "max steps %.0f",
     .integer = true,
     .tooltip = "How carefully it looks for shapes and ground made from fields. Higher finds "
                "thin edges, but is harder work for the Mac.",
     .undo = "Change Camera Quality"},
    {.name = "maxDistance",
     .label = "Max distance",
     .low = 10.0f,
     .high = 1000.0f,
     .get = Get<&CameraParams::maxDistance>,
     .set = Set<&CameraParams::maxDistance>,
     .format = "max distance %.0f",
     .logarithmic = true,
     .tooltip = "How far away it can still see shapes and ground made from fields.",
     .undo = "Change Camera Quality"},
};

constexpr const char* kResolutionNames[] = {"full", "half", "quarter"};

constexpr const char* kBackgroundSettings[] = {"red", "green", "blue", "fog"};
constexpr const char* kShadowSettings[] = {"shadowSteps", "shadowSoftness"};
constexpr const char* kQualitySettings[] = {"resolution", "maxSteps", "maxDistance"};

/// What folds away on the node: everything but placing and pointing the camera.
constexpr SettingFold kFolds[] = {
    {.heading = "Background", .settings = kBackgroundSettings},
    {.heading = "Shadows", .settings = kShadowSettings},
    {.heading = "Quality", .settings = kQualitySettings},
};

constexpr ColourDef kColours[] = {
    {.name = "background",
     .label = "Background colour",
     .tooltip = "What's behind the objects. Fog fades to it too."},
};

} // namespace

constexpr const char* kInputHelp[] = {
    "A 3D object for the camera to see, or a Light to shine on the others. The order doesn't "
    "matter.",
};

constexpr const char* kTargetHelp[] = {
    "Keeps this in the middle of the picture, as it or the camera moves. Wire in a 3D object. "
    "It's only drawn if it's wired into an Object input too.",
    "The camera moves along with this 3D object: X, Y and Z are then how far it sits from the "
    "object's middle. At 0 it's inside it, so move the camera with Y or Z. It's only drawn if "
    "it's wired into an Object input too.",
};

constexpr const char* kOutputHelp[] = {
    "The picture the camera sees. Wire it into the Viewport, an effect or a Blend.",
};

constexpr NodeHelp kHelp{
    .what = "Looks at the 3D objects wired into it and makes a picture of them.",
    .next = "Wire a Box and a Light in, and this into the Viewport.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
    .targets = kTargetHelp,
};

namespace {

/// A free Objects input after the last wired one.
void KeepAFreeInput(const Graph& graph, Node& node)
{
    auto* params = std::get_if<CameraParams>(&node.params);

    if (params != nullptr) // else wrong settings: ValidateGraph reports it
        params->slots = ObjectInputsWithOneFree(graph, node);
}

void CheckObjectCount(const Graph& graph, const Node& node, std::vector<GraphError>& errors)
{
    const ObjectCount count = CountObjects(graph, node);

    if (count.drawn + count.lights <= kMaxSeenObjects)
        return;

    errors.push_back(
        {node.id, Label(node) + ": more than " + std::to_string(kMaxSeenObjects) +
                      " 3D objects reach it, counting each way one is wired in. Wire in fewer."});
}

void CheckCameraSettings(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<CameraParams>(node);
    CheckParamRanges(kParams, node, errors);

    const bool knownResolution =
        params.resolution >= IsfResolution::Full && params.resolution <= IsfResolution::Quarter;
    if (!knownResolution)
        errors.push_back({node.id, Label(node) + ": its resolution is full, half or a quarter."});

    if (params.slots < 1 || params.slots > kMaxCameraObjects + 1)
        errors.push_back({node.id, Label(node) + ": it takes at most 64 3D objects."});
}

void WriteCamera(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<CameraParams>(node);
    WriteParams(kParams, node, object);
    object["resolution"] = kResolutionNames[static_cast<size_t>(params.resolution)];
    object["slots"] = params.slots;
}

void ReadCamera(const nlohmann::json& object,
                Node& node,
                const std::string& path,
                std::vector<Issue>& issues)
{
    ReadParams(kParams, object, node, path, issues);
    auto& params = ParamsOf<CameraParams>(node);
    ReadField(object, "slots", params.slots, path, issues);

    std::string resolution = kResolutionNames[static_cast<size_t>(params.resolution)];
    ReadField(object, "resolution", resolution, path, issues);

    const auto* named = std::ranges::find(kResolutionNames, resolution);
    if (named == std::end(kResolutionNames))
    {
        issues.push_back(
            JsonError(path + "/resolution", "unknown resolution \"" + resolution +
                                                "\" (expected full, half or quarter)"));
        return;
    }

    params.resolution = static_cast<IsfResolution>(named - std::begin(kResolutionNames));
}

} // namespace

/// Draws the 3D objects wired into it as a picture, lit by those that glow. Nothing wired: an empty
/// background.
auto CameraDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Camera;
    def.jsonName = "camera";
    def.idPrefix = "camera";
    def.displayName = "Camera";
    def.help = kHelp;
    def.defaults = CameraParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };

    def.inputCount = [](const Node& node) { return ParamsOf<CameraParams>(node).slots; };
    def.inputKind = [](const Node&, int) { return PortKind::Scene3D; };
    def.targetInputs = 2; // Look at, Ride on
    def.params = kParams;
    def.colours = kColours;
    def.folds = kFolds;

    def.followWires = KeepAFreeInput;
    def.checkInGraph = CheckObjectCount;
    def.checkParams = CheckCameraSettings;
    def.write = WriteCamera;
    def.read = ReadCamera;
    return def;
}

} // namespace gv::model::nodes
