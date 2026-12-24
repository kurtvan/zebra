// Export for web (model/WebExport.hpp): which nodes and files a scene's export folder gets, how
// clashing file names are told apart, and that its graph reads back through the show file reader.

#include "model/WebExport.hpp"
#include "model/WebFallback.hpp"

#include "model/GraphJson.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace gv::model;

namespace {

const std::filesystem::path kFixtures = GV_TEST_FIXTURES_DIR;

/// A show with one scene, "Sunrise": clock.milk (hearing the Audio In) through a Contrast an LFO
/// moves, into the viewport. An Image and a Camera sit beside it, wired to nothing.
struct SunriseShow {
    SunriseShow()
    {
        Scene scene;
        scene.id = "scene-1";
        scene.name = "Sunrise";
        auto& graph = scene.graph;

        viewport = AddNode(graph, NodeType::Viewport, 0, 0);
        preset = AddPreset(graph, 0, 0, kFixtures / "presets/clock.milk");
        contrast = AddNode(graph, NodeType::Contrast, 0, 0);
        lfo = AddNode(graph, NodeType::Lfo, 0, 0);
        image = AddNode(graph, NodeType::Image, 0, 0);
        camera = AddNode(graph, NodeType::Camera, 0, 0);
        ParamsOf<ImageParams>(*graph.Find(image)).path = kFixtures / "images/quadrants.png";

        Connect(graph, preset, contrast, 0);
        Connect(graph, contrast, viewport, 0);
        Connect(graph, lfo, contrast, ParamInput(*graph.Find(contrast), 0));

        show.scenes.push_back(std::move(scene));
    }

    auto SceneGraph() -> Graph&
    {
        return show.scenes[0].graph;
    }

    auto Plan() const -> WebExportPlan
    {
        auto plan = PlanSceneExportForWeb(show, "scene-1");
        REQUIRE(plan.has_value());
        return *plan;
    }

    Performance show;
    std::string viewport, preset, contrast, lfo, image, camera;
};

auto NodeIds(const nlohmann::json& scene) -> std::vector<std::string>
{
    std::vector<std::string> ids;
    for (const auto& node : scene["graph"]["nodes"])
        ids.push_back(node["id"]);
    std::sort(ids.begin(), ids.end());
    return ids;
}

auto NodeJsonOf(const nlohmann::json& scene, const std::string& id) -> nlohmann::json
{
    for (const auto& node : scene["graph"]["nodes"])
        if (node["id"] == id)
            return node;
    return {};
}

/// A fresh folder in the temp folder, removed when the test ends.
struct ScratchFolder {
    /// `name` is the test's own: ctest runs tests in parallel.
    explicit ScratchFolder(const char* name)
        : path(std::filesystem::temp_directory_path() / name)
    {
        std::filesystem::remove_all(path);
    }
    ~ScratchFolder()
    {
        std::filesystem::remove_all(path);
    }
    std::filesystem::path path;
};

/// A converter that wraps the preset's first line in JSON, and a stand-in player script.
auto FakeExportTools(const ScratchFolder& folder) -> WebExportTools
{
    std::filesystem::create_directories(folder.path);
    const auto script = folder.path / "built-player.js";
    std::ofstream(script) << "// player";

    auto convert = [](const std::string& milkText) -> PresetConversion {
        if (milkText.empty())
            return {"", "it's empty."};
        return {nlohmann::json{{"first", milkText.substr(0, milkText.find('\n'))}}.dump(), ""};
    };
    return {.convertPreset = convert, .playerScript = script};
}

auto ReadText(const std::filesystem::path& file) -> std::string
{
    std::ifstream stream(file);
    return {std::istreambuf_iterator<char>(stream), {}};
}

} // namespace

TEST_CASE("A web export holds the nodes feeding the viewport, with media paths")
{
    SunriseShow sunrise;
    const auto plan = sunrise.Plan();
    const auto& scene = plan.scene;

    CHECK(scene["version"] == kWebExportFormatVersion);
    CHECK(scene["name"] == "Sunrise");
    CHECK(scene["tempo"] == kWebExportTempo);

    std::vector<std::string> expected{sunrise.viewport, sunrise.preset, sunrise.contrast,
                                      sunrise.lfo};
    expected.push_back(sunrise.SceneGraph().wires.front().fromNode); // the preset's Audio In
    std::sort(expected.begin(), expected.end());
    CHECK(NodeIds(scene) == expected);
    CHECK(scene["graph"]["wires"].size() == 4);

    CHECK(NodeJsonOf(scene, sunrise.preset)["path"] == "media/presets/clock.milk");
    CHECK(plan.copies == std::vector<WebExportCopy>{
                             {kFixtures / "presets/clock.milk", "media/presets/clock.milk"}});
    CHECK(plan.refusal.empty());
}

TEST_CASE("A web export reads back through the show file reader")
{
    SunriseShow sunrise;
    const auto plan = sunrise.Plan();

    std::vector<Issue> issues;
    const Graph read = ParseGraph(plan.scene["graph"], "/graph", issues);
    CHECK(issues.empty());

    Graph expected = sunrise.SceneGraph();
    RemoveNode(expected, sunrise.image);
    RemoveNode(expected, sunrise.camera);
    ParamsOf<MilkdropPresetParams>(*expected.Find(sunrise.preset)).path =
        "media/presets/clock.milk";
    CHECK(read == expected);
}

TEST_CASE("A web export gives clashing file names a suffix and copies a shared file once")
{
    SunriseShow sunrise;
    Graph& graph = sunrise.SceneGraph();
    const auto other = AddPreset(graph, 0, 0, "/elsewhere/Clock.milk");
    const auto again = AddPreset(graph, 0, 0, kFixtures / "presets/clock.milk");
    Connect(graph, other, sunrise.preset, static_cast<int>(PresetLayer::Feedback));
    Connect(graph, again, sunrise.preset, static_cast<int>(PresetLayer::OnTop));

    const auto plan = sunrise.Plan();

    CHECK(NodeJsonOf(plan.scene, sunrise.preset)["path"] == "media/presets/clock.milk");
    CHECK(NodeJsonOf(plan.scene, other)["path"] == "media/presets/Clock-2.milk");
    CHECK(NodeJsonOf(plan.scene, again)["path"] == "media/presets/clock.milk");
    CHECK(plan.copies.size() == 2);
}

TEST_CASE("A web export lays out groups and names the videos browsers can't play")
{
    SunriseShow sunrise;
    Graph& graph = sunrise.SceneGraph();
    const auto video = AddNode(graph, NodeType::VideoSource, 0, 0);
    ParamsOf<VideoSourceParams>(*graph.Find(video)).source.path = "/films/old.avi";
    const auto saturation = AddNode(graph, NodeType::Saturation, 0, 0);
    Connect(graph, video, saturation, 0);
    Connect(graph, saturation, sunrise.viewport, 0);
    const auto group = GroupNodes(graph, {saturation});
    REQUIRE(!group.empty());

    const auto plan = sunrise.Plan();

    CHECK(plan.refusal.empty());
    CHECK(NodeJsonOf(plan.scene, group).is_null());
    CHECK(!NodeJsonOf(plan.scene, saturation).is_null());
    CHECK(NodeJsonOf(plan.scene, video)["source"]["path"] == "media/video/old.avi");
    CHECK(plan.unplayableVideos == std::vector<std::string>{"old.avi"});
}

TEST_CASE("A web export refuses a node the web player can't draw, in a group too")
{
    SunriseShow sunrise;
    Graph& graph = sunrise.SceneGraph();
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    Connect(graph, sunrise.contrast, switcher, 0);
    Connect(graph, switcher, sunrise.viewport, 0);
    const std::string expected = "This scene can't be exported for the web yet. "
                                 "The web player can't draw: Switcher.";
    CHECK(sunrise.Plan().refusal == expected);

    REQUIRE(!GroupNodes(graph, {switcher}).empty());
    const auto plan = sunrise.Plan();
    CHECK(plan.refusal == expected);
    CHECK(plan.copies.empty());
}

TEST_CASE("A web export takes an ISF shader and copies its file")
{
    SunriseShow sunrise;
    Graph& graph = sunrise.SceneGraph();
    const auto shader = AddNode(graph, NodeType::IsfShader, 0, 0);
    ParamsOf<IsfShaderParams>(*graph.Find(shader)).path = kFixtures / "isf/invert.fs";
    Connect(graph, sunrise.contrast, shader, 0);
    Connect(graph, shader, sunrise.viewport, 0);

    const auto plan = sunrise.Plan();

    CHECK(plan.refusal.empty());
    CHECK(NodeJsonOf(plan.scene, shader)["path"] == "media/shaders/invert.fs");
}

TEST_CASE("A web export takes a preset's Feedback input but refuses Before composite")
{
    SunriseShow sunrise;
    Graph& graph = sunrise.SceneGraph();
    const auto image = AddNode(graph, NodeType::Image, 0, 0);
    Connect(graph, image, sunrise.preset, static_cast<int>(PresetLayer::Feedback));
    CHECK(sunrise.Plan().refusal.empty());

    Connect(graph, image, sunrise.preset, static_cast<int>(PresetLayer::BeforeComposite));
    CHECK(sunrise.Plan().refusal ==
          "This scene can't be exported for the web yet. "
          "The web player can't use the Before composite input of: clock (Milkdrop preset).");
}

TEST_CASE("Writing a web export makes scene.json and copies the media")
{
    SunriseShow sunrise;
    auto plan = sunrise.Plan();
    plan.copies.push_back({"/nowhere/gone.png", "media/images/gone.png"});
    ScratchFolder folder("gv-web-export-writing");

    const auto result = WriteWebExport(plan, folder.path / "sunrise", FakeExportTools(folder));

    CHECK(result.failure.empty());
    REQUIRE(result.missingFiles.size() == 1);
    CHECK(result.missingFiles[0].find("/nowhere/gone.png") != std::string::npos);
    CHECK(std::filesystem::is_regular_file(folder.path / "sunrise/media/presets/clock.milk"));

    std::ifstream written(folder.path / "sunrise/scene.json");
    CHECK(nlohmann::json::parse(written) == plan.scene);

    const auto message = DescribeWebExport(plan, folder.path / "sunrise", result);
    CHECK(message.find("Exported with missing files: \"Sunrise\"") == 0);
    CHECK(message.find("gone.png") != std::string::npos);
    CHECK(DescribeWebExport(plan, folder.path, {}).find("Exported \"Sunrise\"") == 0);
}

TEST_CASE("A web export that can't write its folder or scene.json says it wasn't exported")
{
    SunriseShow sunrise;
    const auto plan = sunrise.Plan();
    ScratchFolder folder("gv-web-export-failing");
    std::filesystem::create_directories(folder.path / "blocked/scene.json");
    std::ofstream(folder.path / "file") << "not a folder";

    for (const auto& target : {folder.path / "file", folder.path / "blocked"})
    {
        const auto result = WriteWebExport(plan, target, {});
        CHECK(!result.failure.empty());
        CHECK(DescribeWebExport(plan, target, result) == "Scene not exported: " + result.failure);
    }
}

TEST_CASE("A written web export is ready to upload: presets converted, player and embed.html")
{
    SunriseShow sunrise;
    const auto plan = sunrise.Plan();
    ScratchFolder folder("gv-web-export-ready");
    const auto target = folder.path / "Late Night";

    const auto result = WriteWebExport(plan, target, FakeExportTools(folder));

    CHECK(result.missingFiles.empty());
    CHECK(ListPresetsToConvert(plan) == std::vector<std::string>{"media/presets/clock.milk"});
    const auto preset = nlohmann::json::parse(ReadText(target / "media/presets/clock.json"));
    CHECK(preset["first"] == "[preset00]");
    CHECK(ReadText(target / "zebra-player.js") == "// player");

    const auto snippet = MakeEmbedSnippet("Late Night");
    CHECK(snippet == "<div data-zebra-scene=\"Late%20Night/\"></div>\n"
                     "<script src=\"Late%20Night/zebra-player.js\" defer></script>");
    const auto page = ReadText(target / "embed.html");
    CHECK(page.find("&lt;div data-zebra-scene=&quot;Late%20Night/&quot;&gt;") != std::string::npos);
    CHECK(page.find("<div data-zebra-scene=\"./\"></div>") != std::string::npos);
    CHECK(page.find("<script src=\"zebra-player.js\" defer></script>") != std::string::npos);

    const auto message = DescribeWebExport(plan, target, result);
    CHECK(message.find("paste <div data-zebra-scene=\"Late%20Night/\"></div> <script") !=
          std::string::npos);
}

TEST_CASE("A web export without a converter or player says what the folder lacks")
{
    SunriseShow sunrise;
    auto plan = sunrise.Plan();
    ScratchFolder folder("gv-web-export-lacking");
    const std::string empty = (folder.path / "empty.milk").string();
    std::filesystem::create_directories(folder.path);
    std::ofstream(empty).flush();
    plan.copies.push_back({empty, "media/presets/empty.milk"});

    auto withoutPlayer = FakeExportTools(folder);
    withoutPlayer.playerScript.clear();
    const auto result = WriteWebExport(plan, folder.path / "out", withoutPlayer);

    REQUIRE(result.missingFiles.size() == 2);
    CHECK(result.missingFiles[0] == "Browsers can't play the preset empty.milk: it's empty.");
    CHECK(result.missingFiles[1].find("no web player") != std::string::npos);
    CHECK(std::filesystem::exists(folder.path / "out/embed.html"));

    const auto unconverted = FinishWebFolder(plan, folder.path / "out", {});
    CHECK(unconverted[0] == "This build of Zebra can't convert presets for browsers.");
}

TEST_CASE("A web export's pictures go through the picture writer, and scene.json names them")
{
    SunriseShow sunrise;
    auto& graph = sunrise.SceneGraph();
    Connect(graph, sunrise.image, sunrise.contrast, 0);
    const auto plan = sunrise.Plan();
    ScratchFolder folder("gv-web-export-pictures");

    auto tools = FakeExportTools(folder);
    std::vector<std::string> pictures;
    tools.writeImage = [&pictures](const std::filesystem::path&, const std::filesystem::path&,
                                   const std::string& to) -> WrittenImage {
        pictures.push_back(to);
        return {std::filesystem::path(to).replace_extension(".jpg").string(), ""};
    };
    const auto result = WriteWebExport(plan, folder.path / "out", tools);

    CHECK(result.missingFiles.empty());
    CHECK(pictures == std::vector<std::string>{"media/images/quadrants.png"});
    const auto scene = nlohmann::json::parse(ReadText(folder.path / "out/scene.json"));
    CHECK(NodeJsonOf(scene, sunrise.image)["path"] == "media/images/quadrants.jpg");
}

TEST_CASE("The fallback clip keeps the canvas's shape within 1280 x 720, a few MB for 10 s")
{
    const auto wide = ChooseFallbackClipSettings(1920, 1080);
    CHECK(wide.width == 1280);
    CHECK(wide.height == 720);

    const auto standing = ChooseFallbackClipSettings(1080, 1920);
    CHECK(standing.width == 720);
    CHECK(standing.height == 1280);

    const auto smokeCanvas = ChooseFallbackClipSettings(1920, 1246);
    CHECK(smokeCanvas.width == 1108);
    CHECK(smokeCanvas.height == 720);

    const auto square = ChooseFallbackClipSettings(1000, 1000);
    CHECK(square.width == 720);
    CHECK(square.height == 720);

    const double megabytes = wide.bitRate * kFallbackClipSeconds / 8.0 / 1e6;
    CHECK(megabytes > 1.0);
    CHECK(megabytes < 4.0);
    CHECK(kFallbackClipSeconds * 120.0 / 60.0 == 20.0); // whole beats, so it loops on the beat
}

TEST_CASE("The export's message says whether the fallback clip is ready, or why not")
{
    CHECK(DescribeFallbackClip("") ==
          "fallback.mp4 is ready for browsers that can't run the player.");
    CHECK(DescribeFallbackClip("The disk is full.") ==
          "There's no fallback.mp4, but the folder works without it: The disk is full.");
}
