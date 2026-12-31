#pragma once

// For the tests of what a hand does on a node: one of today's nodes drawn in a window of its own,
// over a show with undo, with a pointer and keys. Its items are found by what explains them.

#include "app/graph3d_bench.hpp"
#include "model/nodes/NodeColours.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gv::test {

/// A scene, and which of its nodes to draw.
struct SceneToDraw {
    NodeScene scene;
    std::string node;
};

inline auto SceneWith(model::NodeType type) -> SceneToDraw
{
    SceneToDraw made;
    made.node = made.scene.Add(type);
    return made;
}

/// A Light with an LFO wired into these of its settings.
inline auto WiredLight(const std::vector<const char*>& params) -> SceneToDraw
{
    SceneToDraw made = SceneWith(model::NodeType::Light);
    const std::string lfo = made.scene.Add(model::NodeType::Lfo);
    for (const char* param : params)
    {
        const model::Node& light = made.scene.Node(made.node);
        const int input = ParamInput(light, ParamIndex(light, param));
        REQUIRE(Connect(made.scene.Graph(), lfo, made.node, input));
    }
    return made;
}

/// A node drawn as on the 2D graph, in a show with undo.
struct DrawnNode {
    OpenShow show;
    std::string node; //!< Its id.
    HeadlessUi ui{};
    std::function<void()> alsoDraw{}; //!< In the node's window, under the node.
    ImVec2 at{0.f, 0.f};              //!< The node's window.

    explicit DrawnNode(SceneToDraw as)
        : show(std::move(as.scene))
        , node(std::move(as.node))
    {
        show.context.showsColourRows = true;
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        Frame();
    }

    auto Context() -> FakeNodeContext&
    {
        return show.context;
    }

    void Frame()
    {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(at);
        ImGui::SetNextWindowSize(ImVec2(260.f, 600.f));
        ImGui::Begin("node", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        Context().itemRects.clear();
        Context().popups.clear();
        Context().control = -1;
        app::DrawNodeBody(model::Node(show.scene.Node(node)), Context());

        if (alsoDraw)
            alsoDraw();
        ImGui::End();
        ImGui::Render();
    }

    auto Now() -> const model::Node&
    {
        return show.scene.Node(node);
    }

    auto Colour(const std::string& name = "colour") -> model::Rgb
    {
        const auto colour = model::FindColour(Now(), name);
        REQUIRE(colour);
        return ReadColour(Now(), *colour);
    }

    auto Has(const std::string& tip) -> bool
    {
        return Context().itemRects.contains(tip);
    }

    /// The point that far along the item explained as `tip`, from its top left.
    auto On(const std::string& tip, float right, float down) -> ImVec2
    {
        REQUIRE(Has(tip));
        const auto [min, max] = Context().itemRects.at(tip);
        return {std::round(min.x + right * (max.x - min.x - 1.f)),
                std::round(min.y + down * (max.y - min.y - 1.f))};
    }

    void Press(ImVec2 where)
    {
        PointAt(where);
        Frame();
        HoldButton(true);
        Frame();
    }
    void MoveTo(ImVec2 where)
    {
        PointAt(where);
        Frame();
    }
    void LetGo()
    {
        HoldButton(false);
        Frame();
    }
    void Click(ImVec2 where)
    {
        Press(where);
        LetGo();
        Frame();
    }
    void Drag(ImVec2 from, ImVec2 to)
    {
        Press(from);
        MoveTo(to);
        LetGo();
    }
    void Key(ImGuiKey key)
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        Frame();
        ImGui::GetIO().AddKeyEvent(key, false);
        Frame();
    }
    void Type(const char* text)
    {
        ImGui::GetIO().AddInputCharactersUTF8(text);
        Frame();
    }
};

} // namespace gv::test
