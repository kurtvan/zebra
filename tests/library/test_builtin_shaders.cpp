// The ISF shaders shipped with the app (assets/shaders/): each reads as a filter the ISF node can
// run, and the library lists their folder as "Zebra shaders" after the user's own, or not at all.

#include "isf/IsfHeader.hpp"
#include "library/LibraryPane.hpp"
#include "model/Performance.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

using namespace gv::library;
namespace fs = std::filesystem;
namespace model = gv::model;

namespace {

const fs::path kShippedShaders = GV_BUILTIN_SHADERS_DIR;
const fs::path kFixtures = GV_TEST_FIXTURES_DIR;

/// A user folder with one preset, and a copy of the shipped shaders where the app would find them.
struct UserAndBuiltIn {
    fs::path dir = fs::temp_directory_path() / ("gv_test_builtin_" + std::to_string(getpid()));
    fs::path user = dir / "Presets";
    fs::path builtIn = dir / "Resources" / "shaders";

    UserAndBuiltIn()
    {
        fs::remove_all(dir);
        fs::create_directories(user);
        fs::copy_file(kFixtures / "presets/red.milk", user / "red.milk");
        fs::create_directories(builtIn.parent_path());
        fs::copy(kShippedShaders, builtIn);
    }
    ~UserAndBuiltIn()
    {
        std::error_code error;
        fs::remove_all(dir, error);
    }
    UserAndBuiltIn(const UserAndBuiltIn&) = delete;
    auto operator=(const UserAndBuiltIn&) -> UserAndBuiltIn& = delete;
};

auto ReadShader(const fs::path& file) -> std::variant<gv::isf::IsfShader, gv::isf::IsfError>
{
    std::ifstream in(file);
    std::stringstream text;
    text << in.rdbuf();
    return gv::isf::ParseIsf(text.str());
}

auto NamesOfType(const Library& library, const std::string& type) -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& item : library.Items())
        if (item.type == type)
            names.push_back(item.name);
    return names;
}

} // namespace

TEST_CASE("Built-in shaders: each is a filter the ISF node can run")
{
    int count = 0;
    for (const auto& entry : fs::directory_iterator(kShippedShaders))
    {
        INFO(entry.path().filename().string());
        const auto parsed = ReadShader(entry.path());
        REQUIRE(std::holds_alternative<gv::isf::IsfShader>(parsed));

        const auto& shader = std::get<gv::isf::IsfShader>(parsed);
        CHECK(gv::isf::UnsupportedFeature(shader).empty());
        CHECK(shader.kind == gv::isf::ShaderKind::Filter);
        count++;
    }
    CHECK(count >= 2);
}

TEST_CASE("Built-in shaders: the library lists them as Zebra shaders, after the user's folders")
{
    UserAndBuiltIn f;

    const auto folders = FoldersToScan({f.user}, f.builtIn);
    REQUIRE(folders == std::vector<fs::path>{f.user, f.builtIn});

    const auto library = Library::Scan(folders, Library());
    const auto shaders = NamesOfType(library, kShaderType);
    CHECK(std::ranges::find(shaders, "Place Image") != shaders.end());
    CHECK(std::ranges::find(shaders, "Screen Blend") != shaders.end());
    CHECK(library.Presets().size() == 1);

    const auto rows = PaneRows(library, {}, {}, {});
    REQUIRE(rows.size() == 3); // Everything, the user's folder, the built-in one
    CHECK(FolderName(rows[1].folder, f.builtIn) == "Presets");
    CHECK(FolderName(rows[2].folder, f.builtIn) == kBuiltInFolderName);
    CHECK(rows[2].count == static_cast<int>(shaders.size()));
}

TEST_CASE("Built-in shaders: dropping one makes an ISF node that plays the shipped file")
{
    UserAndBuiltIn f;
    model::Performance performance;
    performance.scenes.emplace_back();

    const auto shader = f.builtIn / "Screen Blend.fs";
    const auto id = AddMediaNode(performance, 0, 0.f, 0.f, shader);
    const auto* node = performance.scenes[0].graph.Find(id);

    REQUIRE(node != nullptr);
    CHECK(node->type == model::NodeType::IsfShader);
    CHECK(model::ParamsOf<model::IsfShaderParams>(*node).path == shader);
}

TEST_CASE("Built-in shaders: a missing folder is skipped, and one the user added is listed once")
{
    UserAndBuiltIn f;
    const auto missing = f.dir / "Nowhere" / "shaders";

    CHECK(FoldersToScan({f.user}, missing) == std::vector<fs::path>{f.user});
    CHECK(FoldersToScan({}, missing).empty());
    CHECK(Library::Scan(FoldersToScan({f.user}, missing), Library()).Items().size() == 1);

    CHECK(FoldersToScan({f.builtIn, f.user}, f.builtIn) ==
          std::vector<fs::path>{f.builtIn, f.user});
}
