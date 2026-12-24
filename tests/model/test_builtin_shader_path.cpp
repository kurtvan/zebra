// Shows refer to the app's own shaders by name (model/BuiltInShaderPath.hpp), so they open in
// whichever Zebra reads them: a build folder's, or the one in /Applications.

#include "common/paths.hpp"
#include "model/BuiltInShaderPath.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <filesystem>
#include <fstream>

using namespace gv;
namespace fs = std::filesystem;

namespace {

/// An app holding one built-in shader, "Blend.fs", in a folder of this process's own.
struct AppWithShader {
    fs::path root =
        fs::temp_directory_path() / ("gv_test_builtin_path_" + std::to_string(getpid()));
    fs::path shaders = root / "Zebra.app/Contents/Resources/shaders";

    AppWithShader()
    {
        fs::remove_all(root);
        AddShader(shaders / "Blend.fs");
    }
    ~AppWithShader()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    static void AddShader(const fs::path& file)
    {
        fs::create_directories(file.parent_path());
        std::ofstream(file) << "/*{}*/";
    }
};

} // namespace

TEST_CASE("a built-in shader is saved by name; any other shader by its path")
{
    const fs::path shaders = "/Applications/Zebra.app/Contents/Resources/shaders";

    CHECK(model::ShaderPathToSave(shaders / "Blend.fs", shaders) == "builtin:Blend.fs");
    CHECK(model::ShaderPathToSave("/me/shaders/Blend.fs", shaders) == "/me/shaders/Blend.fs");
    CHECK(model::ShaderPathToSave("", shaders).empty());
}

TEST_CASE("a built-in shader saved by name is found in the app that opens the show")
{
    CHECK(model::FindSavedShader("builtin:Blend.fs", "/a/shaders") == "/a/shaders/Blend.fs");
    CHECK(model::FindSavedShader("builtin:../../Blend.fs", "/a/shaders") == "/a/shaders/Blend.fs");
}

TEST_CASE("an older show's path into another Zebra finds this app's shader once that file is gone")
{
    const AppWithShader app;
    const auto find = [&](const fs::path& saved) {
        return model::FindSavedShader(saved.string(), app.shaders);
    };
    const fs::path otherBuild = app.root / "old/build/src/shaders/Blend.fs";
    const fs::path otherApp = app.root / "Old.app/Contents/Resources/shaders/Blend.fs";

    CHECK(find(otherBuild) == app.shaders / "Blend.fs");
    CHECK(find(otherApp) == app.shaders / "Blend.fs");

    // Still there: the show keeps the file it names.
    AppWithShader::AddShader(otherBuild);
    CHECK(find(otherBuild) == otherBuild);

    // Not one of this app's shaders, or the user's own: left as saved, to be reported missing.
    const fs::path unknown = app.root / "old/build/src/shaders/Gone.fs";
    const fs::path usersOwn = app.root / "my/shaders/Blend.fs";
    CHECK(find(unknown) == unknown);
    CHECK(find(usersOwn) == usersOwn);
}

TEST_CASE("an ISF shader node saves and reads a built-in shader by name")
{
    test::NodeScene scene;
    const auto file = paths::BuiltInShadersDir() / "Blend.fs";
    auto& node = scene.Node(scene.Add(model::NodeType::IsfShader, [&](model::Node& added) {
        model::ParamsOf<model::IsfShaderParams>(added).path = file;
    }));

    nlohmann::json saved;
    model::Def(node.type).write(node, saved);

    CHECK(saved["path"] == "builtin:Blend.fs");
    CHECK(test::RoundTrip(node) == node);
}
