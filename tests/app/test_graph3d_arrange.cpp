// Arrange in the 3D graph (app/Graph3DArrange.hpp): from the toolbar, the bar and a node's menu,
// one undo step, and nothing lies over anything in either graph after it.

#include "TestDirs.hpp"
#include "app/CanvasNodeSize.hpp"
#include "app/Graph3DArrange.hpp"
#include "app/OffScreen.hpp"
#include "app/SelectionEdits.hpp"
#include "app/Theme.hpp"
#include "app/graph3d_several_desk.hpp"
#include "graphview/Ground.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/generators/catch_generators_all.hpp>

#include <filesystem>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::SeveralDesk;

namespace {

constexpr app::BlockScreens kScreens{.areOn = true, .leaveRoomForControls = true};

using Path = std::vector<std::string>;

/// Runs `use` inside a window, as the pane does.
void InWindow(const std::function<void()>& use)
{
    ImGui::NewFrame();
    ImGui::Begin("Graph");
    use();
    ImGui::End();
    ImGui::Render();
}

/// The first pair of these that overlap, or nothing.
auto FindOverlap(const std::vector<std::pair<std::string, graphview::Rect>>& boxes) -> std::string
{
    for (std::size_t one = 0; one < boxes.size(); ++one)
    {
        for (std::size_t other = one + 1; other < boxes.size(); ++other)
        {
            if (Overlap(boxes[one].second, boxes[other].second))
                return boxes[one].first + " and " + boxes[other].first;
        }
    }
    return {};
}

auto OverlapIn3D(OpenShow& show, const Path& path) -> std::string
{
    const graphview::Graph graph = graphview::LayOut(ReadSceneBlocks(show.context, kScreens));
    const model::Graph& level = *model::GraphInside(show.scene.Graph(), path);
    const int place = FindNode(graph, {path, level.nodes.front().id}).level;
    std::vector<std::pair<std::string, graphview::Rect>> boxes;
    for (const graphview::Node& node : graph.levels.at(static_cast<std::size_t>(place)).nodes)
        boxes.emplace_back(node.id, BoundsOf(node));
    return FindOverlap(boxes);
}

auto OverlapIn2D(OpenShow& show, const Path& path) -> std::string
{
    const model::Graph& level = *model::GraphInside(show.scene.Graph(), path);
    std::vector<std::pair<std::string, graphview::Rect>> boxes;
    for (const model::Node& node : level.nodes)
    {
        const model::ArrangeSize size = MeasureCanvasNode(node, level, true, show.context);
        const graphview::Rect box{node.x, node.y, node.x + size.width, node.y + size.height};
        boxes.emplace_back(node.id, box);
    }
    return FindOverlap(boxes);
}

/// `scene` with all its nodes in a heap, and in a group if they're to be. Returns the group.
auto HeapUp(test::NodeScene& scene, bool inGroup) -> Path
{
    std::vector<std::string> ids;
    for (model::Node& node : scene.Graph().nodes)
    {
        node.x = node.y = 40.f;
        if (node.type != NodeType::Viewport)
            ids.push_back(node.id);
    }
    if (!inGroup)
        return {};
    return {model::GroupNodes(scene.Graph(), ids)};
}

void CheckArranges(const model::Performance& performance, bool inGroup)
{
    test::NodeScene scene;
    scene.performance = performance;
    const Path path = HeapUp(scene, inGroup);
    OpenShow show(scene);
    test::HeadlessUi ui;

    std::vector<std::string> nodes;
    for (const model::Node& node : model::GraphInside(show.scene.Graph(), path)->nodes)
        nodes.push_back(node.id);

    InWindow([&] { app::Arrange({path, nodes}, show.context, kScreens); });
    CHECK(show.Steps() == 1);
    InWindow([&] {
        CHECK(OverlapIn3D(show, path) == "");
        CHECK(OverlapIn2D(show, path) == "");
        app::Arrange({path, nodes}, show.context, kScreens);
    });
    CHECK(show.Steps() == 1); // they were in place
}

void PressArrange(SeveralDesk& desk)
{
    desk.pane.arranges = true;
    desk.pane.Frames(2);
}

auto PlaceOf(const SeveralDesk& desk, const std::string& id) -> model::Vec2
{
    const model::Node& node = *desk.Level().Find(id);
    return {node.x, node.y};
}

} // namespace

TEST_CASE("3D graph: Arrange lays nothing over anything, for every example show",
          "[graph3d][arrange]")
{
    int shows = 0;
    for (const auto& file : std::filesystem::recursive_directory_iterator(test::kExamplesDir))
    {
        if (file.path().extension() != ".json")
            continue;

        const auto loaded = model::LoadPerformance(file.path());
        if (!loaded.ok || loaded.performance.scenes.empty())
            continue;

        ++shows;
        for (const model::Scene& scene : loaded.performance.scenes)
        {
            model::Performance alone;
            alone.scenes = {scene};
            INFO(file.path().filename().string() << ": " << scene.name);
            CheckArranges(alone, false);
            CheckArranges(alone, true);
        }
    }
    CHECK(shows >= 14);
}

TEST_CASE("3D graph: the toolbar's Arrange is one step for the whole level", "[graph3d][arrange]")
{
    SeveralDesk desk(GENERATE(false, true));
    SECTION("nothing is selected")
    {
    }
    SECTION("one node is")
    {
        desk.Select({desk.last});
    }
    SECTION("two are, on the level round the group")
    {
        if (desk.path.empty())
            return;
        desk.pane.selected.reset();
        desk.pane.allSelected = {{{}, "viewport"}, {{}, desk.path.front()}};
    }

    PressArrange(desk);
    CHECK(PlaceOf(desk, desk.video).x < PlaceOf(desk, desk.middle).x);
    CHECK(PlaceOf(desk, desk.middle).x < PlaceOf(desk, desk.last).x);
    CHECK(PlaceOf(desk, desk.lfo).x < PlaceOf(desk, desk.video).x); // no wires: at the left

    REQUIRE(desk.show.context.edits.size() == 1);
    CHECK(desk.show.context.edits.back().label == "Arrange");
    CHECK(desk.show.Steps() == 1);
    desk.show.Undo();
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: with several selected, Arrange leaves the others and stays off them",
          "[graph3d][arrange]")
{
    SeveralDesk desk(GENERATE(false, true));
    const std::vector<std::string> three{desk.video, desk.middle, desk.lfo};
    const model::Vec2 last = PlaceOf(desk, desk.last);
    desk.show.Edit([&](model::Graph& scene) {
        model::Graph& level = *model::GraphInside(scene, desk.path);
        for (const std::string& id : three) // in the way of `last`, once they're in a row
        {
            level.Find(id)->x += 600.f;
            level.Find(id)->y += id == desk.video ? 300.f : 0.f;
        }
    });
    desk.pane.Frames(2);
    desk.pane.selected.reset(); // the group, after going into it
    desk.pane.allSelected = {desk.Named(desk.video), desk.Named(desk.middle), desk.Named(desk.lfo)};
    PressArrange(desk);

    CHECK(desk.show.Steps() == 2);
    CHECK(PlaceOf(desk, desk.last) == last);
    CHECK(desk.pane.allSelected.size() == 3);
    CHECK(PlaceOf(desk, desk.video).x < PlaceOf(desk, desk.middle).x);
    InWindow([&] {
        CHECK(OverlapIn3D(desk.show, desk.path) == "");
        CHECK(OverlapIn2D(desk.show, desk.path) == "");
    });
}

TEST_CASE("3D graph: a node that stays in a gap between arranged ones isn't in the way",
          "[graph3d][arrange]")
{
    test::NodeScene scene;
    const std::string upper = scene.Add(NodeType::Contrast);
    const std::string lower = scene.Add(NodeType::Contrast);
    const std::string both = scene.Add(NodeType::Blend);
    const std::string stays = scene.Add(NodeType::Lfo);
    model::Connect(scene.Graph(), upper, both, 0);
    model::Connect(scene.Graph(), lower, both, 1);
    scene.Node("viewport").y = 5000.f;
    scene.Node(stays).x = 300.f; // over `both`, which goes halfway down the taller column

    const auto place = [&](float down) {
        scene.Node(stays).y = down;
        return app::PlaceArranged(scene.Graph(), {upper, lower, both},
                                  {{upper, {200.f, 300.f}},
                                   {lower, {200.f, 300.f}},
                                   {both, {200.f, 100.f}},
                                   {stays, {100.f, 100.f}}});
    };
    CHECK(place(20.f).at(upper) == model::Vec2{0.f, 0.f});
    CHECK(place(20.f).at(both).x == 280.f);
    CHECK_FALSE(place(250.f).at(upper) == model::Vec2{0.f, 0.f}); // it's on `both`
}

TEST_CASE("3D graph: what's arranged is shown", "[graph3d][arrange]")
{
    SeveralDesk desk;
    const bool isForAll = GENERATE(false, true);
    if (!isForAll)
        desk.pane.allSelected = {desk.Named(desk.video), desk.Named(desk.middle)};
    desk.pane.MoveTo(desk.pane.On(desk.pane.Find(desk.last), {}));
    desk.pane.pinch = 4.f;
    desk.pane.Frames(3);
    const auto isInPane = [&](const std::string& id) {
        const ImVec2 at = desk.pane.On(desk.pane.Find(id), {});
        const ImRect pane{
            desk.pane.origin,
            {desk.pane.origin.x + desk.pane.size.x, desk.pane.origin.y + desk.pane.size.y}};
        return pane.Contains(at);
    };
    REQUIRE_FALSE(isInPane(desk.video));

    PressArrange(desk);
    desk.pane.Frames(40);
    CHECK(isInPane(desk.video));
    CHECK(isInPane(desk.middle));
    CHECK((!isForAll || isInPane("viewport")));
}

TEST_CASE("3D graph: a node is given the room that the bigger graph's needs", "[graph3d][arrange]")
{
    SeveralDesk desk;
    desk.show.Edit([&](model::Graph& graph) { graph.Find(desk.lfo)->expanded = false; });
    desk.pane.Frames(2);
    InWindow([&] {
        const app::NodeSizes sizes = app::MeasureForBoth({}, desk.show.context, kScreens);
        for (const model::Node& node : desk.Level().nodes)
        {
            const graphview::Node& block = desk.pane.Find(node.id);
            const float wide = 2.f * block.half.x / graphview::kUnitsPerCanvasPoint;
            const float tall = 2.f * block.half.y / graphview::kUnitsPerCanvasPoint;
            const model::ArrangeSize canvas =
                MeasureCanvasNode(node, desk.Level(), true, desk.show.context);
            INFO(node.id);
            CHECK(canvas.width >= app::Ui(node.type).width);
            CHECK(sizes.at(node.id).width == std::ceil(std::max(wide, canvas.width)));
            CHECK(sizes.at(node.id).height == std::ceil(std::max(tall, canvas.height)));
        }
    });
}

TEST_CASE("3D graph: a node of any type is measured as the 2D graph draws it", "[graph3d][arrange]")
{
    constexpr float kRoundBody = 160.f; // the title, outputs, and taller inputs than here
    for (int each = 0; each < model::kNodeTypeCount; ++each)
    {
        const auto type = static_cast<NodeType>(each);
        test::NodeScene scene;
        const std::string id = scene.Add(type);
        OpenShow show(scene);
        show.context.showsColourRows = true; // as the 2D graph
        test::HeadlessUi ui;
        const model::Node node = show.scene.Node(id);
        const float width = app::Ui(type).width;
        const ImVec4 padding = app::CurrentTheme().nodePadding;
        INFO(model::Def(type).displayName);
        InWindow([&] {
            const model::ArrangeSize size =
                MeasureCanvasNode(node, show.scene.Graph(), true, show.context);
            const model::ArrangeSize plain =
                MeasureCanvasNode(node, show.scene.Graph(), false, show.context);
            show.context.width = width - padding.x - padding.z;
            ImGui::PushItemWidth(show.context.width);
            ImGui::BeginGroup();
            app::DrawNodeBody(node, show.context);
            ImGui::EndGroup();
            ImGui::PopItemWidth();
            const float body = ImGui::GetItemRectSize().y;
            CHECK(size.width < width + 1.f);
            CHECK(size.height > body + ImGui::GetFrameHeight());
            if (app::HasScreenPreview(node))
                CHECK(size.height > plain.height + show.context.width * 9.f / 16.f - 1.f);
            CHECK(size.height < body + width * 9.f / 16.f + kRoundBody);
        });
    }
}

TEST_CASE("3D graph: a node is measured with its colours as rows, as the 2D graph has them",
          "[graph3d][arrange]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Light);
    OpenShow show(scene);
    test::HeadlessUi ui;
    const model::Node node = show.scene.Node(id);
    const auto measure = [&] {
        return MeasureCanvasNode(node, show.scene.Graph(), true, show.context).height;
    };

    InWindow([&] {
        show.context.showsColourRows = true;
        const float inThe2DGraph = measure();
        show.context.showsColourRows = false; // as in the 3D graph
        CHECK(measure() == inThe2DGraph);
    });
}

TEST_CASE("what's measured off screen wraps its words as in sight, and moves nothing",
          "[graph3d][arrange]")
{
    test::HeadlessUi ui;
    InWindow([] {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const ImVec2 farthest = ImGui::GetCurrentWindow()->DC.CursorMaxPos;
        const ImVec2 size = app::MeasureOffScreen([] {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 100.f);
            ImGui::TextUnformatted("words that go on for a good deal longer than that");
            ImGui::PopTextWrapPos();
        });
        CHECK(size.x <= 100.f);
        CHECK(size.y > 2.f * ImGui::GetTextLineHeight());
        CHECK(ImGui::GetCursorScreenPos().x == cursor.x);
        CHECK(ImGui::GetCurrentWindow()->DC.CursorMaxPos.x == farthest.x);
    });
}
