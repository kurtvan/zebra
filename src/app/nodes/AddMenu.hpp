#pragma once

// The right-click "Add" menu as data: its folders, the items it offers for a scene, the search that
// filters them, and the edit an item makes. AddMenuPopup draws it; no ImGui here, so
// tests/app/test_add_menu.cpp can check it.

#include "app/nodes/NodeUi.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gv::app {

/// The folders, in menu order. Unfiled comes last, as "Other".
auto AddMenuFolders() -> std::span<const AddFolder>;
/// The folder `folder` is a submenu of; nullopt: it's in the menu itself.
auto ParentAddFolder(AddFolder folder) -> std::optional<AddFolder>;
/// The folder's name in the menu ("Presets & shaders").
auto AddFolderName(AddFolder folder) -> const char*;
/// What kind of nodes are in the folder, in plain words.
auto AddFolderHelp(AddFolder folder) -> const char*;

/// One item of the Add menu, with the node type it adds.
struct AddEntry
{
    const NodeUi* ui{nullptr};
    const AddItem* item{nullptr};

    auto operator==(const AddEntry&) const -> bool = default;
};

/// Every item the menu offers for `graph` (those whose `available` allows it), folder by folder in
/// AddMenuFolders() order, then in NodeType and addItems order.
auto AddMenuEntries(const model::Graph& graph) -> std::vector<AddEntry>;
/// What the node `entry` adds is for.
auto HelpOf(const AddEntry& entry) -> model::NodeHelp;
/// The folders the menu shows for `entries`, in menu order: those with an entry. An empty one is hidden.
auto ShownAddFolders(std::span<const AddEntry> entries) -> std::vector<AddFolder>;

/// The entries matching `query` (ignoring case and spaces around it), best first: the item's name starting
/// with it, then a word of the name starting with it, then the name containing it, then the name and folder
/// together containing every word of it ("audio band"). Ties keep menu order. An empty query matches nothing.
auto SearchAddMenu(std::span<const AddEntry> entries, std::string_view query) -> std::vector<AddEntry>;

/// Adds the node `entry` is for to `graph`, at this place on the canvas: the edit both graphs make.
/// Returns its id.
auto AddEntryNode(model::Graph& graph, const AddEntry& entry, float x, float y) -> std::string;
/// What that's called for undo: "Add LFO".
auto AddLabel(const AddEntry& entry) -> std::string;

} // namespace gv::app
