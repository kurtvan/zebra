#pragma once

// A node's rows and pins for the 3D node graph (graphview/SceneBlocks.hpp), from what today's
// canvas shows on it: its outputs, and the controls of its NodeUi. ReadSceneBlocks.cpp puts them
// on blocks.

#include "app/LevelContext.hpp"
#include "app/WireEdits.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/SceneBlocks.hpp"

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gv::app {

/// What rows are read from. It points into the context's graph.
struct LevelReading {
    LevelContext& context;
    const model::SignalValues& signals; //!< The context's Signals(), worked out once.
    /// The wires into each node, by its id: a big scene asks for them often.
    std::unordered_map<std::string_view, std::vector<const model::Wire*>> wiresInto{};
    bool leavesRoomForControls{false}; //!< BlockScreens::leaveRoomForControls.
    bool hidesSliders{false};          //!< BlockScreens::hideSliders.
};

auto ReadLevelWith(LevelContext& context, const model::SignalValues& signals) -> LevelReading;

auto WireKindOf(model::PortKind kind) -> graphview::Carries;

// Pins' ids. A setting's and an output's go by name, so they stay when others come and go.

auto InputPinId(int input, const std::string& texture) -> std::string;
auto SettingPinId(const std::string& param) -> std::string;
auto OutputPinId(const model::OutputDef& output) -> std::string;
/// The pin `wire` goes into, on `to`.
auto PinIdInto(const model::Node& to, const model::Wire& wire) -> std::string;

/// The pin of `node` with this id. Nullopt: it has none now.
auto FindPin(const model::Node& node, const std::string& id, bool isInput)
    -> std::optional<WireEnd>;

/// BlockRow::id of the row `control` makes on `node`.
auto RowIdOf(const model::Node& node, const Control& control) -> std::string;

/// The heading that row `id` is, or the colour, which opens as one. Nullopt: it's another row.
auto HeadingOfRow(const std::string& id) -> std::optional<std::string>;
/// Has no block's own button for hiding its sliders be pressed any more. `openFolds`: the open
/// headings, whose names end in the heading's.
void ForgetSlidersButtons(std::set<std::string>& openFolds);

/// graphview::Block::width: more than usual for the types whose own controls need it, 0 for others.
auto BlockWidthOf(model::NodeType type) -> float;

/// Every row `node` has now, top to bottom. Its pins have no wires yet.
auto ReadRows(const model::Node& node, const LevelReading& level)
    -> std::vector<graphview::BlockRow>;

} // namespace gv::app
