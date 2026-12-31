#pragma once

// The Library pane's logic, without ImGui: the query its controls build, its folder tree, and the node a dropped
// file makes. The Shell draws it.

#include "library/Library.hpp"

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace gv::model {
struct Performance;
}

namespace gv::library {

/// The pane's one filter besides the type chips: everything, or one of its lists.
enum class PaneFilter
{
    All,
    Favourites,
    Recent, //!< Recently used.
    InShow, //!< In this show.
};

/// What the pane's toolbar and folder tree are set to.
struct PaneControls
{
    std::string text;
    std::set<std::string> chips; //!< Type chips switched on (MediaType ids); none: every type.
    PaneFilter filter{PaneFilter::All};
    bool hideBroken{false};
    std::string folder; //!< The library folder chosen in the tree (its id); empty: all folders.
    std::string category;
    std::string subcategory;
};

/// The query the pane's controls ask for.
auto PaneQuery(const PaneControls& controls) -> Query;

/// One row of the pane's folder tree.
struct PaneRow
{
    std::string folder; //!< Library folder id; empty with depth 0 ("Everything").
    std::string category;
    std::string subcategory;
    int depth{0}; //!< 0: everything, 1: a library folder, 2: a category, 3: a subcategory.
    int count{0}; //!< Items of `types` in it and below.

    auto operator==(const PaneRow&) const -> bool = default;
};

/// What the tree calls the shaders shipped with the app.
inline constexpr const char* kBuiltInFolderName = "Zebra shaders";

/// The name the tree shows for library folder `folder` (an id): kBuiltInFolderName for the
/// built-in shaders folder `builtIn`, otherwise the folder's own name.
auto FolderName(const std::string& folder, const std::filesystem::path& builtIn) -> std::string;

/// The tree: "Everything", each library folder, the categories of the open folder, and the subcategories of
/// the open category. Counts only items of `types` (empty: all types).
auto PaneRows(const Library& library, const std::set<std::string>& types, const std::string& openFolder, const std::string& openCategory)
    -> std::vector<PaneRow>;

/// The open show's files that aren't in the library (outside its folders, or missing), as items to list with
/// the "In this show" filter, with `missing` set for files that aren't there.
auto OutsideItems(const std::vector<ShowFile>& files, const std::set<std::string>& types) -> std::vector<MediaItem>;

/// The facts the list view shows for `item`, by its type: a preset's author, a video's length ("1:05"), a
/// shader's kind.
auto ItemFacts(const MediaItem& item) -> std::string;

/// The right-click menu's favourite item for `id`.
auto FavouriteLabel(const Favourites& favourites, const std::string& id) -> const char*;

/// Adds the node a drop of `file` makes (by its media type) to scene `scene` at (x, y): a preset node, a Video
/// node playing it, an ISF shader node, or an Image node for a picture. Returns its id; empty if nothing
/// takes the file's extension or the scene doesn't exist.
auto AddMediaNode(model::Performance& performance, int scene, float x, float y, const std::filesystem::path& file) -> std::string;

/// The same in one graph: a scene's, or a group's inside.
auto AddMediaNode(model::Graph& graph, float x, float y, const std::filesystem::path& file)
    -> std::string;

/// Points node `node` of scene `scene` at `file` if it's the node `file`'s media type makes. False otherwise.
auto UseMediaFile(model::Performance& performance, int scene, const std::string& node, const std::filesystem::path& file) -> bool;
/// The same in one graph.
auto UseMediaFile(model::Graph& graph, const std::string& node, const std::filesystem::path& file)
    -> bool;

} // namespace gv::library
