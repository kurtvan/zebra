// Where each node's own picture is in what a scene draws, for the canvas's previews: a node shows
// what it outputs at its point in the chain, never a later step. Pure: no GL.
#pragma once

#include "engine/NodePictures.hpp"
#include "engine/RenderPlan.hpp"

#include <map>
#include <optional>
#include <string>

namespace gv::engine {

/// Node id -> the id of the node whose drawing is its picture, or kFinishedPicture.
using PictureSources = std::map<std::string, std::string>;

/// The node id a picture from the outgoing side of a fade is kept under, beside `node`'s own.
auto FadingFrom(const std::string& node) -> std::string;

/// The two sides of a preset fade as one: `outgoing`'s are asked of the instance going out. A node
/// both draw (the switcher, and what's after it) also has its outgoing picture, by FadingFrom.
auto BothSides(PictureSources incoming, const PictureSources& outgoing) -> PictureSources;

/// `source` without its mark, if BothSides marked it as the outgoing side's.
auto OutgoingSourceOf(const std::string& source) -> std::optional<std::string>;

/// The nodes of `graph` (with no groups) that have a picture while `program` draws it with
/// `selection`. A node the program draws is its own source. A switcher's is what the input that
/// passes makes, unless the program draws the switcher itself. A node that isn't drawn now isn't
/// there.
auto PictureSourcesOf(const RenderProgram& program,
                      const model::Graph& graph,
                      const SwitcherSelection& selection) -> PictureSources;

} // namespace gv::engine
