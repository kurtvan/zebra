#include "app/Settings.hpp"
#include "library/LibraryPane.hpp"
#include "model/Performance.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <unistd.h>

using namespace gv::library;
namespace fs = std::filesystem;
namespace model = gv::model;

namespace {

const fs::path kFixtures = GV_TEST_FIXTURES_DIR;

/// Two library folders: presets and shaders in one, a video in the other.
struct TwoFolders
{
    fs::path dir = fs::temp_directory_path() / ("gv_test_library_pane_" + std::to_string(getpid()));
    fs::path packs = dir / "Packs";
    fs::path clips = dir / "Clips";
    Library library;

    TwoFolders()
    {
        fs::remove_all(dir);
        for (const auto& [to, from] : std::vector<std::pair<fs::path, const char*>>{{packs / "Milk/Warm/red.milk", "presets/red.milk"},
                                                                                     {packs / "Milk/feedback.milk", "presets/feedback.milk"},
                                                                                     {packs / "Shaders/invert.fs", "isf/invert.fs"},
                                                                                     {packs / "Shaders/gradient.fs", "isf/gradient.fs"},
                                                                                     {clips / "two-seconds.mp4", "video/two-seconds.mp4"}})
        {
            fs::create_directories(to.parent_path());
            fs::copy_file(kFixtures / from, to);
        }
        library = Library::Scan(std::vector<fs::path>{packs, clips}, Library());
    }

    auto Names(const PaneControls& controls, const std::set<std::string>& favourites = {}) const -> std::vector<std::string>
    {
        std::vector<std::string> names;
        for (int i : Search(library, PaneQuery(controls), favourites))
            names.push_back(library.Items()[static_cast<size_t>(i)].name);
        return names;
    }
};

} // namespace

TEST_CASE("Library pane: the query follows the search, type chips, filter and folder")
{
    PaneControls controls;
    CHECK(PaneQuery(controls) == Query());
    controls.text = "red";
    controls.chips = {kShaderType, kVideoType};
    controls.filter = PaneFilter::Recent;
    Query query = PaneQuery(controls);
    CHECK((query.text == "red" && query.types == controls.chips && query.recentOnly && !query.favouritesOnly && !query.inShowOnly));
    controls.filter = PaneFilter::Favourites;
    CHECK(PaneQuery(controls).favouritesOnly);
    controls.filter = PaneFilter::InShow;
    CHECK(PaneQuery(controls).inShowOnly);

    // Categories are within a library folder: without one they don't apply.
    controls.category = "Milk";
    controls.subcategory = "Warm";
    CHECK(PaneQuery(controls).category.empty());
    controls.folder = "/library/Packs";
    query = PaneQuery(controls);
    CHECK((query.folder == "/library/Packs" && query.category == "Milk" && query.subcategory == "Warm"));

    // Against a library: chips and folders choose what shows.
    TwoFolders f;
    REQUIRE(f.library.Items().size() == 5);
    CHECK(f.Names({}).size() == 5);
    CHECK(f.Names({.chips = {kShaderType}}) == std::vector<std::string>{"gradient", "invert"});
    CHECK(f.Names({.chips = {kShaderType, kVideoType}}).size() == 3);
    CHECK(f.Names({.folder = IdForFile(f.clips)}) == std::vector<std::string>{"two-seconds"});
    CHECK(f.Names({.folder = IdForFile(f.packs), .category = "Milk", .subcategory = "Warm"}) == std::vector<std::string>{"red"});
}

TEST_CASE("Library pane: the folder tree has each library folder, and the open one's categories")
{
    TwoFolders f;
    const std::string packs = IdForFile(f.packs);
    const std::string clips = IdForFile(f.clips);
    CHECK(PaneRows(f.library, {}, {}, {}) == std::vector<PaneRow>{{{}, {}, {}, 0, 5}, {packs, {}, {}, 1, 4}, {clips, {}, {}, 1, 1}});
    CHECK(PaneRows(f.library, {}, packs, "Milk") == std::vector<PaneRow>{{{}, {}, {}, 0, 5},
                                                                         {packs, {}, {}, 1, 4},
                                                                         {packs, "Milk", {}, 2, 2},
                                                                         {packs, "Milk", "Warm", 3, 1},
                                                                         {packs, "Shaders", {}, 2, 2},
                                                                         {clips, {}, {}, 1, 1}});
    // Only the chosen types count.
    CHECK(PaneRows(f.library, {kVideoType}, packs, {}) == std::vector<PaneRow>{{{}, {}, {}, 0, 1}, {packs, {}, {}, 1, 0}, {clips, {}, {}, 1, 1}});

    // The list view's facts, per type.
    CHECK(ItemFacts(*f.library.Find(IdForFile(f.packs / "Shaders/invert.fs"))) == "filter");
    CHECK(ItemFacts(*f.library.Find(IdForFile(f.clips / "two-seconds.mp4"))) == "0:02");
}

TEST_CASE("Library pane: right-click favourites work for every type")
{
    TwoFolders f;
    Favourites favourites;
    const std::string video = IdForFile(f.clips / "two-seconds.mp4");
    CHECK(std::string(FavouriteLabel(favourites, video)) == "Add to Favourites");
    favourites.Toggle(video);
    favourites.Toggle(IdForFile(f.packs / "Shaders/invert.fs"));
    CHECK(std::string(FavouriteLabel(favourites, video)) == "Remove from Favourites");
    CHECK(f.Names({.filter = PaneFilter::Favourites}, favourites.Ids()) == std::vector<std::string>{"invert", "two-seconds"});
    favourites.Toggle(video);
    CHECK(std::string(FavouriteLabel(favourites, video)) == "Add to Favourites");
    CHECK(f.Names({.filter = PaneFilter::Favourites}, favourites.Ids()) == std::vector<std::string>{"invert"});
}

TEST_CASE("Library pane: dropping a file makes the node of its type, or changes a node of that type")
{
    TwoFolders f;
    model::Performance performance;
    performance.scenes.emplace_back();
    const auto add = [&](const fs::path& file) -> const model::Node* {
        const std::string id = AddMediaNode(performance, 0, 10.f, 20.f, file);
        return id.empty() ? nullptr : performance.scenes[0].graph.Find(id);
    };

    const fs::path preset = f.packs / "Milk/Warm/red.milk";
    const auto* node = add(preset);
    REQUIRE(node != nullptr);
    CHECK((node->type == model::NodeType::MilkdropPreset && model::ParamsOf<model::MilkdropPresetParams>(*node).path == preset));
    const fs::path shader = f.packs / "Shaders/invert.fs";
    node = add(shader);
    REQUIRE(node != nullptr);
    CHECK((node->type == model::NodeType::IsfShader && model::ParamsOf<model::IsfShaderParams>(*node).path == shader));
    node = add(f.clips / "two-seconds.mp4");
    REQUIRE(node != nullptr);
    CHECK((node->type == model::NodeType::VideoSource && node->x == 10.f && node->y == 20.f));
    CHECK(model::ParamsOf<model::VideoSourceParams>(*node).source.path == f.clips / "two-seconds.mp4");
    node =
        add(f.dir / "Beach.JPG"); // the library doesn't list images, but a drop makes an Image node
    REQUIRE(node != nullptr);
    CHECK((node->type == model::NodeType::Image &&
           model::ParamsOf<model::ImageParams>(*node).path == f.dir / "Beach.JPG"));
    CHECK(std::ranges::count(ShowFiles(performance), f.dir / "Beach.JPG") ==
          1); // the show's media include it
    CHECK(add(f.dir / "notes.txt") == nullptr);
    CHECK(AddMediaNode(performance, 3, 0.f, 0.f, preset).empty());

    const std::string shaderNode = AddMediaNode(performance, 0, 0.f, 0.f, shader);
    const fs::path gradient = f.packs / "Shaders/gradient.fs";
    CHECK(UseMediaFile(performance, 0, shaderNode, gradient));
    CHECK(model::ParamsOf<model::IsfShaderParams>(*performance.scenes[0].graph.Find(shaderNode)).path == gradient);
    CHECK_FALSE(UseMediaFile(performance, 0, shaderNode, preset));
}

TEST_CASE("Library pane: in this show, files outside the library are listed and missing ones marked")
{
    TwoFolders f;
    const fs::path outside = f.dir / "Elsewhere/loose.fs";
    fs::create_directories(outside.parent_path());
    fs::copy_file(kFixtures / "isf/invert.fs", outside);
    const auto files = InThisShow(f.library, {f.packs / "Milk/Warm/red.milk", outside, f.dir / "Elsewhere/gone.milk"});
    const auto items = OutsideItems(files, {});
    REQUIRE(items.size() == 2);
    CHECK((items[0].name == "loose" && items[0].type == kShaderType && !items[0].missing));
    CHECK((items[1].name == "gone" && items[1].missing));
    CHECK(OutsideItems(files, {kPresetType}).size() == 1);
}

TEST_CASE("Library pane: folders are added and removed in the settings")
{
    gv::app::Settings settings;
    CHECK(settings.AddLibraryFolder("/a/Presets"));
    CHECK(settings.AddLibraryFolder("/b/Videos"));
    CHECK_FALSE(settings.AddLibraryFolder("/a/./Presets")); // already there
    CHECK(settings.libraryFolders == std::vector<fs::path>{"/a/Presets", "/b/Videos"});
    CHECK(settings.RemoveLibraryFolder("/a/Presets"));
    CHECK_FALSE(settings.RemoveLibraryFolder("/a/Presets"));
    CHECK(settings.libraryFolders == std::vector<fs::path>{"/b/Videos"});
}
