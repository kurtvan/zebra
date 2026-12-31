#include "app/nodes/AddMenu.hpp"

#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using gv::app::AddEntry;
using gv::app::AddEntryNode;
using gv::app::AddFolder;
using gv::app::AddFolderName;
using gv::app::AddLabel;
using gv::app::AddMenuEntries;
using gv::app::AddMenuFolders;
using gv::app::NodeUi;
using gv::app::NodeUis;
using gv::app::SearchAddMenu;
using gv::app::ShownAddFolders;
using gv::model::NodeType;

namespace {

auto Labels(const std::vector<AddEntry>& entries) -> std::vector<std::string>
{
    std::vector<std::string> labels;
    for (const AddEntry& entry : entries)
        labels.emplace_back(entry.item->label);
    return labels;
}

/// A graph with a viewport, as every scene has.
auto SceneGraph() -> gv::model::Graph
{
    gv::model::Graph graph;
    gv::model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    return graph;
}

} // namespace

TEST_CASE("every Add menu item is in a folder, and every one is reachable", "[add-menu]")
{
    const std::vector<AddEntry> entries = AddMenuEntries(gv::model::Graph{}); // no viewport: every item offered
    std::size_t items = 0;
    for (const NodeUi& ui : NodeUis())
    {
        INFO(gv::model::DisplayName(ui.type));
        // A new node type: set `ui.folder` in its src/app/nodes file to one of AddMenuFolders().
        CHECK(ui.folder != AddFolder::Unfiled);
        for (const auto& item : ui.addItems)
        {
            INFO(item.label);
            const bool neverOffered =
                item.available != nullptr && !item.available(gv::model::Graph{});
            if (neverOffered) // a Group: made by grouping nodes
                continue;
            CHECK(std::ranges::count(entries, AddEntry{&ui, &item}) == 1);
            ++items;
        }
    }
    CHECK(entries.size() == items);
    for (AddFolder folder : AddMenuFolders())
        CHECK(std::string(AddFolderName(folder)).size() > 0);
}

TEST_CASE("the Add menu's folders hold what the artist expects, in menu order", "[add-menu]")
{
    const std::vector<AddEntry> entries = AddMenuEntries(gv::model::Graph{});
    auto in = [&](AddFolder folder) {
        std::vector<AddEntry> found;
        for (const AddEntry& entry : entries)
            if (entry.ui->folder == folder)
                found.push_back(entry);
        return Labels(found);
    };
    CHECK(in(AddFolder::Video) ==
          std::vector<std::string>{"Video file", "Syphon video", "Image", "Text"});
    CHECK(in(AddFolder::Math) == std::vector<std::string>{"Sum", "Difference", "Multiply", "Divide",
                                                          "Log", "Absolute", "Sine"});
    CHECK(std::ranges::count(in(AddFolder::Signals), std::string("LFO")) == 1);
    CHECK(std::ranges::count(in(AddFolder::Routing), std::string("Viewport")) == 1);
    CHECK(std::ranges::count(in(AddFolder::Effects), std::string("Contrast")) == 1);

    // Folder by folder: the first entry is the Video folder's, the math ones come before routing.
    REQUIRE_FALSE(entries.empty());
    CHECK(entries.front().ui->folder == AddFolder::Video);
    CHECK(entries.back().ui->folder == AddFolder::Routing);
    CHECK(std::string(AddFolderName(AddFolder::Shaders)) == "Presets & shaders");
    CHECK(std::string(AddFolderName(AddFolder::Unfiled)) == "Other");
}

TEST_CASE("an Add menu folder whose items are all unavailable is hidden", "[add-menu]")
{
    // The viewport is offered only while the scene has none; with one, it's gone from Routing.
    const std::vector<AddEntry> withViewport = AddMenuEntries(SceneGraph());
    CHECK(std::ranges::count(Labels(withViewport), std::string("Viewport")) == 0);
    CHECK(withViewport.size() + 1 == AddMenuEntries(gv::model::Graph{}).size());

    // Folders with no entries aren't shown, and the rest keep their order.
    const NodeUi& video = gv::app::Ui(NodeType::VideoSource);
    const NodeUi& math = gv::app::Ui(NodeType::Math);
    const std::vector<AddEntry> some = {{&math, &math.addItems[0]}, {&video, &video.addItems[0]}};
    CHECK(ShownAddFolders(some) == std::vector<AddFolder>{AddFolder::Video, AddFolder::Math});
    CHECK(ShownAddFolders({}).empty());
    CHECK(ShownAddFolders(withViewport).size() == AddMenuFolders().size() - 1); // all but Other
}

TEST_CASE("Add menu search: matches names and folders, ignoring case, best first", "[add-menu]")
{
    const std::vector<AddEntry> entries = AddMenuEntries(SceneGraph());

    CHECK(Labels(SearchAddMenu(entries, "lfo")) == std::vector<std::string>{"LFO"});
    CHECK(Labels(SearchAddMenu(entries, "  LfO ")) == std::vector<std::string>{"LFO"});
    CHECK(SearchAddMenu(entries, "").empty());
    CHECK(SearchAddMenu(entries, "   ").empty());
    CHECK(SearchAddMenu(entries, "zzz").empty());

    // A folder's name finds everything in it, in menu order.
    CHECK(Labels(SearchAddMenu(entries, "math")) ==
          std::vector<std::string>{"Sum", "Difference", "Multiply", "Divide", "Log", "Absolute",
                                   "Sine"});

    // Names starting with it first, then a word starting with it, then containing it.
    std::vector<std::string> s = Labels(SearchAddMenu(entries, "s"));
    CHECK(std::erase(s, "Sphere distance") == 1); // among them, but too long for this table
    const std::vector<std::string> startingWithS{
        "Syphon video", "Sun light",  "Sphere",     "Subtract", "Smoothstep", "Sign",
        "Step",         "Smooth min", "Smooth max", "Sqrt",     "Sin",        "Scale",
        "Saturation",   "Smooth",     "Speed",      "Sum",      "Sine",       "Switcher"};
    REQUIRE(s.size() > startingWithS.size());
    const auto afterThem = s.begin() + static_cast<std::ptrdiff_t>(startingWithS.size());
    CHECK(std::vector<std::string>(s.begin(), afterThem) == startingWithS);
    CHECK(*afterThem == "ISF shader");

    // A name match beats a folder-only match.
    CHECK(Labels(SearchAddMenu(entries, "preset")) ==
          std::vector<std::string>{"Milkdrop preset", "ISF shader"});

    // Several words: each must be in the name or the folder.
    CHECK(Labels(SearchAddMenu(entries, "audio band")) == std::vector<std::string>{"Band"});
    CHECK(Labels(SearchAddMenu(entries, "video syphon")) ==
          std::vector<std::string>{"Syphon video"});
}

TEST_CASE("an Add menu item adds its node there, set up as it says", "[add-menu]")
{
    for (const AddEntry& entry : AddMenuEntries(SceneGraph()))
    {
        INFO(entry.item->label);
        gv::model::Graph graph = SceneGraph();
        const std::string id = AddEntryNode(graph, entry, 120.f, -40.f);
        const gv::model::Node* node = graph.Find(id);
        REQUIRE(node != nullptr);
        CHECK(node->type == entry.ui->type);
        CHECK(node->x == 120.f);
        CHECK(node->y == -40.f);
        CHECK(gv::model::ValidateGraph(graph).empty());
        CHECK(AddLabel(entry) == std::string("Add ") + gv::model::DisplayName(node->type));

        // Only a preset brings something along: the scene's audio, to hear.
        const bool isPreset = node->type == NodeType::MilkdropPreset;
        CHECK(graph.nodes.size() == (isPreset ? 3 : 2));
        CHECK(graph.wires.size() == (isPreset ? 1 : 0));

        gv::model::Node setUp = *node;
        if (entry.item->configure != nullptr)
            entry.item->configure(setUp);
        CHECK(setUp.params == node->params); // it was already
    }
}
