#pragma once

// What a Camera sees: its 3D objects, those it draws and those that light them, described and never drawn. Pure (no GL), so tests check it,
// and every way of drawing (triangles, and rays for the objects fields make) reads the same description.

#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gv::scene3d {

using Vec3 = std::array<float, 3>;
/// Where something is in the world, exact enough after flying for days: a float is off by 0.06 at 1e6.
using WorldPoint = std::array<double, 3>;
/// A 4 x 4 transform, column by column (as GL takes it).
using Matrix = std::array<float, 16>;
constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/// How an object's surface looks (MaterialUniforms.hpp draws it). The defaults are an object's with
/// no Material node on its way to the Camera.
struct Material
{
    Vec3 colour{0.8f, 0.8f, 0.8f};
    float glow{0.0f};  //!< How much of its colour it adds to the light falling on it.
    bool unlit{false}; //!< Lights leave it as it is.
    /// The node whose picture covers it, tinted by `colour`; empty: none. Whoever draws has the
    /// pictures, by this id (PictureTextures).
    std::string picture{};
    /// How many times the picture fits across and up its UVs.
    std::array<float, 2> tile{1.0f, 1.0f};
    std::array<float, 2> offset{0.0f, 0.0f}; //!< How far it's moved right and up, in pictures.

    auto operator==(const Material&) const -> bool = default;
};

/// Endless ground as high as a field is at each point of it: the field's x and y are its x and z. Coloured by
/// how high and how steep it is.
struct GroundSurface {
    float heightScale{1.0f}; //!< The height is the field's number times this.
    float ceiling{3.0f};     //!< The highest it reaches: cut off flat above.
    float low{-1.0f},
        high{1.0f}; //!< The heights its colour goes from `lowColour` to `highColour` over.
    Vec3 lowColour{0.25f, 0.4f, 0.15f};
    Vec3 highColour{0.9f, 0.9f, 0.95f};
    Vec3 steepColour{0.45f, 0.38f, 0.32f};
    float steepness{0.5f}; //!< How steep it must be for `steepColour`: 0 flat, 1 a cliff.

    auto operator==(const GroundSurface&) const -> bool = default;
};

/// The field that makes an object's surface, compiled when it's wired.
struct ObjectField {
    field::FieldProgram program;
    std::vector<float> uniforms; //!< Its settings' numbers this frame (field::UniformValues).
    float level{0.0f};           //!< The object fills the space where the field is below this.
    std::optional<GroundSurface> ground{}; //!< Set: it's the ground the field makes instead.

    auto operator==(const ObjectField&) const -> bool = default;
};

/// One 3D object the camera draws: its node's kind and settings, where it is and how it looks.
struct DrawnObject
{
    model::NodeType kind{model::NodeType::Box};
    std::string nodeId; //!< The same in several objects if it reaches the Camera by several ways.
    std::map<std::string, float> params; //!< Its settings this frame, Number wires applied, by ParamDef name.
    Matrix transform{kIdentity};         //!< From the object's own space to the world.
    Material material{};
    /// Set: rays find its surface (FieldSurfaces), not triangles.
    std::optional<ObjectField> field{};
    /// A Particles node's settings this frame: it's drawn as dots (ParticlesPass), not triangles.
    std::optional<model::ParticlesParams> particles{};

    auto operator==(const DrawnObject&) const -> bool = default;
};

/// How fast a point light weakens: at a distance d it leaves 1 / (1 + this * d * d) of its light.
constexpr float kPointFalloff = 0.05f;

/// One light on the objects: a 3D object that glows (NodeDef::glows), or the default sun.
struct SceneLight
{
    model::LightKind kind{model::LightKind::Sun};
    std::string nodeId; //!< Empty for the default light, used when none is wired.
    Vec3 colour{1.0f, 1.0f, 1.0f}; //!< Already times its brightness.
    Vec3 direction{0.0f, 1.0f, 0.0f}; //!< Sun: towards it, unit length.
    Vec3 position{0.0f, 0.0f, 0.0f};  //!< Point: where it is.

    auto operator==(const SceneLight&) const -> bool = default;
};

/// Where an object's own X, Y and Z point in the scene: unit length, each square to the others.
using Axes = std::array<WorldPoint, 3>;
constexpr Axes kSceneAxes{WorldPoint{1, 0, 0}, WorldPoint{0, 1, 0}, WorldPoint{0, 0, 1}};

/// What a camera can ride: a place in the world, and which way it's turned (Ride.hpp seats one).
struct Mount {
    WorldPoint middle{};
    Axes axes{kSceneAxes}; //!< The scene's own: it only carries, and turns nothing.

    auto operator==(const Mount&) const -> bool = default;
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
    float fog{0.0f};           //!< 0..1: how fast far things fade into the background.
    int shadowSteps{32};       //!< A shadow's most steps; 0: no shadows.
    float shadowSoftness{0.1f}; //!< 0..1
    int maxSteps{150};         //!< A ray's most steps to a field object.
    float maxDistance{200.0f}; //!< World units: how far rays look for field objects.
    /// The middle of what's wired into Look at; nullopt: it faces its own way (Aim.hpp aims).
    std::optional<WorldPoint> lookAt{};
    float lookAtAmount{1.0f}; //!< 0..1: from turn and tilt to facing lookAt.
    /// What's wired into Ride on; set: position, turn, tilt and the flight are measured from it.
    std::optional<Mount> ride{};
    float roll{0.0f}; //!< Degrees the picture's right side is up from level.

    auto operator==(const CameraView&) const -> bool = default;
};

/// A field a Particles node reads, compiled when it's wired: the one that pushes its dots
/// (ParticlePush.hpp), or the one that says where they start (ParticleLedger.hpp).
struct ParticleField {
    field::FieldProgram program{};
    std::vector<float> uniforms{}; //!< Its settings' numbers this frame (field::UniformValues).
    /// From the node's own space, where its dots are kept, to the scene, where the field is read.
    /// By the first way they reach the Camera, if there are several.
    Matrix place{kIdentity};

    auto operator==(const ParticleField&) const -> bool = default;
};

/// In place of how many of a node's dots are alive: none are, as its Where field lets none start.
constexpr int kNoParticleCanStart = -1;

/// A Particles node that a Scene draws: what starts and moves its dots this frame.
struct ParticleStream {
    std::string nodeId{};
    model::ParticlesParams settings{}; //!< Number wires applied.
    int burst{0};                      //!< How many start at once now, besides the flow.
    /// The 3D objects wired into Emit from, where they are now in the node's own space. Empty: the
    /// dots start in the settings' shape.
    std::vector<DrawnObject> emitsFrom{};
    std::optional<ParticleField> push{};  //!< Nullopt: no field pushes them.
    std::optional<ParticleField> where{}; //!< Nullopt: they start anywhere.

    auto operator==(const ParticleStream&) const -> bool = default;
};

/// The Number signals of the frames before this one, for what happens as one turns on.
struct EarlierSignals {
    const model::SignalValues* drawn{nullptr}; //!< The last frame drawn's; null: none, so nothing
                                               //!< turns on.
    /// Those of the ticks since then that were never drawn, oldest first.
    std::span<const model::SignalValues> missed{};
};

struct Scene
{
    CameraView camera;
    std::vector<DrawnObject> objects; //!< What it draws, in the Camera's input order.
    std::vector<ParticleStream> particles{}; //!< Its Particles nodes, each once.
    std::vector<SceneLight> lights;   //!< What glows, in input order; a default sun if nothing does.
    std::string surfacesGlsl;         //!< SurfacesGlsl of its field objects; empty without any.

    auto operator==(const Scene&) const -> bool = default;
};

/// What Camera `camera` of `graph` sees this frame: the 3D objects that reach it, straight or through
/// Transforms, Join objects and Materials, placed and painted by them and split into those it draws
/// and those that glow, their settings moved by their Number wires (`signals`:
/// model::EvaluateSignals). Objects made by fields after the model::kMaxCameraFieldObjects-th are
/// left out. `compiled`, an earlier Scene of the same graph, lends its compiled fields, so redoing a
/// scene each frame compiles nothing. A Particles node's burst comes from the times its wire turned
/// on since `earlier`.
auto SceneOf(const model::Graph& graph,
             const model::Node& camera,
             const model::SignalValues& signals = {},
             const Scene* compiled = nullptr,
             const EarlierSignals& earlier = {}) -> Scene;

/// The pictures on the objects of `scene` (Material::picture), each once, in object order.
auto PicturesOn(const Scene& scene) -> std::vector<std::string>;

/// The part of `graph` that SceneOf reads for `camera`: the Camera, the nodes whose objects reach it and the
/// fields that make them, the nodes wired into any of those (their Number wires) and those wires. SceneOf of it is SceneOf of `graph`, so a renderer
/// can keep it and redo the scene every frame without the whole graph.
auto CameraGraph(const model::Graph& graph, const model::Node& camera) -> model::Graph;

} // namespace gv::scene3d
