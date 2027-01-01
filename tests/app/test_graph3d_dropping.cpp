// Dropping files on the 3D graph (app/Graph3DDropping.hpp): the same edits as on today's canvas
// (app/MediaDrops.hpp), in groups too, and where they land is shown first.

#include "app/MediaDrops.hpp"
#include "app/graph3d_bench.hpp"
#include "library/LibraryPane.hpp"
#include "model/Groups.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using Catch::Approx;
using graphview::NodeName;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

using Path = std::vector<std::string>;
using Files = std::vector<std::filesystem::path>;

const std::filesystem::path kPreset = "/media/red.milk";
const std::filesystem::path kVideo = "/media/waves.mp4";
const std::filesystem::path kShader = "/media/invert.fs";
const std::filesystem::path kPicture = "/media/beach.jpg";
const std::filesystem::path kNotes = "/media/notes.txt";

/// A Video node in a group, beside another.
struct Clips {
    test::NodeScene scene{};
    std::string inside{Add(0.f)};
    std::string video{Add(400.f)};
    std::string group{};

    Clips()
    {
        scene.Node("viewport").x = 800.f;
        group = model::GroupNodes(scene.Graph(), {inside});
    }

    auto Add(float x) -> std::string
    {
        const std::string id = scene.Add(NodeType::VideoSource);
        scene.Node(id).x = x;
        return id;
    }
};

auto LevelOf(const OpenShow& show, const Path& path) -> const model::Graph&
{
    const model::Graph* graph = model::GraphInside(show.scene.performance.scenes[0].graph, path);
    REQUIRE(graph != nullptr);
    return *graph;
}

/// The show file after `change` as today's canvas does it: to the whole show, then one edit.
auto FileEditedIn2D(const model::Document& before,
                    const Path& path,
                    const std::function<void(model::Graph&)>& change) -> std::string
{
    model::Document document = before;
    model::Performance edited = document.Get();
    change(*model::GraphInside(edited.scenes[0].graph, path));
    document.Edit(std::move(edited), "In 2D");
    return model::SerializePerformance(document.Get());
}

/// What a node covers of the screen.
auto BoxOnScreen(const PaneIn3D& pane, const std::string& id) -> graphview::Rect
{
    const graphview::Node& node = pane.Find(id);
    const ImVec2 from = pane.On(node, {-node.half.x, -node.half.y, 0.f});
    const ImVec2 to = pane.On(node, {node.half.x, node.half.y, 0.f});
    return {from.x, from.y, to.x, to.y};
}

void CheckIsRound(const std::optional<graphview::Rect>& outline, const graphview::Rect& box)
{
    constexpr float kLine = 3.f;
    REQUIRE(outline);
    CHECK(outline->left == Approx(box.left).margin(kLine));
    CHECK(outline->right == Approx(box.right).margin(kLine));
    CHECK(outline->bottom == Approx(box.bottom).margin(kLine));
    CHECK(outline->top == Approx(box.top).margin(kLine));
}

} // namespace

TEST_CASE("3D graph: a file from the Library becomes a node", "[graph3d][dropping]")
{
    const std::filesystem::path file = GENERATE(kPreset, kVideo, kShader);
    const bool isInside = GENERATE(false, true);
    CAPTURE(file, isInside);
    const Clips clips;
    OpenShow show(clips.scene);
    PaneIn3D pane(show);
    const Path path = isInside ? Path{clips.group} : Path{};
    if (isInside)
        pane.OpenGroup(clips.group);
    const std::string before = show.File();
    const model::Document document = show.document;

    const ImVec2 ground{pane.origin.x + 300.f, pane.origin.y + 700.f};
    pane.DragFromLibrary(file, ground);
    CHECK(show.File() == before); // not yet
    const auto outline = pane.outlined;
    REQUIRE(outline);

    pane.LetGo();
    pane.Frame();
    REQUIRE(pane.selected);
    CHECK(pane.selected->path == path);
    const std::string added = pane.selected->node;
    const model::Node& node = *LevelOf(show, path).Find(added);
    CHECK(show.File() == FileEditedIn2D(document, path, [&](model::Graph& level) {
              app::AddDroppedFiles(level, {file}, node.x, node.y);
          }));
    CHECK(show.context.edits.back().label == "Drop File");
    CHECK(show.Steps() == 1);
    CHECK_FALSE(pane.outlined);

    if (file != kPreset) // that brings an Audio In, which is outlined too
        CheckIsRound(outline, BoxOnScreen(pane, added));

    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: a file is used by a node of its kind it's dropped on", "[graph3d][dropping]")
{
    const bool isInside = GENERATE(false, true);
    CAPTURE(isInside);
    const Clips clips;
    OpenShow show(clips.scene);
    PaneIn3D pane(show);
    const Path path = isInside ? Path{clips.group} : Path{};
    if (isInside)
        pane.OpenGroup(clips.group);
    const std::string on = isInside ? clips.inside : clips.video;
    const std::string before = show.File();
    const model::Document document = show.document;
    const ImVec2 middle = pane.On(pane.Find(on), {});

    SECTION("it plays this one")
    {
        pane.DragFromLibrary(kVideo, middle);
        CheckIsRound(pane.outlined, BoxOnScreen(pane, on));
        pane.LetGo();
        pane.Frame();
        CHECK(show.File() == FileEditedIn2D(document, path, [&](model::Graph& level) {
                  library::UseMediaFile(level, on, kVideo);
              }));
        CHECK(show.context.edits.back().label == app::ChangeFileLabel(NodeType::VideoSource));
        CHECK(LevelOf(show, path).nodes.size() == (isInside ? 1 : 3));
    }
    SECTION("another kind is a node of its own, beside it")
    {
        pane.DragFromLibrary(kShader, middle);
        const auto outline = pane.outlined;
        pane.LetGo();
        pane.Frame();
        REQUIRE(pane.selected);
        CheckIsRound(outline, BoxOnScreen(pane, pane.selected->node));
        CHECK(LevelOf(show, path).Find(pane.selected->node)->type == NodeType::IsfShader);
        const graphview::Rect shader = BoundsOf(pane.Find(pane.selected->node));
        const graphview::Rect video = BoundsOf(pane.Find(on));
        CHECK((shader.left >= video.right || shader.right <= video.left ||
               shader.bottom >= video.top || shader.top <= video.bottom));
    }
    CHECK(show.Steps() == 1);
    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: files from Finder become nodes where they're let go", "[graph3d][dropping]")
{
    const Files files = GENERATE(Files{kPicture}, Files{kPreset}, Files{kPicture, kNotes, kVideo});
    CAPTURE(files);
    const Clips clips;
    OpenShow show(clips.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const model::Document document = show.document;

    pane.pane.TakeFiles(pane.scene, files, {pane.origin.x + 300.f, pane.origin.y + 700.f});
    pane.Frames(2);
    REQUIRE(pane.selected);
    const model::Node& node = *LevelOf(show, {}).Find(pane.selected->node);
    CHECK(node.type == (files[0] == kPreset ? NodeType::MilkdropPreset : NodeType::Image));
    CHECK(show.File() == FileEditedIn2D(document, {}, [&](model::Graph& level) {
              app::AddDroppedFiles(level, files, node.x, node.y);
          }));
    CHECK(show.context.edits.back().label == (files.size() == 1 ? "Drop File" : "Drop Files"));
    if (files.size() > 1) // in a column
    {
        const model::Node& last = LevelOf(show, {}).nodes.back();
        CHECK(last.type == NodeType::VideoSource);
        CHECK(last.x == node.x + 30.f);
        CHECK(last.y == node.y + 60.f);
    }
    CHECK(show.Steps() == 1);

    show.Undo();
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: a file from Finder never changes a node, as in today's graph",
          "[graph3d][dropping]")
{
    const Clips clips;
    OpenShow show(clips.scene);
    PaneIn3D pane(show);
    const model::Node was = *LevelOf(show, {}).Find(clips.video);

    pane.pane.TakeFiles(pane.scene, {kVideo}, pane.On(pane.Find(clips.video), {}));
    pane.Frames(2);
    CHECK(*LevelOf(show, {}).Find(clips.video) == was);
    CHECK(LevelOf(show, {}).nodes.size() == 4);
}

TEST_CASE("3D graph: drops that change nothing", "[graph3d][dropping]")
{
    const Clips clips;
    OpenShow show(clips.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const ImVec2 ground{pane.origin.x + 300.f, pane.origin.y + 700.f};

    SECTION("a file no node plays")
    {
        pane.pane.TakeFiles(pane.scene, {kNotes}, ground);
    }
    SECTION("another scene shows by then")
    {
        pane.pane.TakeFiles("another", {kVideo}, ground);
    }
    SECTION("let go outside the graph")
    {
        pane.DragFromLibrary(kVideo, ground);
        pane.MoveTo({pane.origin.x + 300.f, pane.origin.y - 20.f});
        CHECK_FALSE(pane.outlined);
        pane.LetGo();
    }
    pane.Frames(3);
    CHECK(show.File() == before);
    CHECK(show.Steps() == 0);
}

TEST_CASE("3D graph: a Library file let go on a panel beside a block does nothing",
          "[graph3d][dropping]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    scene.Node(video).x = 250.f; // under where the preset browser opens
    scene.Node("viewport").x = 800.f;
    const library::Library none;
    OpenShow show(scene);
    show.context.presetLibrary = &none;
    PaneIn3D pane(show, false);
    const graphview::Rect block = BoxOnScreen(pane, video);
    const ImVec2 onVideo{std::floor(block.left + 40.f), std::floor(block.top + 12.f)};
    const std::string before = show.File();

    pane.DragFromLibrary(kVideo, onVideo);
    REQUIRE(pane.outlined); // the block, which would play it

    show.context.browsers[preset].open = true;
    pane.Frames(3);
    CHECK_FALSE(pane.outlined);
    pane.LetGo();
    pane.Frame();
    CHECK(show.File() == before);
}
