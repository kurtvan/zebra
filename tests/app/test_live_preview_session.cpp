// Publishing the edited scene (app/LivePreviewSession.hpp): what a browser is served after edits,
// how often, and when another scene or show takes its place.

#include "app/LivePreviewSession.hpp"

#include "app/Settings.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;

namespace {

using std::chrono::milliseconds;

/// A document of two scenes, each a preset into the Viewport.
auto MakeDocument() -> model::Document
{
    model::Performance show;
    model::AddScene(show, -1, "/show/clock.milk");
    model::AddScene(show, 0, "/show/clock.milk");
    show.scenes[0].name = "Sunrise";
    show.scenes[1].name = "Sunset";
    return model::Document(std::move(show), {});
}

auto StartSession() -> std::unique_ptr<app::LivePreviewSession>
{
    io::LiveServerOptions options;
    options.port = 0;
    std::string error;
    auto server = io::LivePreviewServer::Start(options, error);
    INFO(error);
    REQUIRE(server);
    return std::make_unique<app::LivePreviewSession>(std::move(server));
}

/// The scene.json `session` serves.
auto FetchScene(const app::LivePreviewSession& session) -> nlohmann::json
{
    const auto address = session.Address();
    const int port = std::stoi(address.substr(address.rfind(':') + 1));
    const auto response = io::FetchFromLocalServer(port, "/live/scene.json");
    return nlohmann::json::parse(response.substr(response.find("\r\n\r\n")));
}

void Rename(model::Document& document, const std::string& name)
{
    auto edited = document.Get();
    edited.scenes[0].name = name;
    document.Edit(std::move(edited), "Rename Scene", "drag");
}

} // namespace

TEST_CASE("The live preview serves the scene being edited, at most every 150 ms")
{
    auto document = MakeDocument();
    const auto session = StartSession();
    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE(session->ServesItsScene());

    session->PublishWhenChanged(document, 0, start);
    CHECK(session->ServesItsScene());
    CHECK(FetchScene(*session)["name"] == "Sunrise");

    Rename(document, "Dawn");
    session->PublishWhenChanged(document, 0, start + milliseconds(50));
    CHECK(FetchScene(*session)["name"] == "Sunrise");
    session->PublishWhenChanged(document, 0, start + milliseconds(200));
    CHECK(FetchScene(*session)["name"] == "Dawn");
}

TEST_CASE("The live preview follows the selected scene, and an opened show")
{
    auto document = MakeDocument();
    const auto session = StartSession();
    const auto start = std::chrono::steady_clock::now();
    session->PublishWhenChanged(document, 0, start);

    session->PublishWhenChanged(document, 1, start + milliseconds(200));
    CHECK(FetchScene(*session)["name"] == "Sunset");
    session->PublishWhenChanged(document, -1, start + milliseconds(400));
    CHECK(FetchScene(*session)["name"] == "Sunset");

    // Another show whose revision and scene ids are the same as the last one's.
    auto show = document.Get();
    show.scenes[1].name = "Another show";
    const model::Document opened(std::move(show), {});
    REQUIRE(opened.Revision() == document.Revision());
    session->ForgetDocument();
    session->PublishWhenChanged(opened, 1, start + milliseconds(600));
    CHECK(FetchScene(*session)["name"] == "Another show");
}

TEST_CASE("Sharing the live preview on the network is off until asked for, then remembered")
{
    const auto file = std::filesystem::temp_directory_path() / "gv-live-preview-settings.json";
    app::Settings settings;
    CHECK_FALSE(settings.livePreviewOnNetwork);

    settings.livePreviewOnNetwork = true;
    REQUIRE(settings.Save(file).empty());
    CHECK(app::Settings::Load(file).livePreviewOnNetwork);
    std::filesystem::remove(file);
}
