#pragma once

// Where a wire of the 3D graph really starts: the node and output that make what it carries, also
// through groups, and so what's in it just now. Graph3DWireLabels shows that. No Dear ImGui.

#include "app/WireLabels.hpp"
#include "graphview/Wishes.hpp"
#include "model/Graph.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// An output of an ordinary node.
struct WireSource {
    const model::Node* node{nullptr}; //!< In the scene it was found in.
    std::string id{};                 //!< The node's, as the engine plays it.
    int output{0};
};

/// What makes what the output `from` gives. Nullopt: nothing, or `from` is a pin of a group inside
/// another, which gets it from that one's own pin. `flat`: FlattenGroups of the scene, or empty if
/// it has no groups.
auto FindWireSource(const model::Graph& scene,
                    const model::FlatGraph& flat,
                    const graphview::PinName& from) -> std::optional<WireSource>;

/// A Number output's last few seconds, the newest last, by the node's id as the engine plays it.
using RecentValues = std::function<std::vector<float>(const std::string& node, int output)>;

/// The scene's values just now.
struct ValuesNow {
    const model::SignalValues& signals; //!< NodeContext::Signals.
    const model::SignalValues& levels;  //!< SignalInputs::levels.
    const RecentValues& recentOf;       //!< Empty: there are none.
    bool hasPictures{true};             //!< Previews are on.
};

/// What `source` gives now.
auto ReadContents(const WireSource& source, const ValuesNow& now) -> WireContents;

} // namespace gv::app
