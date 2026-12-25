// The Milkdrop preset node ("preset" in older show files): model/nodes/MilkdropPresetNode.cpp, app/nodes/MilkdropPresetNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"

#include <fstream>
#include <unistd.h>

using namespace gv;
using model::NodeType;
using model::PresetLayer;

namespace {

auto Layer(PresetLayer layer) -> int
{
    return static_cast<int>(layer);
}

auto WithPath(std::string path)
{
    return [path](model::Node& n) { model::ParamsOf<model::MilkdropPresetParams>(n).path = path; };
}

auto PathOf(const model::Node& node) -> std::filesystem::path
{
    return model::ParamsOf<model::MilkdropPresetParams>(node).path;
}

} // namespace

TEST_CASE("milkdrop preset: video into its three layers and its textures, audio into its Audio input, its picture out", "[node:milkdrop-preset]")
{
    const auto& def = model::Def(NodeType::MilkdropPreset);
    CHECK(def.textureInput == Layer(PresetLayer::Texture));
    CHECK(def.inputNames.size() == static_cast<size_t>(model::kPresetInputs));
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::MilkdropPreset));
    CHECK(node.id == "milkdrop-1");
    CHECK(PathOf(node).empty());
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == model::kPresetInputs);
    for (int input = 0; input < model::kPresetInputs; ++input)
        CHECK(model::InputKind(node, input) == (input == model::kPresetAudioInput ? model::PortKind::Audio : model::PortKind::Picture));
    CHECK(def.inputNames[static_cast<size_t>(model::kPresetAudioInput)] == std::string("audio"));
    CHECK(model::ParamInput(node, 0) == model::kPresetInputs); // no settings: the Audio input moves no modulation input
}

TEST_CASE("milkdrop preset: audio wires into its Audio input only, and isn't a second video source", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string audio = scene.Add(NodeType::AudioIn);
    const std::string band = scene.Add(NodeType::Band);
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::Feedback));
    CHECK(model::ConnectErrors(scene.Graph(), audio, preset, model::kPresetAudioInput).empty());
    model::Connect(scene.Graph(), audio, band, 0);
    CHECK(model::ConnectErrors(scene.Graph(), band, preset, model::kPresetAudioInput).empty());
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), video, preset, model::kPresetAudioInput)) ==
          std::vector<std::string>{"Milkdrop preset: this input takes audio (from Audio In or a Band), not a picture."});
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), audio, preset, Layer(PresetLayer::OnTop))) ==
          std::vector<std::string>{"Milkdrop preset: this input takes a picture, not audio."});
}

TEST_CASE("milkdrop preset: a new preset arrives wired to the scene's Audio In, which is added if missing", "[node:milkdrop-preset]")
{
    model::Graph graph;
    const std::string first = model::AddPreset(graph, 1500.0f, 0.0f, "/a.milk");
    REQUIRE(graph.nodes.size() == 2);
    const model::Node* audioIn = graph.Upstream(first, model::kPresetAudioInput);
    REQUIRE(audioIn != nullptr);
    CHECK(audioIn->type == NodeType::AudioIn);
    CHECK(audioIn->y < graph.Find(first)->y); // above it, out of the way
    CHECK(PathOf(*graph.Find(first)) == "/a.milk");

    // A second preset joins the same Audio In.
    const std::string second = model::AddPreset(graph, 1500.0f, 420.0f);
    CHECK(graph.nodes.size() == 3);
    CHECK(graph.Upstream(second, model::kPresetAudioInput) == graph.Upstream(first, model::kPresetAudioInput));
    CHECK(model::ValidateGraph(graph) == std::vector<model::GraphError>{{"", "There's no viewport."}});

    // Deleting the wire is allowed: that preset is silent.
    CHECK(model::Disconnect(graph, second, model::kPresetAudioInput));
    CHECK(graph.Upstream(second, model::kPresetAudioInput) == nullptr);
}

TEST_CASE("milkdrop preset: texture inputs need a texture name, and only they have one", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    CHECK(model::ConnectErrors(scene.Graph(), video, preset, Layer(PresetLayer::Texture), "noise_lq").empty());
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), video, preset, Layer(PresetLayer::Texture))) ==
          std::vector<std::string>{"A texture input needs the name of the texture it replaces."});
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), video, preset, Layer(PresetLayer::OnTop), "noise_lq")) ==
          std::vector<std::string>{"Only texture inputs have a texture name."});
}

TEST_CASE("milkdrop preset: shows one video at a time", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string a = scene.Add(NodeType::VideoSource);
    const std::string b = scene.Add(NodeType::VideoSource);
    const std::string contrast = scene.Add(NodeType::Contrast);
    model::Connect(scene.Graph(), a, preset, Layer(PresetLayer::Feedback));
    model::Connect(scene.Graph(), a, contrast, 0);
    // The same source through an effect chain: fine.
    CHECK(model::ConnectErrors(scene.Graph(), contrast, preset, Layer(PresetLayer::OnTop)).empty());
    // Another source: refused.
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), b, preset, Layer(PresetLayer::OnTop))) ==
          std::vector<std::string>{"A preset can show only one video at a time, but its inputs come from 2 different sources."});

    // A generator makes its own picture: it starts its chain, but isn't a second video.
    const std::string generator = scene.Add(NodeType::IsfShader, [](model::Node& n) {
        model::ParamsOf<model::IsfShaderParams>(n).path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/gradient.fs";
    });
    const std::string opacity = scene.Add(NodeType::Opacity);
    model::Connect(scene.Graph(), generator, opacity, 0);
    CHECK(model::ChainStart(scene.Graph(), scene.Graph().Find(opacity))->id == generator);
    CHECK(model::ConnectErrors(scene.Graph(), opacity, preset, Layer(PresetLayer::OnTop)).empty());
    CHECK(model::ConnectErrors(scene.Graph(), generator, preset, Layer(PresetLayer::Texture), "worms").empty());
}

TEST_CASE("milkdrop preset: another preset's picture isn't a video, but the videos feeding that preset count", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string top = scene.Add(NodeType::MilkdropPreset);
    const std::string fed = scene.Add(NodeType::MilkdropPreset);
    const std::string a = scene.Add(NodeType::VideoSource);
    const std::string b = scene.Add(NodeType::VideoSource);
    model::Connect(scene.Graph(), fed, top, Layer(PresetLayer::Feedback));
    // A chained preset and a video: one video.
    CHECK(model::ConnectErrors(scene.Graph(), a, top, Layer(PresetLayer::OnTop)).empty());
    model::Connect(scene.Graph(), a, top, Layer(PresetLayer::OnTop));
    // The chained preset showing the same video: still one. Another video into it: two.
    CHECK(model::ConnectErrors(scene.Graph(), a, fed, Layer(PresetLayer::Feedback)).empty());
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), b, fed, Layer(PresetLayer::Feedback))) ==
          std::vector<std::string>{"A preset can show only one video at a time, but its inputs come from 2 different sources."});
}

TEST_CASE("milkdrop preset: saved with its path; wires into it by layer name", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::MilkdropPreset, WithPath("/presets/a b.milk")));
    CHECK(test::RoundTrip(node) == node);

    const std::string preset = node.id;
    const std::string video = scene.Add(NodeType::VideoSource, [](model::Node& n) { model::ParamsOf<model::VideoSourceParams>(n).source.path = "/v/clip.mov"; });
    model::Connect(scene.Graph(), preset, "viewport", 0);
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::Feedback));
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::BeforeComposite));
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::OnTop));
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::Texture), "noise_lq");
    scene.performance.scenes[0].cc20Value = 1;
    const std::string text = model::SerializePerformance(scene.performance);
    for (const char* name : {"\"feedback\"", "\"beforeComposite\"", "\"onTop\"", "\"texture\""})
        CHECK(text.find(name) != std::string::npos);
    const auto loaded = model::ParsePerformance(text);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes[0].graph == scene.Graph());
}

TEST_CASE("milkdrop preset: a show file needs its file chosen", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    std::vector<model::ShowProblem> problems;
    model::Def(NodeType::MilkdropPreset).checkInShow(scene.performance, scene.Node(scene.Add(NodeType::MilkdropPreset)), problems);
    CHECK(problems == std::vector<model::ShowProblem>{{false, "no preset file chosen"}});
    problems.clear();
    model::Def(NodeType::MilkdropPreset).checkInShow(scene.performance, scene.Node(scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"))), problems);
    CHECK(problems.empty());
}

TEST_CASE("milkdrop preset: the plan has one branch per wired input, in input order", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    const std::string video = scene.Add(NodeType::VideoSource);
    model::Connect(scene.Graph(), preset, "viewport", 0);
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::Texture), "b");
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::OnTop));
    model::Connect(scene.Graph(), video, preset, Layer(PresetLayer::Texture), "a");
    const auto program = engine::CompileProgram(scene.Graph());
    const auto plan = engine::LanePlanOf(program, {});
    CHECK(plan.presetNode == preset);
    REQUIRE(program.Top() != nullptr);
    CHECK(program.Top()->presetPath == "/p.milk");
    REQUIRE(plan.branches.size() == 3);
    CHECK(plan.branches[0].layer == PresetLayer::OnTop);
    CHECK(plan.branches[1].textureName == "a");
    CHECK(plan.branches[2].textureName == "b");
}

TEST_CASE("milkdrop preset: titled by its file", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    test::FakeNodeContext context(scene);
    CHECK(app::NodeTitle(scene.Node(scene.Add(NodeType::MilkdropPreset)), context) == "Milkdrop preset (none chosen)");
    CHECK(app::NodeTitle(scene.Node(scene.Add(NodeType::MilkdropPreset, WithPath("/x/Martin - Liquid.milk"))), context) == "Martin - Liquid");
}

TEST_CASE("milkdrop preset: its dot says chosen, found, ready, or on screen", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    auto status = [&] { return app::NodeStatusOf(scene.Node(id), context); };
    CHECK(app::NodeStatusOf(scene.Node(scene.Add(NodeType::MilkdropPreset)), context).state == app::NodeState::Empty);
    CHECK(status() == app::NodeStatus{app::NodeState::Missing, "File not found: /p.milk"});
    context.files = {"/p.milk"};
    CHECK(status().state == app::NodeState::Idle);
    context.ready = true;
    CHECK(status().state == app::NodeState::Ready);
    context.livePreset = id;
    CHECK(status().state == app::NodeState::Live);
    // A file that's there but didn't load: the loader's message, on this node.
    context.nodeErrors[id] = "failed to parse";
    CHECK(status() == app::NodeStatus{app::NodeState::Missing, "The preset didn't load: failed to parse"});
}

TEST_CASE("milkdrop preset: an input row per layer and per texture, keeping wired textures it no longer has", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    const std::string video = scene.Add(NodeType::VideoSource);
    model::Connect(scene.Graph(), video, id, Layer(PresetLayer::Texture), "gone");
    test::FakeNodeContext context(scene);
    context.textures["/p.milk"] = {"noise_lq", "clouds"};
    const auto inputs = app::NodeInputs(scene.Node(id), context);
    std::vector<std::string> labels;
    for (const auto& input : inputs)
        labels.push_back(input.label);
    CHECK(labels == std::vector<std::string>{"Audio", "Feedback", "Before composite", "On top", "Texture: noise_lq", "Texture: clouds", "Texture: gone"});
    CHECK(inputs[0].input == model::kPresetAudioInput);
    CHECK(inputs[0].kind == model::PortKind::Audio);
    CHECK(inputs[4] == app::InputSpec{Layer(PresetLayer::Texture), "noise_lq", model::PortKind::Picture, "Texture: noise_lq"});

    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK(context.inputRows == inputs);
}

TEST_CASE("milkdrop preset: Choose... changes the file in one step; cancelling changes nothing", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const ImVec2 choose =
        test::HeadlessUi::Centre(context, "Or drop a preset from the Library on this node.");

    ui.Click(context, id, choose);
    CHECK(context.fileDialogs == std::vector<std::string>{"Choose a preset"});
    CHECK(context.edits.empty());

    context.chosenFile = std::filesystem::path("/q.milk");
    ui.Click(context, id, choose);
    CHECK(PathOf(scene.Node(id)) == "/q.milk");
    CHECK(context.LastEdit() == "Change Milkdrop Preset");
}

TEST_CASE("milkdrop preset: Reveal shows the file, but not when it's missing", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "Show the file in Finder."));
    CHECK(context.revealed.empty());
    context.files = {"/p.milk"};
    ui.Frame(context, id);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "Show the file in Finder."));
    CHECK(context.revealed == std::vector<std::filesystem::path>{"/p.milk"});
}

TEST_CASE("milkdrop preset: the star shows for library presets and toggles the favourite", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    context.files = {"/p.milk"};
    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK_FALSE(context.itemRects.contains("Favourite"));
    context.favourites["/p.milk"] = false;
    ui.Frame(context, id);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "Favourite"));
    CHECK(context.toggledFavourites == std::vector<std::string>{"/p.milk"});
}

TEST_CASE("milkdrop preset: asks for its thumbnail with where it's drawn, so a tiny one can be paused", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    context.pictures[id] = {}; // its preview is on, but it hasn't been drawn yet
    test::HeadlessUi ui;
    ui.Frame(context, id);
    REQUIRE(context.thumbnailRects.size() == 1);
    const auto [min, max] = context.thumbnailRects[0];
    CHECK(max.x - min.x == context.width);
    CHECK(max.y - min.y == context.width * 9.f / 16.f);
    const auto [itemMin, itemMax] = context.itemRects.at("/p.milk"); // the picture's own rectangle
    CHECK(min.x == itemMin.x);
    CHECK(min.y == itemMin.y);
    CHECK(max.x == itemMax.x);
    CHECK(max.y == itemMax.y);
}

TEST_CASE("milkdrop preset: its own picture replaces the Library's, unless it's of another file",
          "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;

    ui.Frame(context, id);
    CHECK(context.thumbnailRects.empty()); // previews are off: no picture at all

    context.pictures[id] = {.texture = 5, .file = "/p.milk", .drawnNow = true};
    ui.Frame(context, id);
    CHECK(context.thumbnailRects.empty());

    // Stepped to /p.milk, but its picture is still the preset's before it.
    context.pictures[id].file = "/before.milk";
    ui.Frame(context, id);
    CHECK(context.thumbnailRects.size() == 1);
}

TEST_CASE("milkdrop preset: the frame time shows only on the live preset, and the missing note only when missing", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/p.milk"));
    test::FakeNodeContext context(scene);
    const auto texts = test::ControlsOf(NodeType::MilkdropPreset, app::Control::Kind::Text);
    REQUIRE(texts.size() == 2);
    CHECK(texts[0]->warning);
    CHECK(texts[0]->text(scene.Node(id), context) == "File not found.");
    context.files = {"/p.milk"};
    CHECK(texts[0]->text(scene.Node(id), context).empty());

    // A quiet note, not a warning, while nothing is wired into its Audio input.
    CHECK_FALSE(texts[1]->warning);
    CHECK(texts[1]->text(scene.Node(id), context) == "Hears no audio");
    model::Connect(scene.Graph(), scene.Add(NodeType::AudioIn), id, model::kPresetAudioInput);
    CHECK(texts[1]->text(scene.Node(id), context).empty());

    context.frameTime = std::pair<double, bool>{21.5, true};
    context.livePreset = id;
    test::HeadlessUi ui;
    ui.Frame(context, id); // draws "21.5 ms per frame: too heavy" without asserting
    CHECK(context.edits.empty());
}

TEST_CASE("milkdrop preset: \"Milkdrop preset...\" in the Add menu asks for a file", "[node:milkdrop-preset]")
{
    const auto& items = app::Ui(NodeType::MilkdropPreset).addItems;
    REQUIRE(items.size() == 1);
    CHECK(std::string(items[0].label) == "Milkdrop preset...");
    CHECK(items[0].chooseFile);
}

TEST_CASE("milkdrop preset: older show files call it \"preset\"; they open, and save it as \"milkdropPreset\"", "[node:milkdrop-preset]")
{
    const auto loaded = model::ParsePerformance(R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "p", "type": "preset", "path": "/x.milk"}, {"id": "v", "type": "viewport"}, {"id": "m", "type": "mix", "opacity": 0.4}],
        "wires": [{"from": "p", "to": "v", "input": 0}, {"from": "m", "to": "p", "input": "feedback"}]}}]})");
    REQUIRE(loaded.ok);
    const auto& graph = loaded.performance.scenes[0].graph;
    REQUIRE(graph.Find("p") != nullptr);
    CHECK(graph.Find("p")->type == NodeType::MilkdropPreset);
    CHECK(PathOf(*graph.Find("p")) == "/x.milk");
    const std::string saved = model::SerializePerformance(loaded.performance);
    CHECK(saved.find("\"milkdropPreset\"") != std::string::npos);
    CHECK(saved.find("\"type\": \"preset\"") == std::string::npos);
}

namespace {

/// The path of `relative` in the library's first folder.
auto At(const library::Library& presets, const char* relative) -> std::filesystem::path
{
    return presets.Folders().front() / relative;
}

/// A library in a temp folder: A/1, A/2 (broken), A/3 and B/4.
auto StepLibrary() -> library::Library
{
    // One folder per process: ctest runs these tests in parallel, and each one rebuilds and deletes it.
    const auto dir = std::filesystem::temp_directory_path() / ("gv_test_node_stepping_" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    for (const char* file : {"A/1.milk", "A/2.milk", "A/3.milk", "B/4.milk"})
    {
        std::filesystem::create_directories((dir / file).parent_path());
        std::ofstream(dir / file) << "[preset00]\n";
    }
    auto presets = library::Library::Scan(dir, library::Library());
    presets.Record(dir / "A/2.milk", 0.0, "Could not parse");
    std::filesystem::remove_all(dir);
    return presets;
}

} // namespace

TEST_CASE("milkdrop preset: ◀ ▶ step through its folder, one undo step each", "[node:milkdrop-preset]")
{
    const auto presets = StepLibrary();
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/1.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const ImVec2 next = test::HeadlessUi::Centre(context, "The next preset in this folder.");
    const ImVec2 previous = test::HeadlessUi::Centre(context, "The previous preset in this folder.");

    ui.Click(context, id, next);
    REQUIRE(context.edits.size() == 1);
    CHECK(context.LastEdit() == "Next preset");
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/3.milk")); // A/2 is broken
    ui.Click(context, id, next);
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/1.milk")); // wraps, staying in A
    ui.Click(context, id, previous);
    CHECK(context.LastEdit() == "Previous preset");
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/3.milk"));
    CHECK(context.edits.size() == 3);
}

TEST_CASE("milkdrop preset: Random picks another working library preset, one undo step each", "[node:milkdrop-preset]")
{
    const auto presets = StepLibrary();
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/1.milk").string()));
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const ImVec2 random = test::HeadlessUi::Centre(context, "A random preset from the whole library.");
    const ImVec2 next = test::HeadlessUi::Centre(context, "The next preset in this folder.");
    ui.Click(context, id, random); // no library yet: disabled
    ui.Click(context, id, next);
    CHECK(context.edits.empty());

    context.presetLibrary = &presets;
    for (int i = 0; i < 5; ++i)
    {
        const auto before = PathOf(scene.Node(id));
        ui.Click(context, id, random);
        CHECK(context.LastEdit() == "Random preset");
        CHECK(PathOf(scene.Node(id)) != before);
        CHECK(PathOf(scene.Node(id)) != At(presets, "A/2.milk"));
    }
    CHECK(context.edits.size() == 5);
}

TEST_CASE("milkdrop preset: a preset outside the library can't step through a folder, but can go random", "[node:milkdrop-preset]")
{
    const auto presets = StepLibrary();
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath("/elsewhere/x.milk"));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "The next preset in this folder."));
    ui.Click(context, id, test::HeadlessUi::Centre(context, "The previous preset in this folder."));
    CHECK(context.edits.empty());
    ui.Click(context, id, test::HeadlessUi::Centre(context, "A random preset from the whole library."));
    CHECK(context.LastEdit() == "Random preset");
}

namespace {

/// A library in a temp folder from `files`.
auto BrowseLibrary(const char* name, const std::vector<std::string>& files) -> library::Library
{
    const auto dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    for (const auto& file : files)
    {
        std::filesystem::create_directories((dir / file).parent_path());
        std::ofstream(dir / file) << "[preset00]\n";
    }
    auto presets = library::Library::Scan(dir, library::Library());
    std::filesystem::remove_all(dir);
    return presets;
}

constexpr const char* kBrowse = "Browse the library here: choose the folder ◀ ▶ step through, and click a preset to use it.";

auto FolderTip(const std::string& folder) -> std::string
{
    return "◀ ▶ step through " + folder + " and its subfolders.";
}

auto FolderParam(const model::Node& node) -> std::optional<std::string>
{
    return model::ParamsOf<model::MilkdropPresetParams>(node).folder;
}

} // namespace

TEST_CASE("milkdrop preset: Browse opens the browser in the node and closes it again, without an edit", "[node:milkdrop-preset]")
{
    const auto presets = BrowseLibrary("gv_test_node_browse_toggle", {"A/1.milk", "B/2.milk"});
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/1.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK_FALSE(context.browsers[id].open);
    CHECK_FALSE(context.itemRects.contains(FolderTip("B")));

    ui.Click(context, id, test::HeadlessUi::Centre(context, kBrowse));
    CHECK(context.browsers[id].open);
    ui.Frame(context, id);
    CHECK(context.itemRects.contains(FolderTip("B")));
    CHECK(context.itemRects.contains("1")); // A's preset, as a picture

    ui.Click(context, id, test::HeadlessUi::Centre(context, kBrowse));
    CHECK_FALSE(context.browsers[id].open);
    CHECK(context.edits.empty());
}

TEST_CASE("milkdrop preset: choosing a folder is one edit, and ▶ then steps through it and its subfolders", "[node:milkdrop-preset]")
{
    const auto presets = BrowseLibrary("gv_test_node_browse_folder", {"A/1.milk", "A/2.milk", "B/3.milk", "B/sub/4.milk", "B/5.milk"});
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/1.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    context.browsers[id].open = true;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK_FALSE(context.itemRects.contains(FolderTip("B/sub"))); // only the chosen category is open

    ui.Click(context, id, test::HeadlessUi::Centre(context, FolderTip("B")));
    REQUIRE(context.edits.size() == 1);
    CHECK(context.LastEdit() == "Choose Preset Folder");
    CHECK(FolderParam(scene.Node(id)) == "B");
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/1.milk")); // the preset stays until one is picked
    ui.Frame(context, id);
    CHECK(context.itemRects.contains(FolderTip("B/sub")));

    // The preset is outside B: ▶ jumps in, then steps through B and B/sub.
    const ImVec2 next = test::HeadlessUi::Centre(context, "The next preset in this folder.");
    ui.Click(context, id, next);
    CHECK(PathOf(scene.Node(id)) == At(presets, "B/3.milk"));
    ui.Click(context, id, next);
    CHECK(PathOf(scene.Node(id)) == At(presets, "B/5.milk"));
    ui.Click(context, id, next);
    CHECK(PathOf(scene.Node(id)) == At(presets, "B/sub/4.milk"));
    ui.Click(context, id, next);
    CHECK(PathOf(scene.Node(id)) == At(presets, "B/3.milk"));
    CHECK(context.edits.size() == 5);

    // All presets: the whole library.
    ui.Click(context, id, test::HeadlessUi::Centre(context, "◀ ▶ step through the whole library."));
    CHECK(FolderParam(scene.Node(id)) == "");
}

TEST_CASE("milkdrop preset: a chosen folder lets ◀ ▶ start from a preset outside the library", "[node:milkdrop-preset]")
{
    const auto presets = BrowseLibrary("gv_test_node_browse_outside", {"A/1.milk", "B/2.milk", "B/3.milk"});
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, [](model::Node& n) {
        model::ParamsOf<model::MilkdropPresetParams>(n).path = "/elsewhere/x.milk";
        model::ParamsOf<model::MilkdropPresetParams>(n).folder = "B";
    });
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "The previous preset in this folder."));
    CHECK(PathOf(scene.Node(id)) == At(presets, "B/3.milk"));
}

TEST_CASE("milkdrop preset: clicking a picture or a name in the browser puts that preset on the node, one edit each", "[node:milkdrop-preset]")
{
    const auto presets = BrowseLibrary("gv_test_node_browse_pick", {"A/Martin - one.milk", "A/two.milk", "A/three.milk", "A/four.milk"});
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/two.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    context.browsers[id].open = true;
    context.pictures[id] = {}; // its preview is on, but it hasn't been drawn yet
    test::HeadlessUi ui;
    ui.Frame(context, id);

    // Pictures: asked for the same way as the node's own, with where each is drawn.
    context.thumbnailRects.clear();
    ui.Frame(context, id);
    REQUIRE(context.thumbnailRects.size() == 1 + 4);
    const auto [min, max] = context.thumbnailRects[1];
    CHECK(max.x - min.x < context.width / 2.f);

    ui.Click(context, id, test::HeadlessUi::Centre(context, "one\nby Martin")); // hover: name and author
    REQUIRE(context.edits.size() == 1);
    CHECK(context.LastEdit() == "Change Milkdrop Preset");
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/Martin - one.milk"));
    CHECK_FALSE(FolderParam(scene.Node(id))); // picking a preset doesn't choose a folder

    // The list view: names, no pictures.
    context.browsers[id].list = true;
    ui.Frame(context, id);
    context.thumbnailRects.clear();
    ui.Frame(context, id);
    CHECK(context.thumbnailRects.size() == 1);
    ui.Click(context, id, test::HeadlessUi::Centre(context, "four"));
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/four.milk"));
    CHECK(context.edits.size() == 2);
}

TEST_CASE("milkdrop preset: the browser's search looks in the folder, or the whole library", "[node:milkdrop-preset]")
{
    const auto presets = BrowseLibrary("gv_test_node_browse_search", {"A/red sky.milk", "A/blue.milk", "B/red sea.milk"});
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/blue.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    auto& browser = context.browsers[id];
    browser.open = true;
    browser.list = true;
    browser.search = "red";
    test::HeadlessUi ui;
    auto shown = [&] {
        context.tooltips.clear();
        ui.Frame(context, id);
        return std::set<std::string>(context.tooltips.begin(), context.tooltips.end());
    };
    const auto inFolder = shown();
    CHECK(inFolder.contains("red sky"));
    CHECK_FALSE(inFolder.contains("red sea"));
    CHECK_FALSE(inFolder.contains("blue"));

    browser.wholeLibrary = true;
    const auto everywhere = shown();
    CHECK(everywhere.contains("red sky"));
    CHECK(everywhere.contains("red sea"));
    CHECK_FALSE(everywhere.contains("blue"));
}

TEST_CASE("milkdrop preset: the browser shows a few rows of presets and scrolls through the rest", "[node:milkdrop-preset]")
{
    std::vector<std::string> files;
    for (int i = 0; i < 30; ++i)
        files.push_back("A/" + std::string(i < 10 ? "0" : "") + std::to_string(i) + ".milk");
    const auto presets = BrowseLibrary("gv_test_node_browse_scroll", files);
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::MilkdropPreset, WithPath(At(presets, "A/00.milk").string()));
    test::FakeNodeContext context(scene);
    context.presetLibrary = &presets;
    context.browsers[id].open = true;
    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK(context.itemRects.contains("05"));
    CHECK_FALSE(context.itemRects.contains("06")); // 3 rows of 2
    const ImVec2 firstTile = test::HeadlessUi::Centre(context, "00");

    // Scrolling over the pictures moves them by rows, and no further than the last.
    ImGui::GetIO().AddMousePosEvent(firstTile.x, firstTile.y);
    context.wheel = -2.f;
    ui.Frame(context, id);
    context.wheel = 0.f;
    CHECK(context.browsers[id].presetScroll == 2.f);
    ui.Click(context, id, firstTile);
    CHECK(PathOf(scene.Node(id)) == At(presets, "A/04.milk"));
    context.wheel = -100.f;
    ui.Frame(context, id);
    CHECK(context.browsers[id].presetScroll == 12.f); // 15 rows, 3 shown
    CHECK(context.browsers[id].folderScroll == 0.f); // the tree wasn't under the pointer
}

TEST_CASE("milkdrop preset: the chosen folder is saved; older files without one step through the preset's own", "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    for (const char* folder : {"", "A", "A/sub"})
    {
        auto& node = scene.Node(scene.Add(NodeType::MilkdropPreset, [&](model::Node& n) {
            model::ParamsOf<model::MilkdropPresetParams>(n).path = "/p.milk";
            model::ParamsOf<model::MilkdropPresetParams>(n).folder = folder;
        }));
        CHECK(test::RoundTrip(node) == node);
    }
    const auto [old, issues] = test::ReadNode(NodeType::MilkdropPreset, {{"path", "/p.milk"}});
    CHECK(issues.empty());
    CHECK_FALSE(FolderParam(old));
    const auto [wrong, problems] = test::ReadNode(NodeType::MilkdropPreset, {{"path", "/p.milk"}, {"folder", 3}});
    CHECK(problems.size() == 1);
    CHECK_FALSE(FolderParam(wrong));
}
