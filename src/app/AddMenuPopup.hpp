#pragma once

// The right-click Add menu on the screen, for both graphs: type to search, or browse its folders.
// What's in it is nodes/AddMenu.hpp. GraphEditorCreate.cpp and Graph3DAdding.cpp have one each.

#include "app/nodes/AddMenu.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::app {

class AddMenuPopup
{
public:
    /// Opens it at the pointer. Call it in the same window as Draw: Dear ImGui tells popups apart
    /// by that.
    static void Open();
    /// Closes it if it's open. Call it in the same place too.
    static void Close();
    /// Draws it while it's open, with what `graph` can have. Returns the item that was picked.
    auto Draw(const model::Graph& graph) -> std::optional<AddEntry>;

private:
    /// Returns whether Enter was pressed in it.
    auto DrawSearchField() -> bool;
    auto DrawFound(const std::vector<AddEntry>& entries, bool isEntered) -> std::optional<AddEntry>;
    /// The folders inside `parent`, or those of the menu itself, each a submenu.
    static auto DrawFolders(const std::vector<AddEntry>& entries,
                            std::optional<AddFolder> parent = std::nullopt)
        -> std::optional<AddEntry>;
    static auto DrawItems(const std::vector<AddEntry>& entries, AddFolder folder)
        -> std::optional<AddEntry>;

    std::string m_search{}; //!< What's typed: the menu lists the items matching it.
    int m_selected{0};      //!< The one Enter picks. The arrow keys move it.
};

} // namespace gv::app
