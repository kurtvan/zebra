#pragma once

// A 3D View's graph compiled to one fragment shader: pure text, no GL, so it can be tested and cached.
//
// 3D scenes are raymarched signed distance fields. Each 3D node wired into the View becomes a GLSL function
// (a shape's distance, Shape<k>), composed by the wires into Scene(); the camera and the lighting, fog, sky
// and water around it follow the reference shader examples/isf/endless-terrain.fs.
//
// Every param of those nodes is a uniform, so moving a slider (or a Number wire moving it) changes only
// uniform values; only a change of what's wired (or of a node's type) changes the text. Uniforms are named
// by the node's place in the scene, not its id, so the same scene in two shows gives the same text.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <string>
#include <vector>

namespace gv::scene3d {

constexpr float kUnitsPerSpeed = 2.5f; //!< World units travelled per second at Travel speed 1.
constexpr float kTileLength = 64.0f;   //!< World units per tile of the endless path (the uTile uniform).

/// The uniforms every scene shader has, set by the renderer each frame:
/// - RENDERSIZE (vec2): the picture's size in pixels.
/// - uTile (float): the camera's tile along its path, a whole number (0 while looping).
/// - uDistance (float): how far into its tile (or its loop) the camera is, in world units.
/// - uPeriod (float): the loop's length in world units (a multiple of 4), or 0 for endless.
constexpr const char* kFrameUniforms[] = {"RENDERSIZE", "uTile", "uDistance", "uPeriod"};

/// One float uniform of a scene shader: where its value comes from.
struct ShaderUniform
{
    std::string name;   //!< "u0_height"
    std::string nodeId; //!< The node whose param it is.
    std::string param;  //!< The param's name (model::ParamDef::name).

    auto operator==(const ShaderUniform&) const -> bool = default;
};

struct SceneShader
{
    std::string text;                    //!< A complete GLSL 4.1 fragment shader, writing `fragColor`.
    std::vector<ShaderUniform> uniforms; //!< Every param of every node in the scene, in the order declared.
};

/// The shader for 3D View `view` of `graph`: its Shape input's shape (none: just the sky) seen through its
/// Camera input's camera (none: a Camera with default settings). Deterministic: the same wiring gives the
/// same text, whatever the settings.
auto GenerateShader(const model::Graph& graph, const model::Node& view) -> SceneShader;

/// Each of `shader`'s uniforms' values this frame: its node's param, moved by its Number wire (`signals`,
/// model::ModulatedNode). A uniform whose node or param is gone is 0.
auto UniformValues(const model::Graph& graph, const SceneShader& shader, const model::SignalValues& signals) -> std::vector<float>;

} // namespace gv::scene3d
