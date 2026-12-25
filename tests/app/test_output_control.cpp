// The output window's rules (app/OutputControl.hpp), with a pretend window and displays that a
// test can plug in and unplug.

#include "app/OutputControl.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace gv::app;

namespace {

const Display kLaptop{1, "uuid-laptop", "Built-in Display", 3456, 2234};
const Display kProjector{2, "uuid-projector", "Projector", 1920, 1080};
const Display kMonitor{3, "uuid-monitor", "Monitor", 2560, 1440};

/// Writes down what it's asked to do.
struct PretendWindow final : OutputSurface {
    auto Open(const Display& display) -> bool override
    {
        log.push_back("open " + display.name);
        lost = false;
        return opens;
    }

    void Close() override
    {
        log.emplace_back("close");
    }

    auto LostDisplay() const -> bool override
    {
        return lost;
    }

    std::vector<std::string> log;
    bool opens{true};
    bool lost{false};
};

/// An output that's turned on with the projector chosen, and the editor on the laptop's display.
struct Stage {
    PretendWindow window;
    OutputControl output{window};
    RememberedDisplay chosen{kProjector.uuid, kProjector.name};
    std::uint32_t editor{kLaptop.id};

    Stage()
    {
        output.TurnOn(true);
    }

    auto With(const std::vector<Display>& displays) -> OutputState
    {
        output.Follow(displays, editor, chosen);
        return output.State();
    }
};

using Log = std::vector<std::string>;

} // namespace

TEST_CASE("the output opens once on the chosen display and closes when turned off")
{
    Stage stage;

    CHECK(stage.With({kLaptop, kMonitor, kProjector}) == OutputState::On);
    CHECK(stage.With({kLaptop, kMonitor, kProjector}) == OutputState::On);
    CHECK(stage.window.log == Log{"open Projector"});

    stage.output.TurnOn(false);
    CHECK(stage.With({kLaptop, kMonitor, kProjector}) == OutputState::Off);
    CHECK(stage.window.log == Log{"open Projector", "close"});
    CHECK_FALSE(stage.output.Covered());
}

TEST_CASE("with no display chosen, the output takes the one without the editor and remembers it")
{
    Stage stage;
    stage.chosen = {};

    CHECK(stage.With({kLaptop}) == OutputState::NoSecondDisplay);
    CHECK(stage.chosen.uuid.empty());

    CHECK(stage.With({kLaptop, kProjector}) == OutputState::On);
    CHECK(stage.chosen == RememberedDisplay{kProjector.uuid, kProjector.name});
}

TEST_CASE("unplugging the output's display closes the window, and it comes back with the display")
{
    Stage stage;
    stage.With({kLaptop, kProjector});

    CHECK(stage.With({kLaptop}) == OutputState::DisplayMissing);
    CHECK(stage.output.Covered() == kProjector); // the show keeps its size meanwhile
    CHECK(stage.With({kLaptop}) == OutputState::DisplayMissing);

    Display replugged = kProjector;
    replugged.id = 7;
    CHECK(stage.With({kLaptop, replugged}) == OutputState::On);
    CHECK(stage.window.log == Log{"open Projector", "close", "open Projector"});
    CHECK(stage.output.Covered()->id == 7);
}

TEST_CASE("the window comes back when its display was unplugged and back between two looks")
{
    Stage stage;
    stage.With({kLaptop, kProjector});
    stage.window.lost = true; // it left the screen, as while a dialog held up the app

    CHECK(stage.With({kLaptop, kProjector}) == OutputState::On);
    CHECK(stage.window.log == Log{"open Projector", "open Projector"});
}

TEST_CASE("the app is told once about each change")
{
    Stage stage;
    const std::vector<Display> both{kLaptop, kProjector};

    CHECK(stage.output.Follow(both, stage.editor, stage.chosen));
    CHECK_FALSE(stage.output.Follow(both, stage.editor, stage.chosen));
    CHECK(stage.output.Follow({kLaptop}, stage.editor, stage.chosen));
    CHECK_FALSE(stage.output.Follow({kLaptop}, stage.editor, stage.chosen));
}

TEST_CASE("a missing display is never swapped for another one")
{
    Stage stage;

    CHECK(stage.With({kLaptop, kMonitor}) == OutputState::DisplayMissing);
    CHECK(stage.window.log.empty());
    CHECK(stage.chosen.name == "Projector");
}

TEST_CASE("the output doesn't jump to a display of the same name when its own is unplugged")
{
    Stage stage;
    Display twin = kProjector;
    twin.id = 9;
    twin.uuid = "uuid-twin";

    SECTION("which was there when it was chosen")
    {
        stage.chosen = Remember(kProjector, {kLaptop, kProjector, twin});
    }

    SECTION("which was plugged in later")
    {
        stage.chosen = Remember(kProjector, {kLaptop, kProjector});
        CHECK(stage.With({kLaptop, kProjector}) == OutputState::On);
    }

    SECTION("which was plugged in while the output was off")
    {
        stage.output.TurnOn(false);
        CHECK(stage.With({kLaptop, kProjector, twin}) == OutputState::Off);
        stage.output.TurnOn(true);
        CHECK(stage.With({kLaptop, twin}) == OutputState::DisplayMissing);
    }

    CHECK(stage.With({kLaptop, kProjector, twin}) == OutputState::On);
    CHECK(stage.With({kLaptop, twin}) == OutputState::DisplayMissing);
    CHECK(stage.With({kLaptop, kProjector, twin}) == OutputState::On);
    CHECK(stage.output.Covered() == kProjector);
}

TEST_CASE("a display with no identity is chosen once and found by its name")
{
    Stage stage;
    stage.chosen = {};
    Display nameOnly = kProjector;
    nameOnly.uuid.clear();

    CHECK(stage.output.Follow({kLaptop, nameOnly}, stage.editor, stage.chosen));
    CHECK(stage.chosen.name == "Projector");
    CHECK_FALSE(stage.output.Follow({kLaptop, nameOnly}, stage.editor, stage.chosen));
}

TEST_CASE("a changed identity never replaces the one that was chosen")
{
    Stage stage;
    Display otherCable = kProjector;
    otherCable.uuid = "uuid-on-another-cable";

    CHECK(stage.With({kLaptop, otherCable}) == OutputState::On);
    CHECK(stage.chosen.uuid == kProjector.uuid);
}

TEST_CASE("the output never covers the editor")
{
    Stage stage;
    stage.With({kLaptop, kProjector});

    SECTION("when the editor is moved onto its display")
    {
        stage.editor = kProjector.id;
        CHECK(stage.With({kLaptop, kProjector}) == OutputState::EditorIsThere);
    }

    SECTION("when the editor's display is unplugged and macOS moves the editor")
    {
        stage.editor = kProjector.id;
        CHECK(stage.With({kProjector}) == OutputState::EditorIsThere);
    }

    CHECK(stage.window.log == Log{"open Projector", "close"});

    stage.editor = kLaptop.id;
    CHECK(stage.With({kLaptop, kProjector}) == OutputState::On);
}

TEST_CASE("the window opens afresh when its display changes size or place, or another is chosen")
{
    Stage stage;
    stage.With({kLaptop, kMonitor, kProjector});

    Display smaller = kProjector;
    smaller.width = 1280;
    smaller.height = 720;
    stage.With({kLaptop, kMonitor, smaller});
    CHECK(stage.output.Covered() == smaller);

    Display moved = smaller;
    moved.x = -1280;
    stage.With({kLaptop, kMonitor, moved});
    CHECK(stage.output.Covered() == moved);

    stage.chosen = {kMonitor.uuid, kMonitor.name};
    CHECK(stage.With({kLaptop, kMonitor, moved}) == OutputState::On);
    CHECK(stage.window.log ==
          Log{"open Projector", "open Projector", "open Projector", "open Monitor"});
}

TEST_CASE("a window that can't open isn't tried again until something changes")
{
    Stage stage;
    stage.window.opens = false;

    CHECK(stage.With({kLaptop, kProjector}) == OutputState::Failed);
    CHECK(stage.With({kLaptop, kProjector}) == OutputState::Failed);
    CHECK(stage.window.log == Log{"open Projector"});

    stage.window.opens = true;

    SECTION("such as turning it on again")
    {
        stage.output.TurnOn(true);
    }

    SECTION("such as plugging the display in again")
    {
        stage.With({kLaptop});
    }

    CHECK(stage.With({kLaptop, kProjector}) == OutputState::On);
}

TEST_CASE("a display is found by its name when its identity changed, unless two share the name")
{
    const RememberedDisplay remembered{"uuid-from-another-cable", "Projector"};
    Display twin = kProjector;
    twin.id = 9;
    twin.uuid = "uuid-twin";

    CHECK(FindDisplay({kLaptop, kProjector}, remembered)->id == kProjector.id);
    CHECK(FindDisplay({kProjector, twin}, remembered) == nullptr);
    CHECK(FindDisplay({kProjector, twin}, {twin.uuid, twin.name})->id == twin.id);
}
