// The colours a node has: which of its settings make up each (NodeDef::colours), and reading and
// changing one as a whole. The editor shows a colour as one thing, and never asks how it's kept.
#pragma once

#include "model/Colour.hpp"
#include "model/Graph.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gv::model {

/// A colour of one node. Its settings go by their index in ParamsFor(node).
struct NodeColour {
    std::string name;    //!< ColourDef::name: unique in the node. "ramp 2" for one of a list.
    std::string label;   //!< "Sky"
    std::string tooltip; //!< What has this colour.
    std::string undo;    //!< "Change Raymarch Sky"
    /// Its red, green and blue. For one that's only a hue, that, and then nothing (-1).
    std::array<int, 3> channels{-1, -1, -1};
    bool isOnlyHue{false}; //!< Its strength and light aren't settings of the node.
    int brightness{-1};    //!< What takes it past white (a Light's Brightness). -1: nothing does.
    int opacity{-1};       //!< How little shows through. -1: it's never see-through.
    int inList{-1};        //!< Which of ColourListDef's it is. -1: it's made of settings.
};

/// Every colour `node` has now, in the order its type declares them.
auto ColoursOf(const Node& node) -> std::vector<NodeColour>;
/// The colour of `node` called `name`. Nullopt: it has none, or not any more.
auto FindColour(const Node& node, const std::string& name) -> std::optional<NodeColour>;

/// `colour` as `node`'s settings have it. One that's only a hue is that at its fullest.
auto ReadColour(const Node& node, const NodeColour& colour) -> Rgb;
/// Sets `colour` of `node` to `value`, but only its `changed` channels. For one that's only a hue,
/// grey changes nothing.
void WriteColour(Node& node,
                 const NodeColour& colour,
                 const Rgb& value,
                 const Channels& changed = kEveryChannel);

/// Which channels of `colour` have no wire into them, so they're the picker's to set. For one
/// that's only a hue, all or none.
auto UnwiredChannels(const Graph& graph, const Node& node, const NodeColour& colour) -> Channels;

/// The colours the nodes of `scene` have, also in its groups: each once, in the nodes' order, and
/// `most` at most. Not those that are only a hue.
auto ColoursInScene(const Graph& scene, size_t most) -> std::vector<Rgb>;

} // namespace gv::model
