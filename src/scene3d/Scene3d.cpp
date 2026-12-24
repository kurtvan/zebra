#include "scene3d/Scene3d.hpp"

#include "scene3d/FieldSurfaces.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <set>

namespace gv::scene3d {

namespace {

using model::Node;

auto Radians(float degrees) -> float
{
    return degrees * std::numbers::pi_v<float> / 180.0f;
}

auto LightOf(const Node& node) -> SceneLight
{
    const auto& params = model::ParamsOf<model::LightParams>(node);
    SceneLight light;
    light.kind = params.kind;
    light.nodeId = node.id;
    light.colour = {params.red * params.brightness, params.green * params.brightness, params.blue * params.brightness};
    const float turn = Radians(params.turn);
    const float tilt = Radians(params.tilt);
    light.direction = {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
    light.position = {params.x, params.y, params.z};
    return light;
}

/// The field wired into `node`, with this frame's numbers: `compiled`'s if it was compiled before. Nullopt
/// when nothing is wired in, or it doesn't compile.
auto FieldOf(const model::Graph& graph,
             const Node& node,
             const model::SignalValues& signals,
             const Scene* compiled) -> std::optional<ObjectField>
{
    const model::Wire* wire = graph.WireInto(node.id, 0);
    if (wire == nullptr)
        return std::nullopt;

    std::optional<ObjectField> field;
    if (compiled != nullptr)
    {
        const auto before = std::ranges::find(compiled->objects, node.id, &DrawnObject::nodeId);
        if (before != compiled->objects.end())
            field = before->field;
    }
    if (!field)
        field = ObjectField{field::Compile(graph, wire->fromNode, wire->fromOutput), {}};
    if (!field->program.error.empty())
        return std::nullopt;

    field->uniforms = field::UniformValues(field->program, graph, signals);
    return field;
}

/// `node`, its settings already moved by their wires, as an object to draw; nullopt for a Field shape with
/// no field.
auto DrawnObjectOf(const model::Graph& graph,
                   const Node& node,
                   const model::SignalValues& signals,
                   const Scene* compiled) -> std::optional<DrawnObject>
{
    DrawnObject drawn;
    drawn.kind = node.type;
    drawn.nodeId = node.id;
    for (const auto& param : model::ParamsFor(node))
        drawn.params[param.name] = param.get(node, param);

    if (node.type != model::NodeType::FieldShape)
        return drawn;

    drawn.field = FieldOf(graph, node, signals, compiled);
    if (!drawn.field)
        return std::nullopt;

    const auto& shape = model::ParamsOf<model::FieldShapeParams>(node);
    drawn.field->level = shape.level;
    drawn.material.colour = {shape.red, shape.green, shape.blue};
    return drawn;
}

auto CameraViewOf(const model::CameraParams& params) -> CameraView
{
    return {.position = {params.x, params.y, params.z},
            .turn = params.turn,
            .tilt = params.tilt,
            .fieldOfView = params.fieldOfView,
            .speed = params.speed,
            .background = {params.red, params.green, params.blue},
            .maxSteps = static_cast<int>(std::lround(params.maxSteps)),
            .maxDistance = params.maxDistance};
}

/// Whether `wire` carries a thing the Camera sees or what makes it, whose own inputs matter too: a 3D object
/// or a field. (A Number wire's value is worked out before, from the whole graph.)
auto CarriesObjectOrField(const model::Graph& graph, const model::Wire& wire) -> bool
{
    const Node* from = graph.Find(wire.fromNode);
    if (from == nullptr)
        return false;

    const auto kind = model::OutputKind(*from, wire.fromOutput);
    return kind == model::PortKind::Scene3D || kind == model::PortKind::Field;
}

} // namespace

auto SceneOf(const model::Graph& graph,
             const model::Node& camera,
             const model::SignalValues& signals,
             const Scene* compiled) -> Scene
{
    Scene scene;
    const Node seen = model::ModulatedNode(graph, camera, signals);
    const auto& params = model::ParamsOf<model::CameraParams>(seen);
    scene.camera = CameraViewOf(params);

    for (int slot = 0; slot < params.slots; ++slot)
    {
        const Node* from = graph.Upstream(camera.id, slot);
        if (from == nullptr || model::OutputKind(*from) != model::PortKind::Scene3D)
            continue;

        const Node object = model::ModulatedNode(graph, *from, signals);
        if (model::Def(object.type).glows)
            scene.lights.push_back(LightOf(object));
        else if (auto drawn = DrawnObjectOf(graph, object, signals, compiled))
            scene.objects.push_back(std::move(*drawn));
    }

    if (scene.lights.empty())
    {
        Node sun{.type = model::NodeType::Light, .params = model::LightParams{}};
        scene.lights.push_back(LightOf(sun));
    }

    scene.surfacesGlsl = compiled != nullptr ? compiled->surfacesGlsl : SurfacesGlsl(scene.objects);
    return scene;
}

auto CameraGraph(const model::Graph& graph, const model::Node& camera) -> model::Graph
{
    // Up from the Camera through its objects and their fields; then whatever else is wired into those.
    std::set<std::string> seen{camera.id};
    std::vector<std::string> toVisit{camera.id};
    while (!toVisit.empty())
    {
        const std::string node = std::move(toVisit.back());
        toVisit.pop_back();
        for (const auto& wire : graph.wires)
        {
            const bool leadsOn = wire.toNode == node && CarriesObjectOrField(graph, wire);
            if (leadsOn && seen.insert(wire.fromNode).second)
                toVisit.push_back(wire.fromNode);
        }
    }

    model::Graph part;
    std::set<std::string> kept = seen;
    for (const auto& wire : graph.wires)
    {
        if (!seen.contains(wire.toNode))
            continue;

        part.wires.push_back(wire);
        kept.insert(wire.fromNode);
    }
    std::ranges::copy_if(graph.nodes, std::back_inserter(part.nodes),
                         [&](const Node& node) { return kept.contains(node.id); });
    return part;
}

} // namespace gv::scene3d
