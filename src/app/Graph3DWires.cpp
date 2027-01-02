// The 3D graph's wires. See Graph3DWires.hpp.

#include "app/Graph3DWires.hpp"

#include "app/BlockRows.hpp"
#include "app/Deleting.hpp"
#include "app/Help.hpp"
#include "app/Widgets.hpp"
#include "graphview/Graph.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <chrono>
#include <span>

namespace gv::app {

using graphview::PinName;

auto GroupRound(const model::Graph& scene, const std::vector<std::string>& path)
    -> const model::Node*
{
    if (path.empty())
        return nullptr;

    const model::Graph* around = model::GraphInside(scene, std::span(path).first(path.size() - 1));
    return around != nullptr ? around->Find(path.back()) : nullptr;
}

namespace {

auto RefuseGroupPin() -> WireEdit
{
    return {.change = [](model::Graph&) { return false; },
            .refused = {{"", "A group's own pins can't be changed in here yet. Ungroup it in the "
                             "2D graph to wire them another way."}}};
}

/// Whether it's one of the group's own, from the inside.
auto IsGroupPin(const PinName& pin) -> bool
{
    return pin.node.node == graphview::kInputsNode || pin.node.node == graphview::kOutputsNode;
}

/// Whether `pin`, an input of a node in a group, gets what comes into the group.
auto IsFedByGroup(const model::Graph& scene, const PinName& pin, const WireEnd& end) -> bool
{
    const model::Node* group = pin.isInput ? GroupRound(scene, pin.node.path) : nullptr;
    if (group == nullptr)
        return false;

    const auto& params = model::ParamsOf<model::GroupParams>(*group);
    const auto isInput = [&](const model::GroupPort& port) {
        return port.node == end.node && port.index == end.index && port.texture == end.texture;
    };
    const auto isSetting = [&](const model::GroupPort& port) {
        return port.node == end.node && SettingPinId(port.param) == pin.pin;
    };
    return std::ranges::any_of(params.inputs, isInput) ||
           std::ranges::any_of(params.settings, isSetting);
}

auto EndFor(const model::Graph& level, const PinName& pin) -> std::optional<WireEnd>
{
    const model::Node* node = level.Find(pin.node.node);
    return node != nullptr ? FindPin(*node, pin.pin, pin.isInput) : std::nullopt;
}

auto EditFor(const graphview::ConnectWish& wish,
             const model::Graph& scene,
             const model::Graph& level) -> std::optional<WireEdit>
{
    if (IsGroupPin(wish.from) || IsGroupPin(wish.to))
        return RefuseGroupPin();

    const std::optional<WireEnd> from = EndFor(level, wish.from);
    const std::optional<WireEnd> to = EndFor(level, wish.to);
    if (!from || !to)
        return std::nullopt;

    if (IsFedByGroup(scene, wish.from, *from) || IsFedByGroup(scene, wish.to, *to))
        return RefuseGroupPin();
    return ConnectPins(*from, *to);
}

auto EditFor(const graphview::RewireWish& wish,
             const model::Graph& scene,
             const model::Graph& level) -> std::optional<WireEdit>
{
    const std::optional<WireEnd> was = EndFor(level, wish.was);
    const bool isFromGroup = was && IsFedByGroup(scene, wish.was, *was);
    if (isFromGroup || IsGroupPin(wish.was) || (wish.to && IsGroupPin(*wish.to)))
        return RefuseGroupPin();

    const model::Wire* wire = WireInto(scene, wish.was);
    if (wire == nullptr)
        return std::nullopt;
    if (!wish.to)
        return DisconnectWire(*wire);

    const std::optional<WireEnd> to = EndFor(level, *wish.to);
    if (!to)
        return std::nullopt;
    return IsFedByGroup(scene, *wish.to, *to) ? RefuseGroupPin() : MoveWire(*wire, *to);
}

template<typename WireWish>
auto EditInGroups(const WireWish& wish,
                  const std::vector<std::string>& path,
                  const model::Graph& scene) -> std::optional<WireEdit>
{
    const model::Graph* level = model::GraphInside(scene, path);
    if (level == nullptr)
        return std::nullopt;

    std::optional<WireEdit> edit = EditFor(wish, scene, *level);
    if (!edit || path.empty())
        return edit;

    edit->change = [path, change = std::move(edit->change)](model::Graph& graph) {
        model::Graph* inside = model::GraphInside(graph, path);
        return inside != nullptr && change(*inside);
    };
    return edit;
}

/// The pin a wire would go to, apart from the others on its level.
auto KeyOf(const graphview::Wish& wish) -> std::string
{
    const auto* connect = std::get_if<graphview::ConnectWish>(&wish);
    const PinName& to =
        connect != nullptr ? connect->to : *std::get<graphview::RewireWish>(wish).to;
    return to.node.node + (to.isInput ? " in " : " out ") + to.pin;
}

} // namespace

auto WireInto(const model::Graph& scene, const PinName& pin) -> const model::Wire*
{
    const model::Graph* level = model::GraphInside(scene, pin.node.path);
    const model::Node* node = level != nullptr ? level->Find(pin.node.node) : nullptr;
    if (node == nullptr)
        return nullptr;

    const auto wire = std::ranges::find_if(level->wires, [&](const model::Wire& each) {
        return each.toNode == node->id && PinIdInto(*node, each) == pin.pin;
    });
    return wire != level->wires.end() ? &*wire : nullptr;
}

auto WireEditFor(const graphview::Wish& wish, const model::Graph& scene) -> std::optional<WireEdit>
{
    if (const auto* connect = std::get_if<graphview::ConnectWish>(&wish))
        return EditInGroups(*connect, connect->from.node.path, scene);
    if (const auto* rewire = std::get_if<graphview::RewireWish>(&wish))
        return EditInGroups(*rewire, rewire->was.node.path, scene);

    return std::nullopt;
}

auto WordsForWire(const graphview::Hands& hands, const model::Graph& scene) -> std::string
{
    if (!hands.WireHeld())
        return {};

    const std::optional<graphview::FoldWish> fold = hands.HeadingUnderWire();
    if (fold && fold->row == graphview::kMoreRow)
        return "Let go to see the rest.";
    if (fold)
        return "Let go to open " + HeadingOfRow(fold->row).value_or("it") + ".";

    const std::optional<graphview::Pin>& over = hands.WireHeld()->over;
    const std::optional<graphview::Wish> wish = hands.WishIfDropped(over);
    const std::optional<WireEdit> edit = wish ? WireEditFor(*wish, scene) : std::nullopt;
    if (!edit)
        return {};

    const std::string refused = JoinErrorMessages(WhyNot(*edit, scene));
    return refused.empty() && !over ? kLetGoToDisconnect : refused;
}

void LightWhatIsTaken(graphview::Hands& hands,
                      const std::optional<graphview::Pointer>& pointer,
                      const graphview::PressKeys& keys)
{
    constexpr float kHovered = 0.6f; // of the colour of one that's picked
    const graphview::Vec3 accent{kAccent.x, kAccent.y, kAccent.z};
    const graphview::Vec3 hovered = accent * kHovered;

    for (const graphview::WireSeen& picked : hands.WiresPicked())
        hands.Light(picked, {}, accent);

    const bool isOnRow = hands.LightRowToTake(keys.isAdding ? std::nullopt : pointer);
    if (!pointer || isOnRow)
        return;

    const bool isOnPin = hands.LightPinToTake(*pointer, hovered);
    const auto wire = isOnPin ? std::nullopt : hands.WireUnder(*pointer);
    if (wire)
        hands.Light(*wire, {}, hovered);
    if (isOnPin || wire)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (isOnPin)
        ShowTip("%s.", hands.DescribePinToTake(*pointer).c_str());
}

void Graph3DWires::Guide(graphview::Hands& hands, const model::Graph& scene, double mostMs)
{
    if (!hands.WireHeld())
    {
        m_triedOn.reset();
        return;
    }

    const std::string words = WordsForWire(hands, scene);
    if (!words.empty())
        ShowTip("%s", words.c_str());

    const bool isKnown = m_triedOn && *m_triedOn == scene;
    if (!isKnown)
    {
        m_triedOn = scene;
        m_takes.clear();
    }
    MarkTakers(hands, scene, mostMs);
}

void Graph3DWires::MarkTakers(graphview::Hands& hands, const model::Graph& scene, double mostMs)
{
    using Clock = std::chrono::steady_clock;
    const auto end = Clock::now() + std::chrono::duration<double, std::milli>(mostMs);
    bool isFirst = true; // one a frame, however slow
    const bool isFromOutput = !hands.WireHeld()->fixed.isInput;
    hands.SetTakers([&](const graphview::Pin& pin) {
        const std::optional<graphview::Wish> wish = hands.WishIfDropped(pin);
        if (!wish)
            return pin.isInput && isFromOutput; // the input it was picked up from

        const auto [tried, isNew] = m_takes.try_emplace(KeyOf(*wish), false);
        if (!isNew)
            return tried->second;
        if (!isFirst && Clock::now() >= end)
        {
            m_takes.erase(tried); // another frame's
            return false;
        }

        isFirst = false;
        const std::optional<WireEdit> edit = WireEditFor(*wish, scene);
        tried->second = edit && WhyNot(*edit, scene).empty();
        return tried->second;
    });
}

} // namespace gv::app
