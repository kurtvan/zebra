// E3a (#161): the render program compiles a scene's presets into ordered steps, each input naming its feed.
#include "engine/RenderPlan.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::engine;
using namespace gv::model;

namespace {

constexpr int kFeedback = static_cast<int>(PresetLayer::Feedback);
constexpr int kOnTop = static_cast<int>(PresetLayer::OnTop);
constexpr int kTexture = static_cast<int>(PresetLayer::Texture);

/// A graph with a viewport and the preset on it.
auto WithTop(Graph& graph) -> std::string
{
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto top = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, top, "viewport", 0));
    return top;
}

/// The order of the program's presets, by node id.
auto Order(const RenderProgram& program) -> std::vector<std::string>
{
    std::vector<std::string> order;
    for (const auto& step : program.steps)
        order.push_back(step.presetNode);
    return order;
}

} // namespace

TEST_CASE("render program: A into B's feedback puts A first, and B's feedback names A's step")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, a, b, kFeedback));

    const auto program = CompileProgram(graph);
    CHECK(program.errors.empty());
    REQUIRE(Order(program) == std::vector<std::string>{a, b});
    CHECK(program.steps[0].inputs.empty());
    REQUIRE(program.steps[1].inputs.size() == 1);
    const auto& input = program.steps[1].inputs[0];
    CHECK(input.layer == PresetLayer::Feedback);
    CHECK(input.feed == Feed::Step);
    CHECK(input.step == 0);
    CHECK(program.Top()->presetNode == b);

    // The lane renders A, then B with A's frame in its feedback; each hears its own Audio input.
    const LanePlan lane = LanePlanOf(program, "scene");
    REQUIRE(lane.chain.size() == 1);
    CHECK(lane.chain[0] == LaneStep{a, {}, {}, {}, AudioKey("scene", a)});
    CHECK(lane.feeds == std::vector<StepFeed>{{PresetLayer::Feedback, {}, 0}});
    CHECK(lane.presetNode == b); // its errors are reported on it
    CHECK(lane.audio == AudioKey("scene", b));
    CHECK(lane.branches.empty());
    CHECK_FALSE(lane.picture);
}

TEST_CASE("render program: A into one of B's textures, by name")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, a, b, kTexture, "worms"));

    const auto program = CompileProgram(graph);
    REQUIRE(Order(program) == std::vector<std::string>{a, b});
    REQUIRE(program.steps[1].inputs.size() == 1);
    CHECK(program.steps[1].inputs[0] ==
          StepInput{PresetLayer::Texture, "worms", Feed::Step, {}, 0, {}, a});
}

TEST_CASE("render program: A and B both into C, upstream first and ties by node id")
{
    Graph graph;
    const auto c = WithTop(graph);                              // preset-1
    const auto b = AddNode(graph, NodeType::MilkdropPreset, 0, 0); // preset-2
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0); // preset-3
    // In input order a comes first, but b's id sorts first.
    REQUIRE(Connect(graph, a, c, kFeedback));
    REQUIRE(Connect(graph, b, c, kOnTop));

    const auto program = CompileProgram(graph);
    REQUIRE(Order(program) == std::vector<std::string>{b, a, c});
    REQUIRE(program.steps[2].inputs.size() == 2);
    CHECK(program.steps[2].inputs[0].layer == PresetLayer::Feedback);
    CHECK(program.steps[2].inputs[0].step == 1);
    CHECK(program.steps[2].inputs[1].layer == PresetLayer::OnTop);
    CHECK(program.steps[2].inputs[1].step == 0);
    CHECK(CompileProgram(graph) == program); // the same every time
    const LanePlan lane = LanePlanOf(program, "scene");
    REQUIRE(lane.chain.size() == 2);
    CHECK(lane.chain[0].presetNode == b);
    CHECK(lane.chain[1].presetNode == a);
    CHECK(lane.feeds == std::vector<StepFeed>{{PresetLayer::Feedback, {}, 1}, {PresetLayer::OnTop, {}, 0}});

    // A chain: a into b, so b now waits for a.
    REQUIRE(Connect(graph, a, b, kFeedback));
    CHECK(Order(CompileProgram(graph)) == std::vector<std::string>{a, b, c});
}

TEST_CASE("render program: a video into A and into B, each with its effects and modulations")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, a, b, kFeedback));
    const auto source = AddNode(graph, NodeType::VideoSource, 0, 0);
    const auto opacity = AddNode(graph, NodeType::Opacity, 0, 0);
    REQUIRE(Connect(graph, source, opacity, 0));
    REQUIRE(Connect(graph, opacity, a, kFeedback));
    REQUIRE(Connect(graph, source, b, kOnTop));
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    REQUIRE(Connect(graph, lfo, opacity, ParamInput(*graph.Find(opacity), 0)));
    const auto audio = AddNode(graph, NodeType::AudioIn, 0, 0);
    REQUIRE(Connect(graph, audio, b, kPresetAudioInput));

    const auto program = CompileProgram(graph);
    REQUIRE(Order(program) == std::vector<std::string>{a, b});
    CHECK(program.MainVideoNode() == source);

    // A hears nothing; its feedback is the video through the LFO-moved opacity.
    CHECK(program.steps[0].audio.empty());
    REQUIRE(program.steps[0].inputs.size() == 1);
    const auto& intoA = program.steps[0].inputs[0];
    CHECK(intoA.feed == Feed::Video);
    REQUIRE(intoA.video.size() == 1);
    CHECK(intoA.video[0].effects[0].type == NodeType::Opacity);
    CHECK(HasModulations(intoA.video));

    // B hears the Audio In; its feedback is A, its on-top the plain video.
    CHECK(program.steps[1].audio == audio);
    REQUIRE(program.steps[1].inputs.size() == 2);
    CHECK(program.steps[1].inputs[0].feed == Feed::Step);
    CHECK(program.steps[1].inputs[0].step == 0);
    CHECK(program.steps[1].inputs[1] ==
          StepInput{PresetLayer::OnTop, {}, Feed::Video, {}, -1, source});

    // The lane draws the top preset's video inputs.
    const auto lane = LanePlanOf(program, "key");
    CHECK(lane.branches == std::vector<VideoBranch>{{{}, PresetLayer::OnTop, {}, source}});
    REQUIRE(lane.chain.size() == 1);
    const VideoBranch feedback{intoA.video, PresetLayer::Feedback, {}, source};
    CHECK(lane.chain[0].branches == std::vector<VideoBranch>{feedback});
    CHECK(lane.chain[0].feeds.empty());
    CHECK(lane.feeds == std::vector<StepFeed>{{PresetLayer::Feedback, {}, 0}});
}

TEST_CASE("render program: a scene's presets are all its entry's, and chaining another one needs new instances")
{
    Scene before;
    const auto b = WithTop(before.graph);
    const auto a = AddNode(before.graph, NodeType::MilkdropPreset, 0, 0);
    std::get<MilkdropPresetParams>(before.graph.Find(b)->params).path = "/b.milk";
    std::get<MilkdropPresetParams>(before.graph.Find(a)->params).path = "/a.milk";
    before.Refresh();
    CHECK(ProgramPresets(before, 0) == std::vector<std::filesystem::path>{"/b.milk"}); // a isn't wired yet

    Scene after = before;
    REQUIRE(Connect(after.graph, a, b, kFeedback));
    after.Refresh();
    CHECK(ProgramPresets(after, 0) == std::vector<std::filesystem::path>{"/a.milk", "/b.milk"});
    CHECK(after.FirstPreset() == before.FirstPreset());
    CHECK(NeedsNewInstances(before, after)); // a must be loaded before the scene can show it
    CHECK_FALSE(NeedsNewInstances(after, after));

    // Another file for the chained preset needs them too.
    Scene other = after;
    std::get<MilkdropPresetParams>(other.graph.Find(a)->params).path = "/c.milk";
    CHECK(NeedsNewInstances(after, other));
}

TEST_CASE("render program: each entry of a preset switcher on the viewport is its own program")
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    REQUIRE(Connect(graph, switcher, "viewport", 0));
    const auto first = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto second = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto feeding = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, first, switcher, 0));
    REQUIRE(Connect(graph, second, switcher, 1));
    REQUIRE(Connect(graph, feeding, second, kFeedback));
    CHECK(ValidateGraph(graph).empty());

    CHECK(Order(CompileProgram(graph, SelectionForItem(graph, 0))) == std::vector<std::string>{first});
    CHECK(Order(CompileProgram(graph, SelectionForItem(graph, 1))) == std::vector<std::string>{feeding, second});
    CHECK(LanePlanOf(CompileProgram(graph, SelectionForItem(graph, 1)), "scene").chain.size() == 1);
}

TEST_CASE("render program: an unfinished input is fed by nothing; the lane draws only the fed one")
{
    Graph graph;
    const auto top = WithTop(graph);
    REQUIRE(Connect(graph, AddNode(graph, NodeType::Contrast, 0, 0), top, kFeedback));
    const auto source = AddNode(graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(graph, source, top, kOnTop));

    const auto program = CompileProgram(graph);
    REQUIRE(program.steps.size() == 1);
    REQUIRE(program.steps[0].inputs.size() == 2);
    CHECK(program.steps[0].inputs[0].feed == Feed::Nothing);
    CHECK(program.steps[0].inputs[1].feed == Feed::Video);
    CHECK(program.TopPresetNode() == top);
    CHECK(program.MainVideoNode() == source);

    const auto lane = LanePlanOf(program, {});
    const VideoBranch onTop{program.steps[0].inputs[1].video, PresetLayer::OnTop, {}, source};
    CHECK(lane.presetNode == top);
    CHECK(lane.branches == std::vector<VideoBranch>{onTop});
}

TEST_CASE("render program: a loop of presets is refused in plain words")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, a, b, kFeedback));
    REQUIRE(Connect(graph, b, a, kFeedback));

    const auto program = CompileProgram(graph);
    CHECK(program.steps.empty());
    REQUIRE(program.errors.size() == 1);
    CHECK(program.errors[0].nodeId == b);
    CHECK(program.errors[0].message.find("loop") != std::string::npos);
    CHECK(LanePlanOf(program, {}) == LanePlan{});

    // A preset into its own input is a loop too.
    Graph self;
    const auto only = WithTop(self);
    REQUIRE(Connect(self, only, only, kOnTop));
    CHECK(CompileProgram(self).errors.size() == 1);
}

namespace {

/// An ISF shader node drawing `fixture`: the gradient is a generator, with no image input.
auto AddGenerator(Graph& graph, const std::string& fixture = "gradient.fs") -> std::string
{
    const auto id = AddNode(graph, NodeType::IsfShader, 0, 0);
    std::get<IsfShaderParams>(graph.Find(id)->params).path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + fixture;
    return id;
}

} // namespace

TEST_CASE("render program: a generator feeds a preset's inputs with no video, through effects too")
{
    Graph graph;
    const auto top = WithTop(graph);
    const auto generator = AddGenerator(graph);
    const auto contrast = AddNode(graph, NodeType::Contrast, 0, 0);
    REQUIRE(Connect(graph, generator, top, kFeedback));
    REQUIRE(Connect(graph, generator, contrast, 0));
    REQUIRE(Connect(graph, contrast, top, kTexture, "worms"));
    CHECK(ValidateGraph(graph).empty());
    CHECK(ChainStart(graph, graph.Find(contrast))->id == generator);

    const auto program = CompileProgram(graph);
    CHECK(program.videos.empty()); // no video to play
    REQUIRE(program.steps.size() == 1);
    const auto& inputs = program.steps[0].inputs;
    REQUIRE(inputs.size() == 2);
    CHECK(inputs[0].layer == PresetLayer::Feedback);
    CHECK(inputs[0].feed == Feed::Video);
    REQUIRE(inputs[0].video.size() == 1);
    CHECK(inputs[0].video[0].isf->node == generator);
    CHECK(StartsPicture(inputs[0].video));
    CHECK(inputs[1].layer == PresetLayer::Texture);
    CHECK(inputs[1].textureName == "worms");
    REQUIRE(inputs[1].video.size() == 2); // the generator, then its contrast
    CHECK(StartsPicture(inputs[1].video));
    CHECK(inputs[1].video[1].effects.size() == 1);

    // The lane draws both: its buffers draw the generator once per frame, however many places it feeds.
    const LanePlan lane = LanePlanOf(program, "scene");
    REQUIRE(lane.branches.size() == 2);
    CHECK(lane.branches[1].steps[0] == lane.branches[0].steps[0]);
}

TEST_CASE("render program: a generator joins a video in one preset, and feeds a chained preset")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto video = AddNode(graph, NodeType::VideoSource, 0, 0);
    const auto generator = AddGenerator(graph);
    REQUIRE(Connect(graph, video, a, kFeedback));
    REQUIRE(Connect(graph, generator, a, kOnTop));
    REQUIRE(Connect(graph, a, b, kFeedback));
    REQUIRE(Connect(graph, generator, b, kTexture, "worms"));
    CHECK(ValidateGraph(graph).empty()); // a generator isn't a second video

    const auto program = CompileProgram(graph);
    CHECK(program.MainVideoNode() == video);
    REQUIRE(Order(program) == std::vector<std::string>{a, b});
    const auto& first = program.steps[0].inputs;
    REQUIRE(first.size() == 2);
    CHECK(first[0].feed == Feed::Video);
    CHECK_FALSE(StartsPicture(first[0].video)); // the video, as it is
    CHECK(first[1].feed == Feed::Video);
    CHECK(StartsPicture(first[1].video));
    const auto& second = program.steps[1].inputs;
    REQUIRE(second.size() == 2);
    CHECK(second[0].feed == Feed::Step);
    CHECK(second[1].feed == Feed::Video);
    CHECK(StartsPicture(second[1].video));
}

TEST_CASE("render program: a video switcher passes a generator into a preset")
{
    Graph graph;
    const auto top = WithTop(graph);
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    const auto video = AddNode(graph, NodeType::VideoSource, 0, 0);
    const auto generator = AddGenerator(graph);
    REQUIRE(Connect(graph, video, switcher, 0));
    REQUIRE(Connect(graph, generator, switcher, 1));
    REQUIRE(Connect(graph, switcher, top, kFeedback));
    CHECK(ValidateGraph(graph).empty());

    const auto first = CompileProgram(graph);
    CHECK(first.MainVideoNode() == video);
    CHECK_FALSE(StartsPicture(first.steps[0].inputs[0].video));
    const auto second = CompileProgram(graph, {{switcher, 1}});
    CHECK(second.videos.empty());
    REQUIRE(second.steps[0].inputs.size() == 1);
    CHECK(second.steps[0].inputs[0].feed == Feed::Video);
    CHECK(StartsPicture(second.steps[0].inputs[0].video));

    // A shader that takes an image, with nothing wired in, still feeds nothing.
    std::get<IsfShaderParams>(graph.Find(generator)->params).path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/invert.fs";
    CHECK(CompileProgram(graph, {{switcher, 1}}).steps[0].inputs[0].feed == Feed::Nothing);
}

TEST_CASE("render program: preset -> luma gate -> viewport runs the gate on the preset's frame")
{
    Scene scene;
    Graph& graph = scene.graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto preset = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    std::get<MilkdropPresetParams>(graph.Find(preset)->params).path = "/a.milk";
    const auto gate = AddNode(graph, NodeType::LumaGate, 0, 0);
    const auto shader = AddGenerator(graph, "invert.fs");
    REQUIRE(Connect(graph, preset, gate, 0));
    REQUIRE(Connect(graph, gate, shader, 0));
    REQUIRE(Connect(graph, shader, "viewport", 0));
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    REQUIRE(Connect(graph, lfo, gate, ParamInput(*graph.Find(gate), 0)));
    CHECK(ValidateGraph(graph).empty());

    const auto program = CompileProgram(graph);
    CHECK(program.errors.empty());
    REQUIRE(Order(program) == std::vector<std::string>{preset});
    CHECK_FALSE(program.ShowsPicture());
    REQUIRE(program.after.size() == 2); // the gate, then the ISF filter
    REQUIRE(program.after[0].effects.size() == 1);
    CHECK(program.after[0].effects[0].type == NodeType::LumaGate);
    CHECK(HasModulations({program.after[0]}));
    REQUIRE(program.after[1].isf.has_value());
    CHECK(program.after[1].isf->node == shader);
    CHECK(LanePlanOf(program, "scene").after == program.after);

    // The scene's preset is the one behind the effects: it plays, and its file is what gets loaded.
    scene.Refresh();
    CHECK(scene.FirstPreset() == "/a.milk");
    CHECK(Playable(scene));
    CHECK(ProgramPresets(scene, 0) == std::vector<std::filesystem::path>{"/a.milk"});
}

TEST_CASE("render program: A -> contrast -> B's feedback names A's step and runs the contrast on its frame")
{
    Graph graph;
    const auto b = WithTop(graph);
    const auto a = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto contrast = AddNode(graph, NodeType::Contrast, 0, 0);
    REQUIRE(Connect(graph, a, contrast, 0));
    REQUIRE(Connect(graph, contrast, b, kFeedback));
    CHECK(ValidateGraph(graph).empty());

    const auto program = CompileProgram(graph);
    CHECK(program.errors.empty());
    REQUIRE(Order(program) == std::vector<std::string>{a, b});
    CHECK(program.after.empty());
    REQUIRE(program.steps[1].inputs.size() == 1);
    const auto& input = program.steps[1].inputs[0];
    CHECK(input.feed == Feed::Step);
    CHECK(input.step == 0);
    REQUIRE(input.video.size() == 1);
    CHECK(input.video[0].effects == std::vector<EffectPass>{Def(NodeType::Contrast).pass(*graph.Find(contrast))});

    const LanePlan lane = LanePlanOf(program, "scene");
    REQUIRE(lane.chain.size() == 1);
    CHECK(lane.feeds == std::vector<StepFeed>{{PresetLayer::Feedback, {}, 0, input.video}});
    CHECK(lane.branches.empty());

    // Through effects, a loop of presets is still a loop.
    REQUIRE(Connect(graph, b, a, kOnTop));
    CHECK(CompileProgram(graph).errors.size() == 1);
}

TEST_CASE("render program: a preset switcher -> saturation -> viewport puts the saturation on whichever preset is live")
{
    Scene scene;
    Graph& graph = scene.graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    const auto saturation = AddNode(graph, NodeType::Saturation, 0, 0);
    REQUIRE(Connect(graph, switcher, saturation, 0));
    REQUIRE(Connect(graph, saturation, "viewport", 0));
    const auto first = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto second = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(graph, first, switcher, 0));
    REQUIRE(Connect(graph, second, switcher, 1));
    CHECK(ValidateGraph(graph).empty());
    scene.Refresh();
    CHECK(scene.viewportSwitcher == switcher);
    CHECK(scene.entries.size() == 2);

    for (int item = 0; item < 2; ++item)
    {
        const auto program = CompileProgram(graph, SelectionForItem(graph, item));
        CHECK(Order(program) == std::vector<std::string>{item == 0 ? first : second});
        REQUIRE(program.after.size() == 1);
        CHECK(program.after[0].effects[0].type == NodeType::Saturation);
    }
}

namespace {

/// A switcher of two sources, `types` by input, into the viewport or a node before it.
struct TwoPictures {
    Graph graph;
    std::string switcher;
    std::vector<std::string> sources;

    explicit TwoPictures(const std::vector<NodeType>& types)
    {
        AddNode(graph, NodeType::Viewport, 0, 0);
        switcher = AddNode(graph, NodeType::Switcher, 0, 0);
        REQUIRE(Connect(graph, switcher, "viewport", 0));

        for (const NodeType type : types)
        {
            const bool isVideo = type == NodeType::VideoSource;
            sources.push_back(isVideo ? AddNode(graph, type, 0, 0) : AddGenerator(graph));

            if (isVideo)
                std::get<VideoSourceParams>(graph.Find(sources.back())->params).source.path =
                    sources.back();

            REQUIRE(Connect(graph, sources.back(), switcher, static_cast<int>(sources.size()) - 1));
        }
    }

    /// The program from input 0 to 1, during a fade.
    [[nodiscard]] auto Fading() const -> RenderProgram
    {
        return CompileProgram(graph, {{switcher, SelectedInput(1, 0)}});
    }
};

/// The Video nodes of `program`'s videos, in order.
auto VideoNodesOf(const RenderProgram& program) -> std::vector<std::string>
{
    std::vector<std::string> nodes;

    for (const ShownVideo& video : program.videos)
        nodes.push_back(video.node);

    return nodes;
}

} // namespace

TEST_CASE("render program: two videos fading: a mix, the new one listed first")
{
    const TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const RenderProgram program = two.Fading();

    REQUIRE(VideoNodesOf(program) == std::vector{two.sources[1], two.sources[0]});
    CHECK_FALSE(program.videos[0].fadesOut);
    CHECK(program.videos[1].fadesOut);
    CHECK(program.videos[1].source.path == two.sources[0]);
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1);
    REQUIRE(program.picture->steps[0].blend);

    const BlendStep& fade = *program.picture->steps[0].blend;
    CHECK(fade.isFade);
    CHECK(fade.settings.mode == BlendMode::Crossfade);
    CHECK(fade.node == two.switcher);
    REQUIRE(fade.images.size() == 2);
    CHECK(fade.images[0].source == two.sources[0]);
    CHECK(fade.images[1].source == two.sources[1]);
    CHECK(LanePlanOf(program, "scene").videoNodes == VideoNodesOf(program));
}

TEST_CASE("render program: once a fade is over, the program is the one a cut gives")
{
    const TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto after = CompileProgram(two.graph, {{two.switcher, SelectedInput(1)}});

    CHECK(VideoNodesOf(after) == std::vector{two.sources[1]});
    REQUIRE(after.picture);
    CHECK(std::ranges::none_of(after.picture->steps,
                               [](const VideoStep& step) { return step.blend.has_value(); }));
}

TEST_CASE("render program: a video fading to a generator needs no second video")
{
    const TwoPictures two({NodeType::VideoSource, NodeType::IsfShader});
    const RenderProgram program = two.Fading();

    CHECK(VideoNodesOf(program) == std::vector{two.sources[0]});
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1);
    CHECK(program.picture->steps[0].blend);
}

TEST_CASE("render program: an effect after a fading switcher follows the mix")
{
    TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto invert = AddNode(two.graph, NodeType::Invert, 0, 0);
    REQUIRE(Connect(two.graph, two.switcher, invert, 0));
    REQUIRE(Connect(two.graph, invert, "viewport", 0));

    const RenderProgram program = two.Fading();
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 2);
    CHECK(program.picture->steps[0].blend);
    CHECK(program.picture->steps[1].effectNodes == std::vector<std::string>{invert});
}

TEST_CASE("render program: the mix follows its switcher's signal, and the plan stays the same")
{
    const TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const VideoStep step = two.Fading().picture->steps[0];

    CHECK(HasModulations({step}));
    CHECK(Modulated({step}, {})[0].blend->settings.amount == 1.f);
    CHECK(Modulated({step}, {{two.switcher, 0.25f}})[0].blend->settings.amount == 0.25f);
    CHECK(two.Fading() == two.Fading());
}

TEST_CASE("render program: a fading switcher into a Blend's A mixes first, then blends B over it")
{
    TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto blend = AddNode(two.graph, NodeType::Blend, 0, 0);
    const auto generator = AddGenerator(two.graph);
    REQUIRE(Connect(two.graph, two.switcher, blend, 0));
    REQUIRE(Connect(two.graph, generator, blend, 1));
    REQUIRE(Connect(two.graph, blend, "viewport", 0));

    const RenderProgram program = two.Fading();
    CHECK(VideoNodesOf(program) == std::vector{two.sources[1], two.sources[0]});
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 2);

    const auto& fade = program.picture->steps[0].blend;
    const auto& onTop = program.picture->steps[1].blend;
    REQUIRE(fade);
    REQUIRE(onTop);
    CHECK(fade->isFade);
    CHECK(fade->images.size() == 2);
    CHECK(onTop->node == blend);
    CHECK_FALSE(onTop->isFade);
    CHECK(onTop->images.size() == 1); // B: its A is the mix
}

TEST_CASE("render program: a fading switcher into a Blend's B still plays both videos")
{
    TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto blend = AddNode(two.graph, NodeType::Blend, 0, 0);
    REQUIRE(Connect(two.graph, AddGenerator(two.graph), blend, 0));
    REQUIRE(Connect(two.graph, two.switcher, blend, 1));
    REQUIRE(Connect(two.graph, blend, "viewport", 0));

    const RenderProgram program = two.Fading();
    CHECK(VideoNodesOf(program) == std::vector{two.sources[1], two.sources[0]});
}

TEST_CASE("render program: a switcher of videos over another video: all of them play")
{
    TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto video = AddNode(two.graph, NodeType::VideoSource, 0, 0);
    const auto blend = AddNode(two.graph, NodeType::Blend, 0, 0);
    REQUIRE(Connect(two.graph, video, blend, 0));
    REQUIRE(Connect(two.graph, two.switcher, blend, 1));
    REQUIRE(Connect(two.graph, blend, "viewport", 0));

    const RenderProgram program = two.Fading();
    CHECK(VideoNodesOf(program) == std::vector{video, two.sources[1], two.sources[0]});

    const auto afterFade = CompileProgram(two.graph, {{two.switcher, SelectedInput(1)}});
    CHECK(VideoNodesOf(afterFade) == std::vector{video, two.sources[1]});
}

TEST_CASE("render program: a video on both sides of a fade, or beside it, stays when it ends")
{
    TwoPictures two({NodeType::VideoSource, NodeType::VideoSource});
    const auto blend = AddNode(two.graph, NodeType::Blend, 0, 0);
    REQUIRE(Connect(two.graph, two.switcher, blend, 0));
    REQUIRE(Connect(two.graph, two.sources[0], blend, 1));
    REQUIRE(Connect(two.graph, blend, "viewport", 0));

    const RenderProgram program = two.Fading();
    REQUIRE(program.videos.size() == 2);
    CHECK_FALSE(program.videos[0].fadesOut);
    CHECK_FALSE(program.videos[1].fadesOut);
}

TEST_CASE("render program: two videos into one preset, and one into a preset feeding it")
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto top = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    const auto fed = AddNode(graph, NodeType::MilkdropPreset, 0, 0);
    std::vector<std::string> videos;

    for (int i = 0; i < 4; ++i)
        videos.push_back(AddNode(graph, NodeType::VideoSource, 0, 0));

    REQUIRE(Connect(graph, top, "viewport", 0));
    REQUIRE(Connect(graph, fed, top, static_cast<int>(PresetLayer::BeforeComposite)));
    REQUIRE(Connect(graph, videos[0], top, static_cast<int>(PresetLayer::Feedback)));
    REQUIRE(Connect(graph, videos[1], top, static_cast<int>(PresetLayer::OnTop)));
    REQUIRE(Connect(graph, videos[2], fed, static_cast<int>(PresetLayer::Feedback)));

    // The one wired to nothing doesn't play.
    const RenderProgram program = CompileProgram(graph);
    CHECK(VideoNodesOf(program) == std::vector{videos[0], videos[1], videos[2]});

    const LanePlan plan = LanePlanOf(program, "scene");
    REQUIRE(plan.branches.size() == 2);
    CHECK(plan.branches[0].source == videos[0]);
    CHECK(plan.branches[1].source == videos[1]);
    CHECK(plan.chain.at(0).branches.at(0).source == videos[2]);
}
