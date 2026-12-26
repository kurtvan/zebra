// The Milkdrop preset node's favourites: the browser's Favourites row and stars, ◀ ▶ and Random through
// them, and what the show file keeps. The rest of the node is in test_milkdrop_preset.cpp.

#include "NodeTestKit.hpp"

#include "library/PresetStepping.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

#include <unistd.h>

using namespace gv;
using model::NodeType;

namespace {

constexpr const char* kRowHelp = "◀ ▶ and Random go through your favourites, from every folder.";
constexpr const char* kNextHelp = "Goes on to the next favourite, in the list's order.";
constexpr const char* kPreviousHelp = "Goes back to the favourite before, in the list's order.";
constexpr const char* kRandomHelp = "Picks any of your favourites.";

/// A library of A/one, A/two (broken), B/three and B/four, read into memory.
auto FavouriteLibrary() -> library::Library
{
    // One folder per process: ctest runs these tests in parallel.
    const auto dir = std::filesystem::temp_directory_path() /
                     ("gv_test_node_favourites_" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    for (const char* file : {"A/one.milk", "A/two.milk", "B/three.milk", "B/four.milk"})
    {
        std::filesystem::create_directories((dir / file).parent_path());
        std::ofstream(dir / file) << "[preset00]\n";
    }
    auto presets = library::Library::Scan(dir, library::Library());
    presets.Record(dir / "A/two.milk", 0.0, "Could not parse");
    std::filesystem::remove_all(dir);
    return presets;
}

auto At(const library::Library& presets, const char* relative) -> std::filesystem::path
{
    return presets.Folders().front() / relative;
}

auto IdOf(const library::Library& presets, const char* relative) -> std::string
{
    return presets.IdForPath(At(presets, relative));
}

auto Params(const model::Node& node) -> const model::MilkdropPresetParams&
{
    return model::ParamsOf<model::MilkdropPresetParams>(node);
}

/// A Milkdrop node on A/one, with the library and a headless UI.
struct FavouriteNode {
    library::Library presets = FavouriteLibrary();
    test::NodeScene scene;
    std::string id = scene.Add(NodeType::MilkdropPreset, [this](model::Node& n) {
        model::ParamsOf<model::MilkdropPresetParams>(n).path = At(presets, "A/one.milk");
    });
    test::FakeNodeContext context{scene};
    test::HeadlessUi ui;

    FavouriteNode()
    {
        context.presetLibrary = &presets;
    }

    void Favour(std::initializer_list<const char*> files)
    {
        for (const char* file : files)
            context.favouriteIds.insert(IdOf(presets, file));
    }

    void ChooseFavourites()
    {
        model::ParamsOf<model::MilkdropPresetParams>(scene.Node(id)).favourites = true;
    }

    /// The texts explained in one frame.
    auto Frame() -> std::set<std::string>
    {
        context.tooltips.clear();
        context.itemRects.clear();
        ui.Frame(context, id);
        return {context.tooltips.begin(), context.tooltips.end()};
    }

    void Click(const std::string& help)
    {
        ui.Click(context, id, test::HeadlessUi::Centre(context, help));
    }

    auto Path() -> std::filesystem::path
    {
        return Params(scene.Node(id)).path;
    }
};

} // namespace

TEST_CASE("milkdrop favourites: listed and stepped from every folder, in the list's order",
          "[node:milkdrop-preset]")
{
    const auto presets = FavouriteLibrary();
    const std::set<std::string> favourites{IdOf(presets, "A/one.milk"), IdOf(presets, "A/two.milk"),
                                           IdOf(presets, "B/three.milk"), "gone/away.milk"};

    const auto listed = library::Search(presets, library::FavouritesQuery(), favourites);
    REQUIRE(listed.size() == 3);

    // The broken A/two is listed, but stepping passes it by.
    const auto one = At(presets, "A/one.milk");
    const auto three = At(presets, "B/three.milk");
    CHECK(library::StepFavourite(presets, favourites, one, 1) == three);
    CHECK(library::StepFavourite(presets, favourites, three, 1) == one);
    CHECK(library::StepFavourite(presets, favourites, At(presets, "B/four.milk"), 1) == one);
    CHECK(library::StepFavourite(presets, favourites, At(presets, "B/four.milk"), -1) == three);

    std::mt19937 random(1);
    for (int i = 0; i < 20; ++i)
        CHECK(library::RandomFavourite(presets, favourites, one, random) == three);
}

TEST_CASE("milkdrop favourites: with one or none, stepping only goes somewhere new",
          "[node:milkdrop-preset]")
{
    const auto presets = FavouriteLibrary();
    const auto one = At(presets, "A/one.milk");
    const std::set<std::string> only{IdOf(presets, "A/one.milk")};
    std::mt19937 random(1);

    CHECK_FALSE(library::StepFavourite(presets, {}, one, 1));
    CHECK_FALSE(library::RandomFavourite(presets, {}, one, random));
    CHECK_FALSE(library::StepFavourite(presets, only, one, 1));
    CHECK_FALSE(library::RandomFavourite(presets, only, one, random));
    CHECK(library::StepFavourite(presets, only, At(presets, "B/four.milk"), 1) == one);
}

TEST_CASE("milkdrop favourites: choosing the row is one edit, and ▶ then goes through them",
          "[node:milkdrop-preset]")
{
    FavouriteNode node;
    node.Favour({"A/one.milk", "B/three.milk", "B/four.milk"});
    node.context.browsers[node.id].open = true;
    node.Frame();

    node.Click(kRowHelp);
    REQUIRE(node.context.edits.size() == 1);
    CHECK(node.context.LastEdit() == "Choose Preset Folder");
    CHECK(Params(node.scene.Node(node.id)).favourites);
    CHECK(node.Path() == At(node.presets, "A/one.milk")); // the preset stays

    node.Frame();
    node.Click(kNextHelp);
    CHECK(node.Path() == At(node.presets, "B/four.milk"));
    node.Click(kPreviousHelp);
    CHECK(node.Path() == At(node.presets, "A/one.milk"));
    node.Click(kRandomHelp);
    CHECK(node.Path().parent_path().filename() == "B");
    CHECK(node.context.edits.size() == 4);

    // A folder row leaves the favourites again.
    node.Frame();
    node.Click("◀ ▶ step through B and its subfolders.");
    CHECK_FALSE(Params(node.scene.Node(node.id)).favourites);
    CHECK(Params(node.scene.Node(node.id)).folder == "B");
}

TEST_CASE("milkdrop favourites: the search looks through them, whatever Whole library says",
          "[node:milkdrop-preset]")
{
    FavouriteNode node;
    node.Favour({"A/one.milk", "B/three.milk"});
    node.ChooseFavourites();
    auto& browser = node.context.browsers[node.id];
    browser.open = true;
    browser.list = true;
    browser.wholeLibrary = true;

    auto shown = node.Frame();
    CHECK(shown.contains("one"));
    CHECK(shown.contains("three"));
    CHECK_FALSE(shown.contains("four"));

    browser.search = "three";
    shown = node.Frame();
    CHECK(shown.contains("three"));
    CHECK_FALSE(shown.contains("one"));
    CHECK_FALSE(shown.contains("four"));
}

TEST_CASE("milkdrop favourites: a star on each preset adds or removes it, without an edit",
          "[node:milkdrop-preset]")
{
    FavouriteNode node;
    auto& browser = node.context.browsers[node.id];
    browser.open = true;

    for (const bool list : {false, true})
    {
        browser.list = list;
        node.context.favouriteIds.clear();
        node.Frame();
        node.Frame();

        node.Click("Adds one to your favourites.");
        CHECK(node.context.favouriteIds.contains(IdOf(node.presets, "A/one.milk")));
        node.Frame();
        node.Click("Takes one off your favourites.");
        CHECK(node.context.favouriteIds.empty());
    }

    CHECK(node.context.edits.empty()); // favourites are the app's, not the show's
}

TEST_CASE("milkdrop favourites: removing one from their list keeps the scroll and the preset",
          "[node:milkdrop-preset]")
{
    FavouriteNode node;
    node.Favour({"A/one.milk", "B/three.milk", "B/four.milk"});
    node.ChooseFavourites();
    auto& browser = node.context.browsers[node.id];
    browser.open = true;
    browser.list = true;
    node.Frame();

    node.Click("Takes one off your favourites.");
    const auto shown = node.Frame();
    CHECK_FALSE(shown.contains("one"));
    CHECK(shown.contains("three"));
    CHECK(browser.presetScroll == 0.f);
    CHECK(node.Path() == At(node.presets, "A/one.milk"));
    CHECK(node.context.edits.empty());
}

TEST_CASE("milkdrop favourites: greyed buttons keep the preset and say why",
          "[node:milkdrop-preset]")
{
    FavouriteNode node;
    node.ChooseFavourites();

    auto check = [&](const char* why) {
        const auto shown = node.Frame();
        CHECK(shown.contains(why));
        node.Click(why);
        CHECK(node.context.edits.empty());
    };

    check("Greyed out: none of your favourites are in the library on this Mac.");
    node.Favour({"A/one.milk"});
    check("Greyed out: this preset is your only favourite.");
    node.Favour({"A/two.milk"});
    check("Greyed out: none of your other favourites can be loaded.");
    node.context.presetLibrary = nullptr;
    check("Greyed out: there's no preset library yet.");
}

TEST_CASE("milkdrop favourites: saved in the show beside the folder, which older Zebras read",
          "[node:milkdrop-preset]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::MilkdropPreset, [](model::Node& n) {
        auto& params = model::ParamsOf<model::MilkdropPresetParams>(n);
        params.path = "/p.milk";
        params.folder = "Favourites"; // a real folder of that name stays a folder
    }));
    CHECK(test::RoundTrip(node) == node);
    CHECK_FALSE(Params(test::RoundTrip(node)).favourites);

    model::ParamsOf<model::MilkdropPresetParams>(node).favourites = true;
    CHECK(test::RoundTrip(node) == node);

    const auto [old, issues] =
        test::ReadNode(NodeType::MilkdropPreset, {{"path", "/p.milk"}, {"folder", "Favourites"}});
    CHECK(issues.empty());
    CHECK_FALSE(Params(old).favourites);
}
