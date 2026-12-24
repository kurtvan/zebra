// Where each node's own picture is in what a scene draws, for the canvas's previews: a node shows
// what it outputs at its point in the chain, never a later step. Pure: no GL.
#pragma once

#include "engine/NodePictures.hpp"
#include "engine/RenderPlan.hpp"

#include <map>
#include <string>

namespace gv::engine {

/// Node id -> the id of the node whose drawing is its picture, or kFinishedPicture.
using PictureSources = std::map<std::string, std::string>;

/// The nodes of `graph` (with no groups) that have a picture while `program` draws it with
/// `selection`. A node the program draws is its own source. A switcher's is what the input that
/// passes makes, unless the program draws the switcher itself. A node that isn't drawn now isn't
/// there.
auto PictureSourcesOf(const RenderProgram& program,
                      const model::Graph& graph,
                      const SwitcherSelection& selection) -> PictureSources;

} // namespace gv::engine
