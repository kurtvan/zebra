#pragma once

// What a Camera sees: its shapes and lights, described and never drawn. Pure (no GL), so tests check it,
// and any way of drawing (triangles now, raymarching later) reads the same description.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace gv::scene3d {

using Vec3 = std::array<float, 3>;
/// A 4 x 4 transform, column by column (as GL takes it).
using Matrix = std::array<float, 16>;
constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/// How a shape's surface looks.
struct Material
{
    Vec3 colour{0.8f, 0.8f, 0.8f};

    auto operator==(const Material&) const -> bool = default;
};

/// One shape the camera sees: a shape node's kind and settings, where it is and how it looks.
struct ShapeInstance
{
    model::NodeType kind{model::NodeType::Box};
    std::string nodeId;
    std::map<std::string, float> params; //!< Its settings this frame, Number wires applied, by ParamDef name.
    Matrix transform{kIdentity};         //!< From the shape's own space to the world.
    Material material{};

    auto operator==(const ShapeInstance&) const -> bool = default;
};

struct SceneLight
{
    model::LightKind kind{model::LightKind::Sun};
    std::string nodeId; //!< Empty for the default light, used when none is wired.
    Vec3 colour{1.0f, 1.0f, 1.0f}; //!< Already times its brightness.
    Vec3 direction{0.0f, 1.0f, 0.0f}; //!< Sun: towards it, unit length.
    Vec3 position{0.0f, 0.0f, 0.0f};  //!< Point: where it is.

    auto operator==(const SceneLight&) const -> bool = default;
};

/// Where the camera is and how it looks, this frame.
struct CameraView
{
    Vec3 position{0.0f, 0.0f, 0.0f}; //!< Where it starts; flying (`speed`) is the renderer's to add.
    float turn{0.0f};                //!< Degrees, clockwise from looking along -z, seen from above.
    float tilt{0.0f};                //!< Degrees up.
    float fieldOfView{60.0f};        //!< Degrees, top to bottom.
    float speed{0.0f};               //!< World units a second, forward the way it looks.
    Vec3 background{0.0f, 0.0f, 0.0f};

    auto operator==(const CameraView&) const -> bool = default;
};

struct Scene
{
    CameraView camera;
    std::vector<ShapeInstance> shapes; //!< In the Camera's input order.
    std::vector<SceneLight> lights;    //!< In input order; a default sun if none is wired.

    auto operator==(const Scene&) const -> bool = default;
};

/// What Camera `camera` of `graph` sees this frame: the shapes and lights wired into it, their settings
/// moved by their Number wires (`signals`: model::EvaluateSignals).
auto SceneOf(const model::Graph& graph, const model::Node& camera, const model::SignalValues& signals = {}) -> Scene;

} // namespace gv::scene3d
