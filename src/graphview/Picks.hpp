#pragma once

// What's picked in the graph: nodes, or wires, but never both, and all on one level. Hands has it,
// and what's done with the picked goes to all of them. Pure.

#include "graphview/Places.hpp"
#include "graphview/Wishes.hpp"

#include <vector>

namespace gv::graphview {

struct Picks {
    std::vector<Picked> nodes{};  //!< In the order they were picked.
    std::vector<PinName> wires{}; //!< By the inputs they go into, also of wires that are gone.

    auto IsEmpty() const -> bool
    {
        return nodes.empty() && wires.empty();
    }
    auto Has(const Picked& node) const -> bool;
    auto Has(const PinName& wire) const -> bool;

    auto operator==(const Picks&) const -> bool = default;
};

/// `picks` with this one added, or taken away if it was there. What can't be picked along with it
/// goes.
auto Toggled(const Graph& graph, Picks picks, const Picked& node) -> Picks;
auto Toggled(Picks picks, const PinName& wire) -> Picks;

/// `picks` with `more` added.
auto Joined(const Graph& graph, Picks picks, const Picks& more) -> Picks;

/// The same in `now`, another frame's graph, without the nodes that are gone.
auto FindAgain(const Graph& was, const Picks& picks, const Graph& now) -> Picks;

} // namespace gv::graphview
