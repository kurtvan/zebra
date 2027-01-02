#pragma once

// What the mouse and trackpad do: move and turn nodes, slide sliders, wire pins, and find a way
// round the levels. What that changes in the show, they only ask for (Wishes.hpp).

#include "graphview/BoxInHand.hpp"
#include "graphview/Ground.hpp"
#include "graphview/NodeInHand.hpp"
#include "graphview/Picks.hpp"
#include "graphview/Places.hpp"
#include "graphview/SliderInHand.hpp"
#include "graphview/WireInHand.hpp"
#include "graphview/WireRoutes.hpp"
#include "graphview/WireTurns.hpp"
#include "graphview/Wishes.hpp"

#include <functional>
#include <optional>
#include <vector>

namespace gv::graphview {

/// The pointer, in points from the window's bottom left.
struct Pointer {
    float x{0.0f}, y{0.0f};
};

inline auto Contains(const Rect& box, Pointer at) -> bool
{
    return at.x >= box.left && at.x <= box.right && at.y >= box.bottom && at.y <= box.top;
}

/// What a press of the left button is for, by the keys that are down with it.
struct PressKeys {
    bool isAdding{false};   //!< Adds to what's picked, or takes away.
    bool isForWires{false}; //!< A box takes wires, whatever nodes it touches.
    bool isPanning{false};  //!< Only moves the view, from anywhere.
};

/// Where to type a number for a slider.
struct NumberBox {
    SliderName slider{};
    Rect box{}; //!< In points, from the window's bottom left: as wide as the groove, and flat.
};

struct CarriedNode {
    NodeName name{};
    Rect box{};
};

/// A wire on the level being worked in.
struct WireSeen {
    int place{0};   //!< In Level::wires.
    PinName into{}; //!< The input it goes to.
};

/// What the right button was clicked on, to have its menu: a node, or else a wire.
struct MenuClick {
    std::optional<NodeName> node{};
    std::optional<PinName> wire{}; //!< By the input it goes into.
};

/// What a label on a wire goes by, in points from the window's bottom left.
struct WireWays {
    std::vector<std::vector<Piece>> ways{}; //!< Each wire's, from its start to its end.
    std::vector<Rect> nodes{};              //!< Every node on their level, with its name tags.
};

class Hands
{
public:
    Hands(Graph& graph, View& view);

    /// In points. `pixel` is how many points wide the graph's pixels are, big or small.
    void SetWindow(float width, float height, float pixel = 1.0f);

    /// Has the graph changed for `fresh`, as it is now. The view, the turned nodes and the picked
    /// one stay as they were, found again by their ids, and so does what's being dragged: a node
    /// is still where the hand has it. What's gone is let go of.
    void Renew(Graph fresh);

    /// What the hands asked for since the last time, in order.
    auto TakeWishes() -> std::vector<Wish>;
    /// Says which pins would take the wire in hand, for them to stand out. Needed again after
    /// Renew.
    void SetTakers(const std::function<bool(const Pin&)>& takes);
    /// What letting go of the wire in hand there would ask for, if anything.
    auto WishIfDropped(const std::optional<Pin>& on) const -> std::optional<Wish>;
    /// What letting go of the wire in hand would open: the closed heading it's over, if any.
    auto HeadingUnderWire() const -> std::optional<FoldWish>;
    /// The slider that was clicked, for its number to be typed. Nullopt: none, or it's out of view.
    auto Typing() const -> std::optional<NumberBox>;
    void StopTyping();

    /// On a node: gets ready to pick or drag it, or slide its slider. On nothing: starts a box.
    void PressLeft(Pointer at, int clicks, const PressKeys& keys = {});
    void PressRight(Pointer at);
    void Move(Pointer to);
    /// The button's up: asks for the wire in hand to go in the pin it's over, and for the nodes in
    /// hand to be moved here. Picks what the box is round. A slider that was only clicked can be
    /// typed into.
    void LetGo();
    /// Lets go of what's held without doing anything with it: a node goes back to where the show
    /// has it. What was slid stays there.
    void PutBack();
    /// Closer by `factor`, on the pointer.
    void Zoom(float factor);
    void Scroll(float across, float up);

    /// Starts turning every node on the level being worked in by a quarter more: 1 or -1. A wire in
    /// hand stays in it, so it can go from a pin on one side to one on another.
    void TurnAll(int quarters);
    /// Holds them all at this many quarters, for a picture.
    void PoseTurn(float quarters);
    /// Drags a wire from a node's pin on `row` (-1: its own output) to a place, for a picture.
    void PoseWire(int node, int row, Pointer to);
    /// Puts back what's held. Or else lets go of what's picked here, or turns the nodes to their
    /// fronts, or if that's what shows, goes out of the group being worked in.
    void GoUp();
    /// All of the level being worked in.
    void ShowAll();
    void Open(int level);

    /// Picks the nodes with these names, as clicks on them do, or none. At a group's edge, the
    /// group's own name is that node's too, so there it stays.
    void PickAll(const std::vector<NodeName>& names);
    void Pick(const NodeName& name);
    /// The same, but if it's one of several that are picked, they all stay so.
    void PickUnlessPicked(const NodeName& name);
    /// The picked nodes', in the order they were picked.
    auto PickedNames() const -> std::vector<NodeName>;
    /// What's picked, or would be if the box in hand were let go now.
    auto PicksSeen() const -> const Picks&;
    /// The wires among those, if they're on the level being worked in.
    auto WiresPicked() const -> std::vector<WireSeen>;
    /// Where these run, on the level being worked in, and what's round them.
    auto WaysOf(const std::vector<WireSeen>& wires) -> WireWays;
    /// The box in hand, in points, once it's dragged.
    auto BoxSeen() const -> std::optional<Rect>;
    /// The pin that a press there would take a wire from. Nullopt: there's none in reach, or the
    /// press is for something else.
    auto PinToTake(Pointer at) const -> std::optional<Pin>;
    /// What that pin takes or gives, in words. Empty: there's none.
    auto DescribePinToTake(Pointer at) const -> std::string;
    /// Has that pin stand out until Renew, and if the press would pick up the wire that's in it,
    /// that too, both in the colour `lifted`. Returns whether there's one.
    auto LightPinToTake(Pointer at, Vec3 lifted) -> bool;
    /// Has the slider in the hand stand out until Renew. With none, it's the slider or heading that
    /// a press at `free` would be for. Returns whether there's one.
    auto LightRowToTake(const std::optional<Pointer>& free) -> bool;
    /// The wire a click there would pick. Nullopt: there's none, or something lies over it.
    auto WireUnder(Pointer at) -> std::optional<WireSeen>;
    /// Picks every node on the level being worked in, but not a group's edge.
    void PickAllHere();
    /// What's picked on the level being worked in, by name. Nullopt: nothing is there.
    auto PickedHere() const -> std::optional<PickedWish>;
    /// What that covers of the window, in points: for a wire, the way from pin to pin.
    auto BoxOfPicked() const -> std::optional<Rect>;
    /// Asks for that to be done with what's picked, if it's on the level being worked in, and
    /// nothing is held. Arranging is for the whole level unless several nodes are picked. Turning
    /// the wires' ends changes nothing in the show, so the hands do it themselves.
    void AskForPicked(PickedAct act);
    /// Brings the picked node to the middle, if it's the only one.
    void ShowPicked();
    /// The same, but only if its title is out of the window.
    void ShowPickedIfHidden();
    /// Brings all that's picked here to the middle, from where the whole level would fit, or close
    /// up. With nothing picked: ShowAll.
    void ShowPicks(bool isCloseUp);
    /// After arranging: the whole level, or the picked nodes if they're not all in the window.
    void ShowArranged();

    /// Where the right button was clicked on the ground since the last time: a new node goes there.
    /// Nullopt: it wasn't, or it dragged, to turn something.
    auto TakeGroundClick() -> std::optional<GroundPlace>;

    /// The node or wire that the right button was clicked on since the last time, and didn't drag.
    /// It's picked by now, along with what was picked if it was part of that.
    auto TakeMenuClick() -> std::optional<MenuClick>;

    // What's where on the level being worked in, for something that's carried over it.
    auto GroundAt(Pointer at) const -> GroundPlace;
    auto NodeAt(Pointer at) const -> std::optional<NodeName>;
    /// What the node covers of the window, in points. Nullopt: it isn't on that level.
    auto BoxOf(const NodeName& name) const -> std::optional<Rect>;
    /// What something of this size covers of it, there on the level.
    auto BoxInWindow(const Rect& onLevel) const -> Rect;

    /// The node in the hand, and what it covers of its level now. Nullopt: there's none, or it
    /// hasn't moved.
    auto NodeCarried() const -> std::optional<CarriedNode>;
    /// The wires on the level being worked in that run through `onLevel`, the nearest to its middle
    /// first.
    auto WiresThrough(const Rect& onLevel) -> std::vector<WireSeen>;
    /// Whether a wire goes in or out there, a group's own too.
    auto IsWired(const PinName& pin) const -> bool;
    /// Has `wire` stand out in this colour, and those pins that can be seen, until Renew.
    void Light(const WireSeen& wire, const std::vector<PinName>& pins, Vec3 colour);
    auto Lit() const -> const std::vector<LitWire>&
    {
        return m_lit;
    }

    /// Puts what's held where the hand is, and moves the view on.
    void Step(float seconds);

    /// The only node that's picked. Node -1: none, or several.
    auto PickedNode() const -> Picked;
    auto LevelHere() const -> int;
    /// The side every node shows, or is turning to.
    auto SideShown() const -> Side;
    auto WireHeld() const -> const std::optional<WireInHand>&
    {
        return m_wire;
    }

private:
    enum class Holding
    {
        Nothing,
        Canvas, //!< To move the view.
        Box,
        Node,
        Slider,
        NodeTurn,
        Wire,
        ViewTurn
    };

    auto SightAt(Pointer at) const -> Ray;
    auto Held() -> Node&;
    auto IsOnSigns(Pointer at) const -> bool;
    void FindHeldAgain(const Graph& fresh);
    void KeepViewOn(int level, const Graph& before, const Graph& after);
    void FollowLevel(const Mat4& was, const Mat4& now);
    /// The view moves with the hand.
    void HoldCanvas();
    void PressNode(const PlacedLevel& level, const Hit& hit, int clicks, bool isAdding);
    void PickLetGo();
    /// What a right click there would be on, if it's something with a menu.
    auto MenuUnder(const PlacedLevel& level, const Hit& hit, Pointer at)
        -> std::optional<MenuClick>;
    /// Picks what was right-clicked, unless it's picked already.
    void PickForMenu(const MenuClick& click);
    /// A click with Option on a wire takes it out, as in the 2D graph.
    void RemoveClickedWire(Pointer at);
    void PickWireAt(Pointer at, bool isAdding);
    void PickBoxed();
    /// Those of these wires that are on the level being worked in.
    auto WiresHere(const std::vector<PinName>& names) const -> std::vector<WireSeen>;
    auto HasPicksHere() const -> bool;
    /// What the picked nodes, and those at the picked wires' ends, cover of the level being worked
    /// in. Nullopt: nothing is picked there.
    auto PartPicked() const -> std::optional<Rect>;
    auto HasSeveralPicked() const -> bool;
    void AskToArrange();
    void StartBox(const PlacedLevel& level, Pointer at, const PressKeys& keys);
    void DragBox(Pointer to);
    void PutNodesHome();
    auto ClickTrail(Pointer at) -> bool;
    void TakeNode(const PlacedLevel& level, const Hit& hit, int clicks);
    void TakeNodes(const Hit& hit);
    auto PinToTake(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>;
    void TakePin(const PlacedLevel& level, const Pin& pin, Pointer at);
    auto PinUnder(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>;
    auto NearestPin(const SeenLevel& seen, Pointer at) const -> std::optional<Pin>;
    /// How far from its middle a pin can be taken, in points, with `hit` under the pointer.
    auto ReachOf(const SeenLevel& seen, const Pin& pin, const Hit& hit) const -> float;
    auto IsForOther(const SeenLevel& seen, const Pin& pin, const Hit& hit) const -> bool;
    /// Whether its node is big enough from here for a press on it.
    auto CanTake(const SeenLevel& seen, const Pin& pin) const -> bool;
    auto HasPinsToSee(const SeenLevel& seen, const PlacedNode& placed) const -> bool;
    /// The pixels of the graph that a node is wide.
    auto PixelsWide(const SeenLevel& seen, const PlacedNode& placed) const -> float;
    auto PointsPerUnit(const PlacedNode& placed) const -> float;
    auto InPoints(const PlacedLevel& level, Vec3 onLevel) const -> Pointer;
    auto InWindow(Vec3 world) const -> Pointer;
    /// The point under the pointer, on the plane the level's wires run in.
    auto OnWires(const PlacedLevel& level, Pointer at) const -> Vec3;
    auto TakeSliderAt(const PlacedLevel& level, const Hit& hit) const
        -> std::optional<SliderInHand>;
    /// A node's front that's big and square enough to read, under the pointer.
    struct FrontHit {
        Hit hit{};
        const Node* node{nullptr};
    };
    auto FrontAt(const PlacedLevel& level, Pointer at) const -> std::optional<FrontHit>;
    /// What a click there asks for: a collapse mark's or a heading's wish.
    auto ClickAt(const PlacedLevel& level, Pointer at) const -> std::optional<Wish>;
    /// The slider or heading that a press there is for, if no key is down with it.
    auto RowToTake(Pointer at) const -> std::optional<SliderInHand>;
    /// The heading under the pointer, as a wish to open or close it.
    auto HeadingAt(const PlacedLevel& level, Pointer at) const -> std::optional<FoldWish>;
    void SlideHeld(Pointer at);
    void DragNodes(Pointer to);
    void DragWire(Pointer to);
    void HoldNode(Node& node, float turn, const Picked& here) const;
    void HoldNodes();
    void StepTurn(float seconds);
    void TurnTo(float quarters);
    void FaceFront();
    /// Turns the nodes at the picked wires' ends to show them, or if they do, back again.
    void TurnEnds();
    /// Has the nodes that `m_turnsEnds` is for turn, and the others go back.
    void TurnEndsOfPicked();

    Graph& m_graph;
    View& m_view;
    float m_width{1.0f}, m_height{1.0f}, m_pixel{1.0f};
    Pointer m_pointer{}, m_pressedAt{};
    Holding m_holding{Holding::Nothing};
    Picks m_picks{};
    std::optional<Picks> m_ifClicked{}; //!< What's picked if a node is let go without a drag.
    Picked m_held{};
    bool m_hasDragged{false}; //!< Since the press, the pointer was further off than a slip.
    std::optional<SliderInHand> m_slider{};
    std::optional<SliderInHand> m_typed{};
    std::optional<Wish> m_click{}; //!< Asked for if what's pressed is let go without a drag.
    std::vector<NodeInHand> m_nodes{}; //!< `m_held`, and what's picked with it.
    std::optional<BoxInHand> m_box{};
    std::vector<Wish> m_wishes{};
    std::optional<GroundPlace> m_groundPressed{}; //!< By the right button, which is still down.
    std::optional<GroundPlace> m_groundClicked{};
    std::optional<MenuClick> m_menuPressed{}; //!< As m_groundPressed, but on a node or wire.
    std::optional<MenuClick> m_menuClicked{};

    // Turning every node, in quarters.
    int m_turnedLevel{0};
    float m_turned{0.0f}, m_turnGoal{0.0f};
    float m_turnSpeed{0.0f}; //!< A second.

    // Turning those at the picked wires' ends, on top of that.
    bool m_turnsEnds{false};
    std::vector<PinName> m_turnedFor{}; //!< Both ends of each wire they were last turned for.
    std::vector<OwnTurn> m_ownTurns{};  //!< On m_turnedLevel.

    std::optional<WireInHand> m_wire{};
    std::vector<LitWire> m_lit{};
    WireRoutes m_routes{}; //!< Of the level WiresThrough was last asked about.
};

} // namespace gv::graphview
