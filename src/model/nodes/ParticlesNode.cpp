// The Particles node's model side: glowing dots that stream or burst from a point, box or sphere,
// or off the surface of the 3D objects wired in, move under four forces, age and fade. Its output
// is a 3D object, so a Camera sees them among the others. Its canvas UI is
// app/nodes/ParticlesNode.cpp.

#include "model/SceneObjects.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kShapes[] = {"point", "box", "sphere"}; // by EmitShape, in show files

constexpr auto HasSize = [](const Node& node) {
    return ParamsOf<ParticlesParams>(node).shape != EmitShape::Point;
};

/// The setting kept in `Member`: a slider from `low` to `high`.
template<float ParticlesParams::*Member>
constexpr auto Setting(const char* name,
                       const char* label,
                       float low,
                       float high,
                       const char* format,
                       const char* tooltip,
                       const char* undo) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = low,
            .high = high,
            .get = [](const Node& node, const ParamDef&) {
                return ParamsOf<ParticlesParams>(node).*Member;
            },
            .set = [](Node& node, const ParamDef&, float value) {
                ParamsOf<ParticlesParams>(node).*Member = value;
            },
            .format = format,
            .tooltip = tooltip,
            .undo = undo};
}

constexpr auto Logarithmic(ParamDef def) -> ParamDef
{
    def.logarithmic = true;
    return def;
}

constexpr auto WholeNumber(ParamDef def) -> ParamDef
{
    def.integer = true;
    return def;
}

/// Not a slider: only a wire moves it, for the one frame it turns on.
constexpr auto TurnOn(ParamDef def) -> ParamDef
{
    def.kind = ParamKind::Event;
    return def;
}

/// Shown only while the starting shape has a size.
constexpr auto OfTheShape(ParamDef def) -> ParamDef
{
    def.visible = HasSize;
    return def;
}

constexpr float kMost = static_cast<float>(kMostParticles);
using P = ParticlesParams;

constexpr ParamDef kParams[] = {
    // Emit.
    Logarithmic(Setting<&P::flow>("flow", "Flow", 0.0f, 100000.0f, "flow %.0f a second",
                                  "How many start each second. Alive at once: about this times "
                                  "their life. 0 for bursts only.",
                                  "Change Particle Flow")),
    TurnOn(Setting<&P::burst>("burst", "Burst", 0.0f, 1.0f, "%.0f",
                              "Wire an on/off signal in, like a Beat or a Threshold: a puff of "
                              "particles starts each time it turns on.",
                              "Change Particle Burst")),
    WholeNumber(Logarithmic(Setting<&P::burstSize>(
        "burstSize", "Burst size", 0.0f, 100000.0f, "burst of %.0f",
        "How many start at once each time Burst turns on.", "Change Burst Size"))),
    WholeNumber(Logarithmic(Setting<&P::mostAtOnce>(
        "mostAtOnce", "Most at once", 1.0f, kMost, "most at once %.0f",
        "Never more than this many alive: when it's full, the oldest make way for new ones.",
        "Change Most Particles"))),
    Setting<&P::x>("positionX", "X", -100.0f, 100.0f, "x %.2f",
                   "Where they start: left (negative) or right.", "Change Particle Start"),
    Setting<&P::y>("positionY", "Y", -100.0f, 100.0f, "y %.2f",
                   "Where they start: down (negative) or up.", "Change Particle Start"),
    Setting<&P::z>("positionZ", "Z", -100.0f, 100.0f, "z %.2f",
                   "Where they start: ahead (negative) or behind.", "Change Particle Start"),
    OfTheShape(Logarithmic(Setting<&P::sizeX>("sizeX", "Width", 0.0f, 100.0f, "width %.2f",
                                              "How wide the shape they start in is.",
                                              "Change Starting Shape Size"))),
    OfTheShape(Logarithmic(Setting<&P::sizeY>("sizeY", "Height", 0.0f, 100.0f, "height %.2f",
                                              "How tall the shape they start in is.",
                                              "Change Starting Shape Size"))),
    OfTheShape(Logarithmic(Setting<&P::sizeZ>("sizeZ", "Depth", 0.0f, 100.0f, "depth %.2f",
                                              "How deep the shape they start in is, front to back.",
                                              "Change Starting Shape Size"))),
    Setting<&P::speed>("speed", "Starting speed", 0.0f, 20.0f, "starting speed %.2f",
                       "How fast they set off, in units a second.", "Change Starting Speed"),
    Setting<&P::spread>("spread", "Spread", 0.0f, 180.0f, "spread %.0f°",
                        "Which ways they set off: 0° straight up, 90° anywhere upwards, 180° every "
                        "way. Off an object's surface, straight out of it counts as up.",
                        "Change Particle Spread"),
    WholeNumber(Setting<&P::seed>("seed", "Seed", 0.0f, 9999.0f, "seed %.0f",
                                  "Which randomness. The same seed gives the same particles every "
                                  "time.",
                                  "Change Particle Seed")),

    // Life.
    Logarithmic(Setting<&P::life>("life", "Life", 0.1f, 60.0f, "life %.1f s",
                                  "How long the longest-lived last. Read when each one starts.",
                                  "Change Particle Life")),
    Setting<&P::lifeVariation>("lifeVariation", "Life variation", 0.0f, 1.0f, "variation %.2f",
                               "How much shorter some live: 0 all the same, 0.5 down to half as "
                               "long, 1 down to nothing.",
                               "Change Particle Life"),

    // Over life.
    Logarithmic(Setting<&P::startSize>("startSize", "Start size", 0.0f, 5.0f, "start size %.3f",
                                       "How big each is across when it starts.",
                                       "Change Particle Size")),
    Logarithmic(Setting<&P::endSize>("endSize", "End size", 0.0f, 5.0f, "end size %.3f",
                                     "How big each is across when it dies.",
                                     "Change Particle Size")),
    Setting<&P::startRed>("startRed", "Start red", 0.0f, 1.0f, "start red %.2f",
                          "How much red is in them when they start.", "Change Particle Colour"),
    Setting<&P::startGreen>("startGreen", "Start green", 0.0f, 1.0f, "start green %.2f",
                            "How much green is in them when they start.", "Change Particle Colour"),
    Setting<&P::startBlue>("startBlue", "Start blue", 0.0f, 1.0f, "start blue %.2f",
                           "How much blue is in them when they start.", "Change Particle Colour"),
    Setting<&P::endRed>("endRed", "End red", 0.0f, 1.0f, "end red %.2f",
                        "How much red is in them when they die.", "Change Particle Colour"),
    Setting<&P::endGreen>("endGreen", "End green", 0.0f, 1.0f, "end green %.2f",
                          "How much green is in them when they die.", "Change Particle Colour"),
    Setting<&P::endBlue>("endBlue", "End blue", 0.0f, 1.0f, "end blue %.2f",
                         "How much blue is in them when they die.", "Change Particle Colour"),
    Setting<&P::brightness>("brightness", "Brightness", 0.0f, 10.0f, "brightness %.2f",
                            "How bright each one glows. Where they crowd together their light adds "
                            "up, towards white.",
                            "Change Particle Brightness"),
    Setting<&P::fadeIn>("fadeIn", "Fade in", 0.0f, 1.0f, "fade in %.2f",
                        "How much of their life they take to light up.", "Change Particle Fade"),
    Setting<&P::fadeOut>("fadeOut", "Fade out", 0.0f, 1.0f, "fade out %.2f",
                         "How much of their life they take to fade away at the end.",
                         "Change Particle Fade"),

    // Forces.
    Setting<&P::gravity>("gravity", "Gravity", -20.0f, 20.0f, "gravity %.2f",
                         "Pulls them down; below 0 they rise, as hot air does. The Earth's is 9.8.",
                         "Change Gravity"),
    Setting<&P::windX>("windX", "Wind X", -20.0f, 20.0f, "wind x %.2f",
                       "Pushes them left (negative) or right.", "Change Wind"),
    Setting<&P::windY>("windY", "Wind Y", -20.0f, 20.0f, "wind y %.2f",
                       "Pushes them down (negative) or up.", "Change Wind"),
    Setting<&P::windZ>("windZ", "Wind Z", -20.0f, 20.0f, "wind z %.2f",
                       "Pushes them ahead (negative) or back towards you.", "Change Wind"),
    Setting<&P::drag>("drag", "Drag", 0.0f, 10.0f, "drag %.2f",
                      "Slows them, as thick air does. With drag, wind and gravity bring them to a "
                      "steady speed instead of ever faster.",
                      "Change Drag"),
    Setting<&P::turbulence>("turbulence", "Turbulence", 0.0f, 20.0f, "turbulence %.2f",
                            "How hard swirling air pushes them about.", "Change Turbulence"),
    Logarithmic(Setting<&P::turbulenceSize>("turbulenceSize", "Turbulence size", 0.05f, 20.0f,
                                            "swirl size %.2f",
                                            "How big the swirls are: small ones jitter, big ones "
                                            "carry whole clouds.",
                                            "Change Turbulence")),
    Setting<&P::turbulenceSpeed>("turbulenceSpeed", "Turbulence speed", 0.0f, 10.0f,
                                 "swirl speed %.2f",
                                 "How fast the swirls change; 0 holds them still.",
                                 "Change Turbulence"),
};

/// Records what's wired into Emit from that particles can't come off: only objects drawn as
/// triangles have a surface for them.
void CheckEmitFrom(const Graph& graph, const Node& node, std::vector<GraphError>& errors)
{
    const ObjectCount count = CountObjects(graph, node);
    if (count.drawn + count.lights > kMaxSeenObjects)
        errors.push_back({node.id, Label(node) + ": more than " + std::to_string(kMaxSeenObjects) +
                                       " 3D objects reach Emit from. Wire in fewer."});

    for (const Node* object : ObjectsReaching(graph, node))
    {
        if (!Def(object->type).hasSurface)
            errors.push_back({node.id, Label(node) + ": they can't come off a \"" + Label(*object) +
                                           "\". Wire a Box, Sphere, Plane or Torus into Emit "
                                           "from."});
    }
}

auto KnownShape(EmitShape shape) -> bool
{
    return shape >= EmitShape::Point && shape <= EmitShape::Sphere;
}

void ReadShape(const nlohmann::json& object,
               EmitShape& shape,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kShapes[static_cast<size_t>(shape)];
    ReadField(object, "shape", name, path, issues);
    const auto* known = std::ranges::find(kShapes, name);

    if (known == std::end(kShapes))
    {
        issues.push_back(JsonError(path + "/shape", "unknown starting shape \"" + name +
                                                        "\" (expected point, box or sphere)"));
        return;
    }

    shape = static_cast<EmitShape>(known - std::begin(kShapes));
}

} // namespace

constexpr const char* kInputHelp[] = {
    "A 3D object the dots come off, all over its surface. Wire it into the Camera too, to see "
    "it.",
};

constexpr const char* kOutputHelp[] = {
    "The dots. Wire them into a Camera.",
};

constexpr NodeHelp kHelp{
    .what = "Glowing dots that drift and fade. Turn up Gravity to make them fall.",
    .next = "Wire it into a Camera to see them.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// Glowing dots in a 3D scene, for a Camera to see with everything else.
auto ParticlesDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Particles;
    def.jsonName = "particles";
    def.idPrefix = "particles";
    def.displayName = "Particles";
    def.help = kHelp;
    def.defaults = ParticlesParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Scene3D; };
    def.params = kParams;
    def.checkInGraph = CheckEmitFrom;

    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        if (!KnownShape(ParamsOf<ParticlesParams>(node).shape))
            errors.push_back({node.id, Label(node) + ": they start in a point, box or sphere."});

        CheckParamRanges(kParams, node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        object["shape"] = kShapes[static_cast<size_t>(ParamsOf<ParticlesParams>(node).shape)];
        WriteParams(kParams, node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        ReadShape(object, ParamsOf<ParticlesParams>(node).shape, path, issues);
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
