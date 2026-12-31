// Files dropped on the graph. See MediaDrops.hpp.

#include "app/MediaDrops.hpp"

#include "library/LibraryPane.hpp"

#include <utility>

namespace gv::app {

auto AddDroppedFiles(model::Graph& graph,
                     const std::vector<std::filesystem::path>& files,
                     float x,
                     float y) -> std::vector<std::string>
{
    constexpr float kAcross = 30.f, kDown = 60.f; // from one to the next
    std::vector<std::string> added;

    for (const std::filesystem::path& file : files)
    {
        const auto before = static_cast<float>(added.size());
        std::string node =
            library::AddMediaNode(graph, x + kAcross * before, y + kDown * before, file);
        if (!node.empty())
            added.push_back(std::move(node));
    }
    return added;
}

auto DropLabel(std::size_t count) -> const char*
{
    return count == 1 ? "Drop File" : "Drop Files";
}

auto ChangeFileLabel(model::NodeType type) -> std::string
{
    return std::string("Change ") + model::DisplayName(type);
}

} // namespace gv::app
