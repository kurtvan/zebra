#include "library/LibraryPane.hpp"

#include "model/Document.hpp"
#include "model/Performance.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>

namespace gv::library {

auto PaneQuery(const PaneControls& controls) -> Query
{
    Query query;
    query.text = controls.text;
    query.types = controls.chips;
    query.hideBroken = controls.hideBroken;
    query.favouritesOnly = controls.filter == PaneFilter::Favourites;
    query.recentOnly = controls.filter == PaneFilter::Recent;
    query.inShowOnly = controls.filter == PaneFilter::InShow;
    query.folder = controls.folder;
    if (!controls.folder.empty()) // categories are per folder
    {
        query.category = controls.category;
        query.subcategory = controls.category.empty() ? std::string() : controls.subcategory;
    }
    return query;
}

auto FolderName(const std::string& folder, const std::filesystem::path& builtIn) -> std::string
{
    if (folder == IdForFile(builtIn))
        return kBuiltInFolderName;

    return std::filesystem::path(folder).filename().string();
}

auto PaneRows(const Library& library, const std::set<std::string>& types, const std::string& openFolder, const std::string& openCategory)
    -> std::vector<PaneRow>
{
    std::map<std::string, int> folderCounts;
    std::map<std::string, std::map<std::string, int>> categories; // of the open folder: category -> subcategory -> count
    int total = 0;
    for (const auto& item : library.Items())
    {
        if (!types.empty() && types.count(item.type) == 0)
            continue;
        const std::string folder = item.id.substr(0, item.id.size() - std::min(item.id.size(), item.relative.size() + 1)); // its library folder
        total++;
        folderCounts[folder]++;
        if (folder == openFolder && !item.category.empty())
        {
            auto& category = categories[item.category];
            category[""]++;
            if (item.category == openCategory && !item.subcategory.empty())
                category[item.subcategory]++;
        }
    }
    std::vector<PaneRow> rows{{{}, {}, {}, 0, total}};
    for (const auto& path : library.Folders())
    {
        const std::string folder = IdForFile(path);
        rows.push_back({folder, {}, {}, 1, folderCounts[folder]});
        if (folder != openFolder)
            continue;
        for (const auto& [category, subcategories] : categories)
        {
            for (const auto& [subcategory, count] : subcategories)
                rows.push_back({folder, category, subcategory, subcategory.empty() ? 2 : 3, count});
        }
    }
    return rows;
}

auto OutsideItems(const std::vector<ShowFile>& files, const std::set<std::string>& types) -> std::vector<MediaItem>
{
    std::vector<MediaItem> items;
    for (const auto& file : files)
    {
        if (file.item != nullptr || file.type.empty() || (!types.empty() && types.count(file.type) == 0))
            continue;
        MediaItem item;
        item.id = file.id;
        item.type = file.type;
        item.name = file.path.stem().string();
        item.relative = file.path.filename().string();
        item.missing = file.missing;
        items.push_back(std::move(item));
    }
    return items;
}

auto ItemFacts(const MediaItem& item) -> std::string
{
    if (item.type == kVideoType && item.seconds > 0.0)
    {
        const int seconds = static_cast<int>(item.seconds + 0.5);
        return std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
    }
    if (item.type == kShaderType)
        return item.kind;
    return item.author;
}

auto FavouriteLabel(const Favourites& favourites, const std::string& id) -> const char*
{
    return favourites.Contains(id) ? "Remove from Favourites" : "Add to Favourites";
}

namespace {

/// True if `file` has one of the extensions an Image node reads, in any case.
auto IsImageFile(const std::filesystem::path& file) -> bool
{
    std::string extension = file.extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    return std::ranges::any_of(model::kImageExtensions, [&](const char* known) {
        return extension == std::string(".") + known;
    });
}

/// The node a drop of `file` makes: its media type's, or an Image for a picture (the library
/// doesn't list images, but Finder drops them).
auto NodeFor(const std::filesystem::path& file) -> std::optional<model::NodeType>
{
    const auto types = MediaTypes();
    const MediaType* type = TypeOfFile(file, types);

    if (type != nullptr)
        return type->node;

    if (IsImageFile(file))
        return model::NodeType::Image;

    return std::nullopt;
}

/// Points `node` (of the type `file` makes) at `file`.
void Point(model::Node& node, const std::filesystem::path& file)
{
    switch (node.type)
    {
        case model::NodeType::MilkdropPreset:
            model::ParamsOf<model::MilkdropPresetParams>(node).path = file;
            break;
        case model::NodeType::IsfShader:
            model::ParamsOf<model::IsfShaderParams>(node).path = file;
            break;
        case model::NodeType::VideoSource:
        {
            auto& source = model::ParamsOf<model::VideoSourceParams>(node).source;
            source.type = model::VideoSourceType::File;
            source.path = file;
            break;
        }
        case model::NodeType::Image:
            model::ParamsOf<model::ImageParams>(node).path = file;
            break;
        default:
            break;
    }
}

} // namespace

auto AddMediaNode(model::Performance& performance,
                  int scene,
                  float x,
                  float y,
                  const std::filesystem::path& file) -> std::string
{
    if (scene < 0 || scene >= static_cast<int>(performance.scenes.size()))
        return {};

    return AddMediaNode(performance.scenes[static_cast<size_t>(scene)].graph, x, y, file);
}

auto AddMediaNode(model::Graph& graph, float x, float y, const std::filesystem::path& file)
    -> std::string
{
    const auto type = NodeFor(file);
    if (!type)
        return {};
    if (*type == model::NodeType::MilkdropPreset)
        return model::AddPreset(graph, x, y, file); // wired to the scene's audio

    const std::string id = model::AddNode(graph, *type, x, y);
    Point(*graph.Find(id), file);
    return id;
}

auto UseMediaFile(model::Performance& performance,
                  int scene,
                  const std::string& node,
                  const std::filesystem::path& file) -> bool
{
    if (scene < 0 || scene >= static_cast<int>(performance.scenes.size()))
        return false;

    return UseMediaFile(performance.scenes[static_cast<size_t>(scene)].graph, node, file);
}

auto UseMediaFile(model::Graph& graph, const std::string& node, const std::filesystem::path& file)
    -> bool
{
    const auto type = NodeFor(file);
    model::Node* target = graph.Find(node);
    if (!type || target == nullptr || target->type != *type)
        return false;

    Point(*target, file);
    return true;
}

} // namespace gv::library
