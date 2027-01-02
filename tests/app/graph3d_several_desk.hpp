#pragma once

// A show with several nodes to select in the 3D graph, in the scene or in a group, and the hands to
// do it with, for the tests of what's done with them.

#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <functional>
#include <string>
#include <vector>

namespace gv::test {

/// A video through two Contrasts and on to the Viewport, and an LFO by itself. In a group, or not.
struct SeveralDesk {
    NodeScene scene{};
    std::string video{Add(model::NodeType::VideoSource, 0.f)};
    std::string middle{Add(model::NodeType::Contrast, 500.f)};
    std::string last{Add(model::NodeType::Contrast, 1000.f)};
    std::string lfo{Add(model::NodeType::Lfo, 500.f, 700.f)};
    std::vector<std::string> path{};
    OpenShow show;
    PaneIn3D pane{show};
    std::string before{show.File()};

    explicit SeveralDesk(bool inGroup = false)
        : path(Build(inGroup))
        , show(scene)
    {
        show.context.openFolds.insert(lfo + ":more"); // the rest of its sliders, under its display
        pane.Frame();
        if (inGroup)
            pane.OpenGroup(path.front());
    }

    auto Add(model::NodeType type, float x, float y = 0.f) -> std::string
    {
        const std::string id = scene.Add(type);
        scene.Node(id).x = x;
        scene.Node(id).y = y;
        return id;
    }

    auto Build(bool inGroup) -> std::vector<std::string>
    {
        scene.Node("viewport").x = 1500.f;
        model::Connect(scene.Graph(), video, middle, 0);
        model::Connect(scene.Graph(), middle, last, 0);
        model::Connect(scene.Graph(), last, "viewport", 0);
        if (!inGroup)
            return {};
        return {model::GroupNodes(scene.Graph(), {video, middle, last, lfo})};
    }

    auto Level() const -> const model::Graph&
    {
        return *model::GraphInside(show.scene.performance.scenes[0].graph, path);
    }

    auto Named(const std::string& id) const -> graphview::NodeName
    {
        return {path, id};
    }

    auto OnTitle(const std::string& id) const -> ImVec2
    {
        const graphview::Node& node = pane.Find(id);
        return pane.On(node, TitleAt(node) + graphview::Vec3{4.f, 4.f, 0.f});
    }

    void Click(ImVec2 at, ImGuiKey with = ImGuiKey_None)
    {
        if (with != ImGuiKey_None)
            pane.HoldKey(with);
        pane.Click(at);
        if (with != ImGuiKey_None)
            pane.HoldKey(with, false);
    }

    /// Clicks one, and then the others with Shift.
    void Select(const std::vector<std::string>& nodes)
    {
        for (const std::string& id : nodes)
            Click(OnTitle(id), id == nodes.front() ? ImGuiKey_None : ImGuiMod_Shift);
    }

    /// Cmd and a key, and with Shift if it's to be.
    void PressCommand(ImGuiKey key, bool withShift = false)
    {
        pane.HoldKey(ImGuiMod_Super);
        if (withShift)
            pane.HoldKey(ImGuiMod_Shift);
        pane.PressKey(key);
        pane.HoldKey(ImGuiMod_Shift, false);
        pane.HoldKey(ImGuiMod_Super, false);
        pane.Frame();
    }

    /// That the last edit was one step, which leaves `file`, and goes back.
    void CheckOneStep(const std::string& file, const char* label)
    {
        CHECK(show.File() == file);
        CHECK(show.File() != before);
        REQUIRE_FALSE(show.context.edits.empty());
        CHECK(show.context.edits.back().label == label);
        CHECK(show.Steps() == 1);
        show.Undo();
        CHECK(show.File() == before);
    }

    /// From a node's top left to another's bottom right, and a bit round them.
    void BoxRound(const std::string& first, const std::string& second)
    {
        constexpr float kRound = 12.f;
        const graphview::Node& from = pane.Find(first);
        const graphview::Node& to = pane.Find(second);
        const ImVec2 start = pane.On(from, {-from.half.x, from.half.y, 0.f});
        const ImVec2 end = pane.On(to, {to.half.x, -to.half.y, 0.f});
        pane.Drag({start.x - kRound, start.y - kRound}, {end.x + kRound, end.y + kRound});
    }

    /// The show file after `change` to this level, made as today's graph makes it.
    auto FileAfter(const std::function<void(model::Graph&)>& change) const -> std::string
    {
        model::Performance edited = scene.performance;
        change(*model::GraphInside(edited.scenes[0].graph, path));
        return model::SerializePerformance(edited);
    }
};

} // namespace gv::test
