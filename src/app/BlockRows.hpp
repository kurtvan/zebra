#pragma once

// A node's rows and pins for the 3D node graph (graphview/SceneBlocks.hpp), from what today's
// canvas shows on it: its outputs, and the controls of its NodeUi. ReadSceneBlocks.cpp puts them
// on blocks.

#include "app/LevelContext.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/SceneBlocks.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gv::app {

/// Settings inside a group that a wire outside moves through the group's own sliders: the inner
/// node and its param's name -> the value now (nullopt: the wire carries nothing).
using SettingsMovedFromOutside =
    std::map<std::pair<std::string, std::string>, std::optional<double>>;

/// What the rows on one level are read from. It points into the context's graph.
struct LevelReading {
    LevelContext& context;
    const model::SignalValues& signals; //!< The context's Signals(), worked out once.
    const SettingsMovedFromOutside& moved;
    /// The wires into each node, by its id: a big scene asks for them often.
    std::unordered_map<std::string_view, std::vector<const model::Wire*>> wiresInto{};
};

auto ReadLevelWith(LevelContext& context,
                   const model::SignalValues& signals,
                   const SettingsMovedFromOutside& moved) -> LevelReading;

auto WireKindOf(model::PortKind kind) -> graphview::WireKind;

// Pins' ids. A setting's and an output's go by name, so they stay when others come and go.

auto InputPinId(int input, const std::string& texture) -> std::string;
auto SettingPinId(const std::string& param) -> std::string;
auto OutputPinId(const model::OutputDef& output) -> std::string;
/// The pin `wire` goes into, on `to`.
auto PinIdInto(const model::Node& to, const model::Wire& wire) -> std::string;

/// The row of `node`'s param `param`, whether or not today's canvas shows it now.
auto ReadParamRow(const model::Node& node, int param, const LevelReading& level)
    -> graphview::BlockRow;

/// Every row `node` has now, top to bottom. Its pins have no wires yet.
auto ReadRows(const model::Node& node, const LevelReading& level)
    -> std::vector<graphview::BlockRow>;

} // namespace gv::app
