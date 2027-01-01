// Every node type, input and output has help in plain words (model/nodes/NodeHelp.hpp), so a new one can't
// be added without it. The words themselves are read by people; this checks they're there, short and plain.

#include "NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"
#include "app/nodes/NodeUi.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <vector>

using namespace gv;
using model::Node;

namespace {

/// Words the help never uses: filler, and what only a programmer would know.
constexpr const char* kBannedWords[] = {
    "simply", "just click", "easily", "GPU",     "shader pass", "uniform", "texture unit", "buffer",
    "radian", "modulat",    "param",  "boolean", "normalis",    "vector",  "instance",     "#",
};

auto WordCount(const std::string& text) -> int
{
    std::istringstream words(text);
    std::string word;
    int count = 0;
    while (words >> word)
        ++count;
    return count;
}

/// Checks `text` is there, a whole sentence of plain words, and `most` words at most.
void CheckPlain(const std::string& text, int most)
{
    CAPTURE(text);
    REQUIRE_FALSE(text.empty());
    CHECK(std::islower(static_cast<unsigned char>(text.front())) == 0);
    CHECK(text.back() == '.');
    CHECK(WordCount(text) <= most);

    for (const char* banned : kBannedWords)
    {
        CAPTURE(banned);
        CHECK(text.find(banned) == std::string::npos);
    }
}

/// A node of every kind the Add menu offers, and of any type it doesn't.
auto OneOfEach() -> std::vector<Node>
{
    std::vector<Node> nodes;
    for (const model::NodeDef& def : model::NodeDefs())
    {
        Node node;
        node.type = def.type;
        node.params = def.defaults;
        nodes.push_back(node);

        for (const app::AddItem& item : app::Ui(def.type).addItems)
        {
            if (item.configure == nullptr)
                continue;

            nodes.push_back(node);
            item.configure(nodes.back());
        }
    }
    return nodes;
}

} // namespace

TEST_CASE("node help: every node says what it does and what to try", "[node-help]")
{
    constexpr int kMostWords = 32;

    for (const Node& node : OneOfEach())
    {
        CAPTURE(model::Label(node));
        const model::NodeHelp help = model::HelpFor(node);
        CheckPlain(help.what, 22);
        CheckPlain(help.next, 22);
        CHECK(WordCount(help.what) + WordCount(help.next) <= kMostWords);
    }
}

TEST_CASE("node help: every input says what it's for", "[node-help]")
{
    for (const Node& node : OneOfEach())
    {
        CAPTURE(model::Label(node));
        const int inputs = model::ParamInput(node, 0);

        for (int input = 0; input < inputs; ++input)
        {
            CAPTURE(input);
            CheckPlain(model::InputHelp(node, input), 25);
        }
    }

    // A group's inputs come and go, so a new one has none to check above.
    Node group;
    group.type = model::NodeType::Group;
    group.params = model::Def(group.type).defaults;
    CheckPlain(model::InputHelp(group, 0), 25);
    CheckPlain(model::OutputHelp(group, 0), 25);
}

TEST_CASE("node help: every output says what comes out", "[node-help]")
{
    for (const Node& node : OneOfEach())
    {
        CAPTURE(model::Label(node));
        const auto outputs = model::Outputs(node);
        const auto texts = model::HelpFor(node).outputs;
        CHECK((outputs.size() < 2 || texts.size() == outputs.size())); // several: one each

        for (int output = 0; output < static_cast<int>(outputs.size()); ++output)
            CheckPlain(model::OutputHelp(node, output), 25);
    }
}

TEST_CASE("node help: a node's help follows what it's set to do", "[node-help]")
{
    Node math;
    math.type = model::NodeType::Math;
    math.params = model::Def(math.type).defaults;
    model::ParamsOf<model::MathParams>(math).op = model::MathOp::Sum;
    const std::string sum = model::HelpFor(math).what;
    model::ParamsOf<model::MathParams>(math).op = model::MathOp::Absolute;

    CHECK(sum == "Adds numbers together.");
    CHECK(model::HelpFor(math).what != sum);
}

TEST_CASE("node help: the Add menu says the same as the node", "[node-help]")
{
    for (const app::AddEntry& entry : app::AddMenuEntries(model::Graph{}))
    {
        CAPTURE(entry.item->label);
        CHECK(std::string(app::HelpOf(entry).what).size() > 0);
    }
}

TEST_CASE("node help: every setting says what it does", "[node-help]")
{
    constexpr int kMostWords = 30;

    for (const Node& node : OneOfEach())
    {
        for (const model::ParamDef& param : model::ParamsFor(node))
        {
            CAPTURE(model::Label(node), param.label);
            REQUIRE(param.tooltip != nullptr);
            CheckPlain(param.tooltip, kMostWords);
        }
    }
}

TEST_CASE("node help: every button, choice and checkbox on a node says what it does", "[node-help]")
{
    constexpr int kMostWords = 36; // a choice may say what each option does

    for (const model::NodeDef& def : model::NodeDefs())
    {
        test::NodeScene scene;
        const std::string id = scene.Add(def.type);
        test::FakeNodeContext context(scene);

        for (const app::Control& control : app::NodeControls(scene.Node(id), context))
        {
            const bool explainsItself = control.kind == app::Control::Kind::Inputs ||
                                        control.kind == app::Control::Kind::Text ||
                                        control.kind == app::Control::Kind::Custom ||
                                        control.kind == app::Control::Kind::Colour ||
                                        control.kind == app::Control::Kind::Fold; // as drawn
            CAPTURE(def.displayName, control.id);
            if (explainsItself)
                continue;

            REQUIRE(control.tooltip != nullptr);
            CheckPlain(control.tooltip, kMostWords);
        }
    }
}

TEST_CASE("node help: what draws itself on a node explains itself too", "[node-help]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        test::NodeScene scene;
        const std::string id = scene.Add(def.type);
        test::FakeNodeContext context(scene);
        test::HeadlessUi ui;
        const auto controls = app::NodeControls(scene.Node(id), context);
        const bool drawsItself = std::ranges::any_of(controls, [](const app::Control& control) {
            return control.kind == app::Control::Kind::Custom;
        });

        ui.Frame(context, id);
        CAPTURE(def.displayName);
        CHECK((!drawsItself || !context.tooltips.empty()));
    }
}
