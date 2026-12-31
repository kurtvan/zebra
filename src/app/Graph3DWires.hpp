#pragma once

// Wires in the 3D graph: what a wish about one does to the show, through the 2D graph's own edits
// (WireEdits.hpp), and what a wire in hand is told on its way. Graph3DPane has a Graph3DWires.

#include "app/WireEdits.hpp"
#include "graphview/Hands.hpp"

#include <map>
#include <optional>
#include <string>

namespace gv::app {

/// The wire that goes into `pin`. Null: none does, or it's a group's own.
auto WireInto(const model::Graph& scene, const graphview::PinName& pin) -> const model::Wire*;

/// What `wish` does to the graph of the scene `scene`. Refused, if a group's own pins are in it.
/// Nullopt: a pin or the wire has gone, or it isn't about a wire.
auto WireEditFor(const graphview::Wish& wish, const model::Graph& scene) -> std::optional<WireEdit>;

/// What's said at the pointer about the wire in `hands`: why the pin it's over won't have it, or
/// that letting go disconnects it. Empty: nothing needs saying.
auto WordsForWire(const graphview::Hands& hands, const model::Graph& scene) -> std::string;

class Graph3DWires
{
public:
    /// Shows those words, and has the pins stand out that would take the wire in hand. Trying them
    /// all is a lot of work in a big scene, so it's spread over frames, `mostMs` in each.
    void Guide(graphview::Hands& hands, const model::Graph& scene, double mostMs = 4.0);

private:
    void MarkTakers(graphview::Hands& hands, const model::Graph& scene, double mostMs);

    std::optional<model::Graph> m_triedOn{}; //!< Nullopt: there was no wire in hand.
    std::map<std::string, bool> m_takes{};   //!< Those tried so far, by node and pin id.
};

} // namespace gv::app
