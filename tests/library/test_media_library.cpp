#include "app/Settings.hpp"
#include "library/Library.hpp"
#include "library/PresetStepping.hpp"
#include "model/Performance.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace gv::library;
namespace fs = std::filesystem;

namespace {

const fs::path kFixtures = GV_TEST_FIXTURES_DIR;

/// A fresh temp folder per process (ctest runs tests in parallel).
auto TempDir(const char* name) -> fs::path
{
    const auto dir = fs::temp_directory_path() / (std::string(name) + "_" + std::to_string(getpid()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

void Put(const fs::path& to, const fs::path& from = {})
{
    fs::create_directories(to.parent_path());
    if (from.empty())
        std::ofstream(to) << "x\n";
    else
        fs::copy_file(from, to, fs::copy_options::overwrite_existing);
}

/// The ids of `indices` into library.Items().
auto Ids(const Library& library, const std::vector<int>& indices) -> std::vector<std::string>
{
    std::vector<std::string> ids;
    for (int i : indices)
        ids.push_back(library.Items()[static_cast<size_t>(i)].id);
    return ids;
}

} // namespace

TEST_CASE("one index holds the presets, videos and shaders of a folder, with what each type knows")
{
    const auto dir = TempDir("gv_test_media_fixture");
    Put(dir / "Milk/Warm/Ann - red.milk", kFixtures / "presets/red.milk");
    Put(dir / "Clips/two-seconds.mp4", kFixtures / "video/two-seconds.mp4");
    Put(dir / "Shaders/Color/invert.fs", kFixtures / "isf/invert.fs");
    Put(dir / "Shaders/gradient.fs", kFixtures / "isf/gradient.fs");
    Put(dir / "notes.txt");

    const auto library = Library::Scan({dir}, Library());
    REQUIRE(library.Items().size() == 4);
    REQUIRE(library.Presets().size() == 1);
    const auto* preset = library.Find(IdForFile(dir / "Milk/Warm/Ann - red.milk"));
    const auto* video = library.Find(IdForFile(dir / "Clips/two-seconds.mp4"));
    const auto* invert = library.Find(IdForFile(dir / "Shaders/Color/invert.fs"));
    const auto* gradient = library.Find(IdForFile(dir / "Shaders/gradient.fs"));
    REQUIRE((preset && video && invert && gradient));
    CHECK(preset->type == kPresetType);
    CHECK((preset->category == "Milk" && preset->subcategory == "Warm" && preset->author == "Ann" && preset->name == "red"));
    CHECK(video->type == kVideoType);
    CHECK(video->name == "two-seconds");
    CHECK(video->seconds == Catch::Approx(2.0).margin(0.1));
    CHECK(invert->type == kShaderType);
    CHECK((invert->kind == "filter" && invert->author == "Zebra tests" && invert->category == "Shaders" && invert->subcategory == "Color"));
    CHECK(gradient->kind == "generator");

    // The type filter takes any combination; none is every type.
    Query query;
    CHECK(Search(library, query, Marks{}).size() == 4);
    query.types = {kVideoType, kShaderType};
    CHECK(Ids(library, Search(library, query, Marks{})) == std::vector<std::string>{invert->id, gradient->id, video->id});
    query.types = {kPresetType};
    CHECK(Ids(library, Search(library, query, Marks{})) == std::vector<std::string>{preset->id});

    // Search, across types.
    query = {};
    query.text = "zebra";
    CHECK(Ids(library, Search(library, query, Marks{})) == std::vector<std::string>{invert->id, gradient->id});

    // Favourites, for any type.
    Favourites favourites;
    favourites.Toggle(video->id);
    favourites.Toggle(invert->id);
    query = {};
    query.favouritesOnly = true;
    query.types = {kVideoType};
    CHECK(Ids(library, Search(library, query, Marks{&favourites.Ids()})) == std::vector<std::string>{video->id});

    // Recently used: most recent first, and it's kept.
    RecentlyUsed recent;
    recent.Use(invert->id, 100);
    recent.Use(video->id, 300);
    recent.Use(preset->id, 200);
    REQUIRE(recent.Save(dir / "recent.json").empty());
    RecentlyUsed loaded;
    REQUIRE(loaded.Load(dir / "recent.json"));
    query = {};
    query.recentOnly = true;
    CHECK(Ids(library, Search(library, query, Marks{nullptr, &loaded})) == std::vector<std::string>{video->id, preset->id, invert->id});

    // In this show: the show's files, with the missing ones marked.
    gv::model::Performance show;
    show.scenes.emplace_back();
    gv::model::AddPreset(show.scenes[0].graph, 0.f, 0.f, preset->id);
    auto& shader = show.scenes[0].graph.nodes.emplace_back();
    shader.type = gv::model::NodeType::IsfShader;
    shader.params = gv::model::IsfShaderParams{dir / "Shaders/gone.fs"};
    auto& clip = show.scenes[0].graph.nodes.emplace_back(); // a Video node's file, wired or not
    clip.type = gv::model::NodeType::VideoSource;
    clip.params = gv::model::VideoSourceParams{{gv::model::VideoSourceType::File, video->id}};
    const auto files = ShowFiles(show);
    REQUIRE(files.size() == 3);
    const auto inShow = InThisShow(library, files);
    REQUIRE(inShow.size() == 3); // sorted by path
    CHECK((inShow[0].item == video && !inShow[0].missing));
    CHECK((inShow[1].item == preset && !inShow[1].missing));
    CHECK((inShow[2].item == nullptr && inShow[2].missing && inShow[2].type == kShaderType));
    std::set<std::string> showIds;
    for (const auto& file : inShow)
        showIds.insert(file.id);
    query = {};
    query.inShowOnly = true;
    CHECK(Ids(library, Search(library, query, Marks{nullptr, nullptr, &showIds})) == std::vector<std::string>{preset->id, video->id});
    fs::remove_all(dir);
}

TEST_CASE("the same file in two folders keeps two ids; a folder inside another doesn't count twice")
{
    const auto dir = TempDir("gv_test_media_folders");
    Put(dir / "a/X/same.milk");
    Put(dir / "b/X/same.milk");
    const auto library = Library::Scan({dir / "a", dir / "b", dir / "a/X"}, Library());
    REQUIRE(library.Items().size() == 2);
    const auto* first = library.Find(IdForFile(dir / "a/X/same.milk"));
    const auto* second = library.Find(IdForFile(dir / "b/X/same.milk"));
    REQUIRE((first && second));
    CHECK(first != second);
    CHECK(library.IdForPath(dir / "b/X/same.milk") == second->id);
    CHECK(second->relative == "X/same.milk");
    CHECK(FolderRows(library, "X") == std::vector<FolderRow>{{"", "", 0, 2}, {"X", "", 1, 2}});

    // Rescanning with the folders in another order keeps every id.
    const auto rescanned = Library::Scan(std::vector<fs::path>{dir / "b", dir / "a"}, library);
    CHECK(rescanned.Find(first->id) != nullptr);
    CHECK(rescanned.Find(second->id) != nullptr);
    fs::remove_all(dir);
}

TEST_CASE("the output window's display is remembered, and settings without one still load")
{
    const auto dir = TempDir("gv_test_output_display");
    const auto file = dir / "settings.json";

    std::ofstream(file) << R"({"gain": 2.0})";
    auto settings = gv::app::Settings::Load(file);
    CHECK(settings.outputDisplay == gv::app::RememberedDisplay{});

    settings.outputDisplay = {"uuid-projector", "Projector", true};
    REQUIRE(settings.Save(file).empty());
    CHECK(gv::app::Settings::Load(file).outputDisplay == settings.outputDisplay);

    std::ofstream(file) << R"({"gain": 2.0, "outputDisplay": "not an object"})";
    CHECK(gv::app::Settings::Load(file).gain == 2.0f);
    fs::remove_all(dir);
}

TEST_CASE("the old preset folder becomes the first library folder, and old favourites and stats follow")
{
    const auto dir = TempDir("gv_test_media_migration");
    std::ofstream(dir / "settings.json") << R"({"libraryRoot": "/old/presets", "gain": 2.0})";
    auto settings = gv::app::Settings::Load(dir / "settings.json");
    CHECK(settings.libraryFolders == std::vector<fs::path>{"/old/presets"});
    settings.libraryFolders.push_back("/more");
    REQUIRE(settings.Save(dir / "settings.json").empty());
    CHECK(gv::app::Settings::Load(dir / "settings.json").libraryFolders == std::vector<fs::path>{"/old/presets", "/more"});

    std::ofstream(dir / "favourites.json") << R"({"favourites": ["A/b.milk", "/elsewhere/c.fs"]})";
    Favourites favourites;
    REQUIRE(favourites.Load(dir / "favourites.json"));
    CHECK(favourites.MigrateRelativeIds("/old/presets"));
    CHECK(favourites.Ids() == std::set<std::string>{"/old/presets/A/b.milk", "/elsewhere/c.fs"});
    CHECK_FALSE(favourites.MigrateRelativeIds("/old/presets"));

    std::ofstream(dir / "library.json") << R"({"format": 3, "root": "/old/presets", "presets": [
        {"id": "A/b.milk", "category": "A", "name": "b", "modified": 5, "size": 9, "frameMs": 12.0},
        {"id": "A/broken.milk", "category": "A", "name": "broken", "broken": true, "error": "Could not parse"}]})";
    Library library;
    REQUIRE(library.Load(dir / "library.json"));
    CHECK(library.Folders() == std::vector<fs::path>{"/old/presets"});
    REQUIRE(library.Presets().size() == 2);
    const auto* kept = library.Find("/old/presets/A/b.milk");
    REQUIRE(kept != nullptr);
    CHECK((kept->type == kPresetType && kept->relative == "A/b.milk" && kept->frameMs == 12.0 && kept->modified == 5));
    CHECK(library.Find("/old/presets/A/broken.milk")->broken);
    fs::remove_all(dir);
}

TEST_CASE("a newly registered media type is indexed and filtered with no other change")
{
    const auto dir = TempDir("gv_test_media_new_type");
    Put(dir / "Words/hello.note");
    RegisterMediaType({"note", "Notes", {".note"}, gv::model::NodeType::IsfShader,
                       [](const fs::path&, MediaItem& item) { item.kind = "written"; }});
    const auto library = Library::Scan({dir}, Library());
    UnregisterMediaType("note");

    REQUIRE(library.Items().size() == 1);
    const auto& note = library.Items().front();
    CHECK((note.type == "note" && note.kind == "written" && note.name == "hello" && note.category == "Words"));
    Query query;
    query.types = {"note"};
    CHECK(Search(library, query, Marks{}).size() == 1);
    CHECK(Library::Scan({dir}, Library()).Items().empty()); // gone once unregistered
    fs::remove_all(dir);
}
