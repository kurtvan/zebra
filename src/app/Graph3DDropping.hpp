#pragma once

// Files dropped on the 3D graph, from the Library and from Finder: from the Library, on a node that
// plays files of that kind, it plays this one, and anything else makes a new node, as in the 2D
// graph (MediaDrops.hpp), wired in if it's let go over a wire. While one is dragged, it shows where
// it will land. Graph3DPane has one.

#include "app/Graph3DWireDrops.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// The pane the graph is in, on the screen, and what it shows.
struct DropTarget {
    std::string scene{};
    ImVec2 origin{0, 0}, size{0, 0};
    BlockScreens screens{};
    bool isOnBar{false}; //!< The pointer is on the bar beside what's selected.
};

class Graph3DDropping
{
public:
    /// Files from Finder, let go there on the screen over `scene`: they're added when it's next
    /// drawn.
    void TakeFiles(std::string scene, std::vector<std::filesystem::path> files, ImVec2 at);

    /// Takes what's dropped, and shows where what's dragged would go. Returns the new node, if
    /// there is one.
    auto Draw(graphview::Hands& hands, NodeContext& app, const DropTarget& target)
        -> std::optional<graphview::NodeName>;

private:
    /// The scene with the file that's being dragged in it, to try it on wires.
    struct Trial {
        std::filesystem::path file{};
        std::vector<std::string> path{}; //!< The groups it was put in.
        model::Graph before{}, with{};
        std::string node{}; //!< Empty: no node plays it.
    };

    auto FindWire(graphview::Hands& hands,
                  const std::filesystem::path& file,
                  const graphview::GroundPlace& ground,
                  NodeContext& app) -> std::optional<WiredInAt>;
    auto AddTaken(const graphview::Hands& hands, NodeContext& app, const DropTarget& target)
        -> std::optional<graphview::NodeName>;

    std::string m_scene{};
    std::vector<std::filesystem::path> m_files{};
    ImVec2 m_at{0, 0};
    Trial m_trial{};
    Graph3DWireDrops m_wires{};
};

} // namespace gv::app
