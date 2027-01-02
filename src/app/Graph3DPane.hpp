#pragma once

// The 3D graph (src/graphview/) in the Graph pane, in today's graph's place while View > 3D Graph
// is on: reads the scene afresh every frame, follows the hand, and shows the picture that a
// GraphArtist draws. What the hand changes in the show goes through Graph3DEdits. GraphEditor has
// one.

#include "app/Graph3DAdding.hpp"
#include "app/Graph3DControls.hpp"
#include "app/Graph3DDropping.hpp"
#include "app/Graph3DInput.hpp"
#include "app/Graph3DMenus.hpp"
#include "app/Graph3DTyping.hpp"
#include "app/Graph3DWireDrops.hpp"
#include "app/Graph3DWireLabels.hpp"
#include "app/Graph3DWires.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Backdrop.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/ScreenPictures.hpp"

#include <imgui.h>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// A frame of the 3D graph to draw.
struct GraphToDraw {
    const graphview::Graph& graph;
    const graphview::View& view;
    const graphview::Hands& hands;
    const graphview::ScreenPictures& pictures;
    const graphview::Backdrop& behind;
    int width{0}, height{0}; //!< In the screen's pixels.
    float sharpness{1.0f};   //!< The screen's pixels in a point.
    int bigPixel{2};         //!< How many of them the graph's own pixels are, each way.
    double seconds{0.0};
};

/// Draws the 3D graph for the pane, which never uses OpenGL itself. The App's is AppGraphArtist.
class GraphArtist
{
public:
    virtual ~GraphArtist() = default;

    /// Whether it can be drawn on this Mac. The first time, this gets everything ready.
    virtual auto CanDraw() -> bool = 0;
    /// Returns a texture with its bottom row first, good until the next call.
    virtual auto DrawGraph(const GraphToDraw& wanted) -> unsigned int = 0;
};

/// Where the graph goes on the screen, and what isn't read from Dear ImGui.
struct Graph3DPlace {
    ImVec2 origin{0, 0}; //!< Its top left.
    ImVec2 size{0, 0};
    float pinch{1.f};     //!< On the trackpad since the last frame, as a zoom factor.
    bool showsAll{false}; //!< The Fit button was pressed.
    bool arranges{false}; //!< The Arrange button was.
    /// The selected nodes, in and out: clicks and boxes change them, and a click on nothing leaves
    /// none. Null: only the pane knows.
    std::vector<graphview::NodeName>* selected{nullptr};
    bool showsSelected{false}; //!< It's to be brought to the middle: it was chosen elsewhere.
    graphview::Backdrop behind{};
    BlockScreens screens{};
    /// H was pressed: hides the sliders on every block, or shows them. Empty: H does nothing.
    std::function<void(bool hides)> hideSlidersOnAll{};
    /// Has the pictures that can be seen made, and gives them. Empty: screens stay empty too.
    std::function<graphview::ScreenPictures(const graphview::PicturesSeen&)> picturesOf{};
    /// For the line on a Number wire's label. Empty: it has none.
    RecentValues recentOf{};
};

class Graph3DPane
{
public:
    /// Draws the scene of `context`, whose id is `scene`, in the current window. Returns whether
    /// the 2D graph was asked for instead.
    [[nodiscard]] auto Draw(const std::string& scene,
                            NodeContext& context,
                            GraphArtist& artist,
                            const Graph3DPlace& place) -> bool;

    /// Whether the pointer was over it in the last frame, or in this one.
    [[nodiscard]] auto IsPointerOver() const -> bool;

    /// The next time it's drawn, `scene` is seen whole again.
    void ForgetScene(const std::string& scene);
    void ForgetEveryScene();

    /// Files from Finder, let go there on the screen over `scene`. They're added when it's next
    /// drawn.
    void
    TakeFiles(const std::string& scene, const std::vector<std::filesystem::path>& files, ImVec2 at);

private:
    /// How a scene is looked at. It's kept, so coming back finds you where you were.
    struct Sight {
        explicit Sight(graphview::Graph fresh);
        // The hands hold on to the other two.
        Sight(const Sight&) = delete;
        auto operator=(const Sight&) -> Sight& = delete;

        graphview::Graph graph;
        graphview::View view{};
        graphview::Hands hands{graph, view};
        graphview::Look whole{}; //!< The look that last showed the whole scene in the pane...
        ImVec2 size{0, 0};       //!< ...when that was this big.
    };

    auto SightOf(const std::string& scene, NodeContext& context, const BlockScreens& screens)
        -> Sight&;
    static void FitUntilMoved(Sight& sight, ImVec2 size);
    static void PickSelected(Sight& sight, const Graph3DPlace& place);
    void LetGoOfOtherScenes(const std::string& scene, NodeContext& context);
    auto AddNodes(const std::string& scene,
                  graphview::Hands& hands,
                  NodeContext& context,
                  const Graph3DPlace& place) -> std::optional<graphview::NodeName>;
    void GuideWires(graphview::Hands& hands,
                    NodeContext& context,
                    const std::optional<graphview::Pointer>& free,
                    const graphview::PressKeys& keys);
    void ReadRightOnControl(Graph3DInput& input, const graphview::Hands& hands, bool isOnControl);
    void TakePresses(graphview::Hands& hands,
                     const Graph3DInput& input,
                     bool isOnControl,
                     bool isArranging);
    auto TakeHand(const std::string& scene,
                  Sight& sight,
                  NodeContext& context,
                  const Graph3DPlace& place) -> Graph3DInput;
    auto DrawOverGraph(Sight& sight,
                       const graphview::View& steady,
                       const Graph3DInput& input,
                       NodeContext& context,
                       const Graph3DPlace& place) -> graphview::ScreenPictures;
    auto MakePicture(const std::string& scene,
                     NodeContext& context,
                     GraphArtist& artist,
                     const Graph3DPlace& place) -> unsigned int;
    auto IsMenuInTheWay() -> bool;

    std::map<std::string, Sight> m_sights; //!< By scene id.
    int m_pointedAt{-10};                  //!< The last frame that the pointer was over it.
    bool m_wasMenuOpen{false};             //!< In the last frame.
    std::string m_shown;                   //!< The scene that was drawn last...
    int m_shownIn{0};                      //!< ...in which of Dear ImGui's frames.
    Graph3DTyping m_typing;
    Graph3DWires m_wires;
    Graph3DWireDrops m_wireDrops;
    std::optional<WiredInAt> m_onWire{}; //!< Where the node in the hand would go: it was lit.
    Graph3DControls m_controls;
    Graph3DWireLabels m_wireLabels;
    graphview::SteadyView m_steady; //!< As the picture has it, for the controls over it.
    Graph3DAdding m_adding;
    Graph3DMenus m_menus;
    bool m_isRightOnControl{false}; //!< The right button went down on a control, and still is.
    Graph3DDropping m_dropping;
};

} // namespace gv::app
