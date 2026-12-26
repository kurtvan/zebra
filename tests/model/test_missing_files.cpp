// The files a scene draws from that aren't there (CheckFiles), and what they mean for its entries.

#include "model/Groups.hpp"
#include "model/MissingFiles.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <filesystem>
#include <fstream>

using namespace gv::model;
using Files = std::vector<std::filesystem::path>;

namespace {

/// A folder of this process's own (ctest runs test cases in parallel), emptied first.
auto TempDir() -> std::filesystem::path
{
    const auto dir = std::filesystem::temp_directory_path() /
                     ("gv_test_missing_files_" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

auto Add(Graph& graph, NodeType type, NodeParams params) -> std::string
{
    const std::string id = AddNode(graph, type, 0, 0);
    graph.Find(id)->params = std::move(params);
    return id;
}

} // namespace

TEST_CASE("every kind of file a scene draws from is checked, inside groups too", "[missing]")
{
    const auto dir = TempDir();
    std::ofstream(dir / "here.png") << "a picture";
    Performance show;
    Graph& graph = show.scenes.emplace_back().graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    VideoSourceParams video;
    video.source.path = dir / "gone.mov";
    const auto clip = Add(graph, NodeType::VideoSource, video);
    const auto shader = Add(graph, NodeType::IsfShader, IsfShaderParams{.path = dir / "gone.fs"});
    const auto blend = AddNode(graph, NodeType::Blend, 0, 0);
    const auto image = Add(graph, NodeType::Image, ImageParams{.path = dir / "here.png"});
    Add(graph, NodeType::Image, ImageParams{.path = dir / "unwired.png"});
    REQUIRE(Connect(graph, clip, shader, 0));
    REQUIRE(Connect(graph, shader, blend, 0));
    REQUIRE(Connect(graph, image, blend, 1));
    REQUIRE(Connect(graph, blend, "viewport", 0));
    REQUIRE_FALSE(GroupNodes(graph, {clip, shader}).empty());

    CheckFiles(show);
    const Scene& scene = show.scenes.front();
    CHECK(scene.graph.missingFiles ==
          std::set<std::filesystem::path>{dir / "gone.fs", dir / "gone.mov", dir / "unwired.png"});
    CHECK(MissingFilesOf(scene) == Files{dir / "gone.fs", dir / "gone.mov"}); // what it draws from
    CHECK(Flatten(scene.graph).missingFiles == scene.graph.missingFiles);
    CHECK(DrawsFromMissingFile(Flatten(scene.graph), blend));
    CHECK_FALSE(DrawsFromMissingFile(scene.graph, image));

    std::filesystem::remove_all(dir);
}

TEST_CASE("a scene starts on its first entry with all its files", "[missing]")
{
    Scene scene;
    scene.entries.resize(3);
    CHECK(scene.StartEntry() == 0);

    scene.isIncomplete = {true, false, false};
    CHECK(scene.StartEntry() == 1);

    scene.isIncomplete = {true, true, true};
    CHECK(scene.StartEntry() == 0);
}

TEST_CASE("a scene starts on its first entry with a preset chosen", "[missing]")
{
    Scene scene;
    scene.entries.resize(3);
    scene.entries[2].path = "/a.milk";
    CHECK(scene.StartEntry() == 2);

    // Its preset's file is gone: the first with all its files.
    scene.isIncomplete = {true, false, true};
    CHECK(scene.StartEntry() == 1);
}

TEST_CASE("a Switcher with one input left isn't missing itself", "[missing]")
{
    Graph graph;
    const auto gone = Add(graph, NodeType::Image, ImageParams{.path = "/gone.png"});
    const auto here = Add(graph, NodeType::Image, ImageParams{.path = "/here.png"});
    const auto inner = AddNode(graph, NodeType::Switcher, 0, 0);
    const auto invert = AddNode(graph, NodeType::Invert, 0, 0);
    REQUIRE(Connect(graph, gone, inner, 0));
    REQUIRE(Connect(graph, here, inner, 1));
    REQUIRE(Connect(graph, inner, invert, 0));

    graph.missingFiles = {"/gone.png"};
    CHECK(DrawsFromMissingFile(graph, gone));
    CHECK_FALSE(DrawsFromMissingFile(graph, invert));

    graph.missingFiles = {"/gone.png", "/here.png"};
    CHECK(DrawsFromMissingFile(graph, invert));
}

TEST_CASE("a missing file a Switcher skips is listed all the same", "[missing]")
{
    const auto dir = TempDir();
    std::ofstream(dir / "here.png") << "a picture";
    Performance performance;
    performance.scenes.resize(1);
    Graph& graph = performance.scenes[0].graph;
    const auto gone = Add(graph, NodeType::Image, ImageParams{.path = dir / "gone.png"});
    const auto here = Add(graph, NodeType::Image, ImageParams{.path = dir / "here.png"});
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    AddNode(graph, NodeType::Viewport, 0, 0);
    REQUIRE(Connect(graph, gone, switcher, 0));
    REQUIRE(Connect(graph, here, switcher, 1));
    REQUIRE(Connect(graph, switcher, "viewport", 0));
    performance.scenes[0].Refresh();
    CheckFiles(performance);

    CHECK_FALSE(performance.scenes[0].Missing(0)); // it plays the other one
    CHECK(MissingFilesOf(performance.scenes[0]) == Files{dir / "gone.png"});
    std::filesystem::remove_all(dir);
}

TEST_CASE("a shader that goes missing keeps the version it was read as", "[missing]")
{
    const auto file = TempDir() / "shader.fs";
    CHECK(IsfFileAt(file).shader == nullptr);

    std::ofstream(file) << "/*{\"INPUTS\": []}*/ void main() { gl_FragColor = vec4(1.0); }\n";
    const auto shader = IsfFileAt(file).shader;
    REQUIRE(shader != nullptr);

    std::filesystem::remove(file);
    CHECK(IsfFileAt(file).missing);
    CHECK(IsfFileAt(file).shader == shader);
    std::filesystem::remove_all(file.parent_path());
}
