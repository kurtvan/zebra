#pragma once

// The pictures on the 3D graph's blocks: the very ones the 2D graph shows, planned by the same
// rules (NodePreviews, ChainPreviews), but only for blocks that can be seen. Those in groups have
// theirs too. Graph3DPane asks for them, GraphEditor has one.

#include "app/ChainPreviews.hpp"
#include "app/NodePreviews.hpp"
#include "app/nodes/NodeUi.hpp"
#include "common/ThumbnailVisible.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/ScreenPictures.hpp"

namespace gv::app {

auto ShadeOf(const ImVec4& colour) -> graphview::Shade;

/// What a frame's pictures are made from.
struct BlockPicturesFrom {
    PreviewFrame frame; //!< As the 2D graph's: of the scene's own graph.
    const engine::Engine* engine{nullptr};
    int scene{0};
    NodeContext& context;
    ScreenRect pane{}; //!< Where the graph is on the screen.
};

class Graph3DPreviews
{
public:
    /// The 2D graph's own: the two never plan in one frame, and what one made the other shows.
    Graph3DPreviews(NodePreviews& fields, ChainPreviews& pictures);

    /// Plans what's `seen`, and returns what each shows now.
    auto Show(const graphview::PicturesSeen& seen, BlockPicturesFrom from)
        -> graphview::ScreenPictures;

private:
    void FlattenSceneWhenEdited(const model::Graph& scene);
    /// A field's or a 3D object's.
    [[nodiscard]] auto OwnOf(const std::string& node) const -> graphview::ScreenPicture;

    NodePreviews& m_fields;
    ChainPreviews& m_pictures;
    model::Graph m_scene; //!< The one m_everyNode was made from.
    /// Its groups' nodes too, by the ids the engine plays them under, and a node for each output
    /// with a picture of its own (PictureOfOutput). Each may show its preview: Graph3DPane already
    /// left out those that don't.
    model::Graph m_everyNode;
};

} // namespace gv::app
