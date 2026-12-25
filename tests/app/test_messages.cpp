#include "app/MessageLog.hpp"
#include "app/NewLiveScene.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

using gv::app::MessageLog;
using gv::model::Document;
using gv::model::Performance;

TEST_CASE("messages: each raises the unread count, and opening the tab clears it")
{
    MessageLog log;
    CHECK(log.TabTitle() == "Messages");
    CHECK(log.RecentMessage() == nullptr);

    log.Add("Could not open a.json");
    log.Add("Could not open b.json");

    CHECK(log.Unread() == 2);
    CHECK(log.TabTitle() == "Messages (2)###Messages");
    REQUIRE(log.RecentMessage() != nullptr);
    CHECK(*log.RecentMessage() == "Could not open b.json");

    log.MarkRead();
    CHECK(log.Unread() == 0);
    CHECK(log.TabTitle() == "Messages");

    log.AdvanceTime(MessageLog::kShownSeconds + 1.0);
    CHECK(log.RecentMessage() == nullptr);
    CHECK(log.All().size() == 2);
}

namespace {

/// What double-clicking asks of the app.
struct FakeActions {
    void Edit(Performance edited, const std::string& label)
    {
        document.Edit(std::move(edited), label);
    }

    void EndEdit()
    {
        document.EndCoalescing();
    }

    void Trigger(int scene)
    {
        triggered = scene;
    }

    Document document;
    int triggered{-1};
};

} // namespace

TEST_CASE("double-click on an empty show adds a live scene, undone in one step")
{
    FakeActions actions;
    Performance empty = actions.document.Get();
    empty.scenes.clear();
    actions.document = Document(std::move(empty), {});

    const int added = gv::app::AddSceneAndGoLive(actions.document.Get(), actions, "/p.milk");

    CHECK(added == 0);
    CHECK(actions.triggered == 0);
    REQUIRE(actions.document.Get().scenes.size() == 1);
    CHECK(actions.document.Get().scenes[0].entries.at(0).path == "/p.milk");

    actions.document.Undo();
    CHECK(actions.document.Get().scenes.empty());
    CHECK_FALSE(actions.document.CanUndo());
}
