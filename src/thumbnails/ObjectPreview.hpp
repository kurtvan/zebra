#pragma once

// A 3D object node's preview: what a Camera wired to it alone would see. Its objects as the Camera
// reads them (scene3d::SceneOf), framed to fit (scene3d/Framing.hpp), with the Camera's own default
// sun if none of them glows. Pure; ObjectPreviewPainter draws it.

#include "model/Graph.hpp"
#include "scene3d/CopiedDots.hpp"
#include "scene3d/Framing.hpp"
#include "scene3d/MaterialUniforms.hpp"
#include "scene3d/Scene3d.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// An object preview's size in pixels: 16:9, as big as the picture nodes' (engine::NodePictures).
constexpr int kObjectPreviewWidth = 256;
constexpr int kObjectPreviewHeight = 144;

/// Degrees a second that an object turns while the pointer is over its node.
constexpr float kObjectTurnSpeed = 30.0f;

/// One object preview to draw.
struct ObjectPreviewJob {
    std::string key; //!< PreviewKey.
    scene3d::Scene scene;
    float turn{0.0f}; //!< Degrees round from where a still is seen from.
    scene3d::DotsByNode dots{}; //!< Its Particles nodes' dots.
    scene3d::PictureTextures pictures{}; //!< What its Materials show, kObjectPreviewWidth x Height.
};

/// The part of `flat`, a graph without groups, that `node`'s objects are made from, with a Camera
/// that sees them. A Material has a plain Sphere wired into it in place of its objects.
auto PartForObjectPreview(const model::Graph& flat, const std::string& node) -> model::Graph;

/// What the Camera of `part` (PartForObjectPreview) sees this frame, its Number wires' values in
/// `signals`; `compiled` is as SceneOf's. Lights on their own light a plain sphere. Its particles
/// are those there are `dots` of: only the live show has any. Nullopt: there's nothing to see, or
/// far too much.
auto SceneForObjectPreview(const model::Graph& part,
                           const model::SignalValues& signals,
                           const scene3d::Scene* compiled,
                           const scene3d::DotsByNode& dots = {}) -> std::optional<scene3d::Scene>;

/// Where some of each Particles node's dots are, in its own space, by node.
using DotPlaces = std::map<std::string, std::vector<scene3d::Vec3>>;

/// The ball round what `scene` draws, its particles known by `places`; nullopt if that's nothing.
auto BallAroundAll(const scene3d::Scene& scene, const DotPlaces& places)
    -> std::optional<scene3d::Ball>;

/// `job`'s scene, framed to show `ball`; as it is, if there's none.
auto FramedScene(ObjectPreviewJob job, const std::optional<scene3d::Ball>& ball) -> scene3d::Scene;
/// `job`'s scene, framed to show everything but its particles. The renderer does this on its own
/// thread, so looking for where a field's shape is never costs the editor.
auto FramedScene(ObjectPreviewJob job) -> scene3d::Scene;

} // namespace gv::thumbnails
