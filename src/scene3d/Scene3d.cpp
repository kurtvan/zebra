#include "scene3d/Scene3d.hpp"

#include <cmath>
#include <numbers>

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

} // namespace

auto SceneOf(const model::Graph& graph, const model::Node& camera, const model::SignalValues& signals) -> Scene
{
    Scene scene;
    const Node seen = model::ModulatedNode(graph, camera, signals);
    const auto& params = model::ParamsOf<model::CameraParams>(seen);
    scene.camera = {{params.x, params.y, params.z}, params.turn, params.tilt, params.fieldOfView, params.speed, {params.red, params.green, params.blue}};

    for (int slot = 0; slot < params.slots; ++slot)
    {
        if (const Node* from = graph.Upstream(camera.id, model::CameraShapeInput(slot)); from != nullptr && model::OutputKind(*from) == model::PortKind::Scene3D && !model::Def(from->type).light)
        {
            const Node shape = model::ModulatedNode(graph, *from, signals);
            ShapeInstance instance{shape.type, shape.id};
            for (const auto& param : model::ParamsFor(shape))
                instance.params[param.name] = param.get(shape, param);
            scene.shapes.push_back(std::move(instance));
        }
    }
    for (int slot = 0; slot < params.slots; ++slot)
    {
        if (const Node* from = graph.Upstream(camera.id, model::CameraLightInput(slot)); from != nullptr && from->type == model::NodeType::Light)
            scene.lights.push_back(LightOf(model::ModulatedNode(graph, *from, signals)));
    }
    if (scene.lights.empty())
    {
        Node sun{.type = model::NodeType::Light, .params = model::LightParams{}};
        scene.lights.push_back(LightOf(sun));
    }
    return scene;
}

} // namespace gv::scene3d
