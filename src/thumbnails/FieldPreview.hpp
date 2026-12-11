#pragma once

// A field node's preview: what to draw (its compiled function and this frame's settings) and the
// greyscale it's drawn in, black to white over the field's own range in the preview's window. Pure;
// PreviewRenderer draws it.

#include "field/FieldCompiler.hpp"

#include <map>
#include <span>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// Every node preview's size, in pixels: 16:9, like the Library's tiles.
constexpr int kPreviewWidth = 128;
constexpr int kPreviewHeight = 72;

/// One field preview to draw. Its window spans -1..1 bottom to top, centred on 0, as a Draw field
/// at scale 1 does. A 3D field shows its slice z = 0.
struct FieldPreviewJob {
    std::string key; //!< PreviewKey.
    /// field::FunctionGlsl named "gvField": the same patch gives the same text. Settings are
    /// uniforms, so moving one never changes it.
    std::string function;
    field::FieldProgram program; //!< What `function` was written from, for FieldPreviewRange.
    std::vector<float> uniforms; //!< field::UniformValues, this frame.
    float black{0.0f};           //!< The value drawn black,
    float white{1.0f};           //!< and white (WithRange sets both).
};

/// `job` with its black and white set from FieldPreviewRange. The renderer does this on its own
/// thread, so sampling the field never costs the editor.
auto WithRange(FieldPreviewJob job) -> FieldPreviewJob;

/// Every node of a graph by id, its settings as Number wires move them this frame.
using NodesById = std::map<std::string, model::Node>;

/// `graph`'s nodes by id, with `signals` applied to the ones with Number wires in (none applied
/// when `signals` is empty). Made once a frame, so each preview's uniforms cost a lookup each,
/// not a walk of the graph's wires (field::UniformValues): a long patch stays quick.
auto NodesWithSignals(const model::Graph& graph, const model::SignalValues& signals) -> NodesById;

/// field::UniformValues, read from `nodes` (NodesWithSignals).
auto UniformsOf(const field::FieldProgram& program, const NodesById& nodes) -> std::vector<float>;

/// The values a field takes over the preview's window, lowest and highest, sampled on a coarse
/// grid. A field that's the same everywhere spans 0..1 or wider, so 0 is black and 1 is white.
auto FieldPreviewRange(const field::FieldProgram& program, std::span<const float> uniforms)
    -> std::pair<float, float>;

/// The preview of `program` (compiled, and written as `function`) with this frame's `uniforms`,
/// before its range is known.
auto MakeFieldPreviewJob(const std::string& key,
                         const field::FieldProgram& program,
                         const std::string& function,
                         std::vector<float> uniforms) -> FieldPreviewJob;

} // namespace gv::thumbnails
