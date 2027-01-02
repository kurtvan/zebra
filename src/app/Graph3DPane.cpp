// The 3D graph's frame in the Graph pane. See Graph3DPane.hpp.

#include "app/Graph3DPane.hpp"

#include "app/DuplicateKey.hpp"
#include "app/Graph3DEdits.hpp"
#include "app/GraphHelp.hpp"
#include "common/Profiler.hpp"
#include "graphview/LayOut.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace gv::app {

namespace {

constexpr float kPointsPerBigPixel = 2.f;
constexpr const char* kGraphButton = "##3d-graph";

/// The keys with Cmd, which are for what's selected. Not while a control is held or typed into.
auto ReadCommandKey() -> Graph3DKey
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool isCommand = (io.KeySuper || io.KeyCtrl) && !io.KeyAlt;
    if (!isCommand || ImGui::IsAnyItemActive())
        return Graph3DKey::None;

    const DuplicateTarget copied =
        RouteDuplicateKey(KeyFocus::NodeCanvas, true, io.KeyShift, io.KeyAlt, io.WantTextInput);
    if (copied == DuplicateTarget::Nodes && ImGui::IsKeyPressed(ImGuiKey_D, false))
        return Graph3DKey::Duplicate;
    if (ImGui::IsKeyPressed(ImGuiKey_G, false))
        return io.KeyShift ? Graph3DKey::Ungroup : Graph3DKey::Group;
    if (!io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_A, false))
        return Graph3DKey::SelectAll;

    return Graph3DKey::None;
}

/// The key pressed this frame, if it's one of the graph's. Only Delete's go with Option.
auto ReadKey(bool showsAll) -> Graph3DKey
{
    if (showsAll)
        return Graph3DKey::ShowAll;

    const ImGuiIO& io = ImGui::GetIO();
    const bool isShortcut = io.KeySuper || io.KeyCtrl || io.KeyAlt;

    // With or without Cmd and the rest, as in the 2D graph. Not while a control is held or typed
    // into.
    const bool isDelete = ImGui::IsKeyPressed(ImGuiKey_Backspace, false) ||
                          ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    if (isDelete && !ImGui::IsAnyItemActive())
        return Graph3DKey::Delete;
    if (isShortcut)
        return ReadCommandKey();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        return Graph3DKey::GoOut;
    if (ImGui::IsKeyPressed(ImGuiKey_F, false))
        return io.KeyShift ? Graph3DKey::CloseUp : Graph3DKey::ShowPicks;
    if (ImGui::IsKeyPressed(ImGuiKey_R, false))
        return io.KeyShift ? Graph3DKey::TurnAllBack : Graph3DKey::TurnAll;
    if (!io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_H, false))
        return Graph3DKey::HideSliders;

    return Graph3DKey::None;
}

/// What the keys that are down make of a left press: Shift or Cmd adds to the selection, Option has
/// a box take wires, and Space moves about.
auto ReadPressKeys() -> graphview::PressKeys
{
    const ImGuiIO& io = ImGui::GetIO();
    return {.isAdding = io.KeyShift || io.KeySuper || io.KeyCtrl,
            .isForWires = io.KeyAlt,
            .isPanning = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput};
}

/// Whether `point` is on a control that a press now would be for: nothing's over it, the graph
/// isn't holding anything, and Space isn't down to move about.
auto IsForControl(const Graph3DControls& controls, ImVec2 point) -> bool
{
    const bool isGraphHeld = ImGui::GetActiveID() == ImGui::GetID(kGraphButton);
    const bool isGraphs = isGraphHeld || ReadPressKeys().isPanning;
    return !isGraphs && ImGui::IsWindowHovered() && controls.NodeAt(point).has_value();
}

/// Whether `point` is on the bar beside what's selected, with nothing over it.
auto IsOverBar(const Graph3DControls& controls, ImVec2 point) -> bool
{
    return controls.IsOnBar(point) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
}

/// Lays an invisible button where the graph is, and reads what the hand does on it. A left press
/// on a control isn't the graph's.
auto ReadInput(const Graph3DPlace& place, bool isMenuOpen, bool isOnControl) -> Graph3DInput
{
    const ImGuiButtonFlags buttons =
        ImGuiButtonFlags_MouseButtonRight | (isOnControl ? 0 : ImGuiButtonFlags_MouseButtonLeft);
    ImGui::SetCursorScreenPos(place.origin);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true); // else Return would press it
    if (isOnControl)
        ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton(kGraphButton, place.size, buttons);
    ExplainItemWithOption(help::kGraph3D);
    ImGui::PopItemFlag();

    // The scroll is the graph's, and moves no window.
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelX);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);

    const ImGuiIO& io = ImGui::GetIO();
    const bool isPressed = ImGui::IsItemActivated();
    const bool isLeft = io.MouseClicked[ImGuiMouseButton_Left];
    const float bottom = place.origin.y + place.size.y;

    return {.pointer = {io.MousePos.x - place.origin.x, bottom - io.MousePos.y},
            .isOver = isOnControl || ImGui::IsItemHovered(),
            .hasFocus = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows),
            .isTyping = io.WantTextInput && !place.showsAll,
            .isMenuOpen = isMenuOpen,
            .leftClicks = isPressed && isLeft ? io.MouseClickedCount[ImGuiMouseButton_Left] : 0,
            .isRightPressed = isPressed && !isLeft,
            .isHeld = ImGui::IsItemActive(),
            .with = ReadPressKeys(),
            .scrolledAcross = io.MouseWheelH,
            .scrolledUp = io.MouseWheel,
            .isZoomKeyDown = io.KeySuper || io.KeyCtrl,
            .pinch = place.pinch,
            .key = ReadKey(place.showsAll)};
}

/// Has the app give the pictures that can be seen from here, on blocks and on `labels`, and make
/// them.
auto AskForPictures(const graphview::Graph& graph,
                    const graphview::View& view,
                    const Graph3DInput& input,
                    const Graph3DWireLabels& labels,
                    const Graph3DPlace& place) -> graphview::ScreenPictures
{
    if (!place.picturesOf)
        return {};

    graphview::PicturesSeen seen{
        .places = graphview::SeePictures(graph, view, place.size.y / kPointsPerBigPixel)};
    labels.AskForPictures(seen);
    if (input.isOver)
        seen.underPointer =
            graphview::PictureUnder(graph, view, input.pointer.x / place.size.x * 2.f - 1.f,
                                    input.pointer.y / place.size.y * 2.f - 1.f);
    return place.picturesOf(seen);
}

/// Along the bottom of an empty scene, under its Viewport.
void SayHowToBegin(const model::Graph& scene, const Graph3DPlace& place)
{
    const char* words = HowToBegin(scene);
    if (words == nullptr)
        return;

    constexpr float kDown = 0.9f;
    constexpr float kRoom = 8.f; // round the words
    const ImVec2 size = ImGui::CalcTextSize(words);
    const ImVec2 at(std::floor(place.origin.x + (place.size.x - size.x) * 0.5f),
                    std::floor(place.origin.y + place.size.y * kDown - size.y));
    const ImVec2 corner(at.x + size.x + kRoom, at.y + size.y + kRoom);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled({at.x - kRoom, at.y - kRoom}, corner, ImGui::GetColorU32(ImGuiCol_PopupBg));
    draw->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), words);
}

/// In the graph's place. Returns whether the 2D graph was asked for.
auto DrawCannotDraw(const Graph3DPlace& place) -> bool
{
    ImGui::SetCursorScreenPos(place.origin);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted("The 3D graph can't be drawn on this Mac. Your show plays on, and the "
                           "2D graph still works.");
    ImGui::PopTextWrapPos();

    const bool wants2D = ImGui::Button("Show the 2D graph");
    ExplainItem(help::kShow2DGraph);
    return wants2D;
}

/// Tells the app what's selected, if that's something else than `before`.
void TellSelection(const graphview::Hands& hands,
                   const std::vector<graphview::NodeName>& before,
                   std::vector<graphview::NodeName>* selected)
{
    std::vector<graphview::NodeName> now = hands.PickedNames();
    if (now != before && selected != nullptr)
        *selected = std::move(now);
}

/// Selects what an edit made, or the node that was added, and has what's new or was arranged in
/// sight.
void ShowResult(graphview::Hands& hands,
                const CarriedOut& done,
                const std::optional<graphview::NodeName>& added)
{
    if (!done.made.empty())
        hands.PickAll(done.made);
    if (done.isArranged)
        hands.ShowArranged();
    if (!added)
        return;

    hands.Pick(*added);
    hands.ShowPickedIfHidden();
}

/// H: hides the sliders on every block of the scene, in groups too, or if none shows any, brings
/// them all back.
void HideOrShowSliders(const graphview::Graph& graph, const Graph3DPlace& place)
{
    if (!place.hideSlidersOnAll)
        return;

    const auto showsSliders = [](const graphview::Node& node) {
        return HasSlidersButton(node) && !node.hidesSliders;
    };
    const bool anyShows = std::ranges::any_of(graph.levels, [&](const graphview::Level& level) {
        return std::ranges::any_of(level.nodes, showsSliders);
    });
    place.hideSlidersOnAll(anyShows);
}

} // namespace

Graph3DPane::Sight::Sight(graphview::Graph fresh)
    : graph(std::move(fresh))
{
}

void Graph3DPane::ForgetScene(const std::string& scene)
{
    m_sights.erase(scene);
}

void Graph3DPane::ForgetEveryScene()
{
    m_sights.clear();
}

/// With the scene as it is now.
auto Graph3DPane::SightOf(const std::string& scene,
                          NodeContext& context,
                          const BlockScreens& screens) -> Sight&
{
    graphview::Graph fresh = graphview::LayOut(ReadSceneBlocks(context, screens));
    const auto kept = m_sights.find(scene);

    if (kept == m_sights.end())
        return m_sights.try_emplace(scene, std::move(fresh)).first->second;

    kept->second.hands.Renew(std::move(fresh));
    return kept->second;
}

/// Shows the whole scene, and again when the pane is another size, until the view is moved: a pane
/// that's just opened has its final size only a few frames later.
void Graph3DPane::FitUntilMoved(Sight& sight, ImVec2 size)
{
    sight.hands.SetWindow(size.x, size.y, kPointsPerBigPixel);

    const graphview::Look& now = sight.view.Now();
    const bool isNew = sight.size.x == 0.f;
    const bool isResized = size.x != sight.size.x || size.y != sight.size.y;
    const bool isWhole = now.at == sight.whole.at && now.distance == sight.whole.distance;
    sight.size = size;

    if (!isNew && !(isResized && isWhole))
        return;

    sight.whole = graphview::LookAtLevel(sight.graph, sight.view, 0);
    sight.view.Jump(sight.whole);
}

/// Marks the nodes that are selected elsewhere: in the Nodes pane, the 2D graph or the editor view.
void Graph3DPane::PickSelected(Sight& sight, const Graph3DPlace& place)
{
    if (place.selected == nullptr)
        return;

    sight.hands.PickAll(*place.selected);
    if (place.showsSelected)
        sight.hands.ShowPicked();
}

/// Also in the frame after a menu closes: Dear ImGui closes one at the start of the frame, and the
/// Esc that did it is still there to read.
auto Graph3DPane::IsMenuInTheWay() -> bool
{
    const bool isOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    const bool wasOpen = std::exchange(m_wasMenuOpen, isOpen);
    return isOpen || wasOpen;
}

/// What's held in a scene that's no longer shown, or wasn't for a while, is put back.
void Graph3DPane::LetGoOfOtherScenes(const std::string& scene, NodeContext& context)
{
    const int frame = ImGui::GetFrameCount();
    const bool isSame = scene == m_shown && frame <= m_shownIn + 1;
    const auto left = m_sights.find(m_shown);
    m_shownIn = frame;

    if (!isSame && left != m_sights.end())
    {
        left->second.hands.PutBack();
        left->second.hands.StopTyping();
        CarryOut(left->second.hands.TakeWishes(), context);
    }
    if (!isSame)
        m_controls.LetGo(context);
    m_shown = scene;
}

void Graph3DPane::TakeFiles(const std::string& scene,
                            const std::vector<std::filesystem::path>& files,
                            ImVec2 at)
{
    m_dropping.TakeFiles(scene, files, at);
}

/// From the Add menu, or files that are dropped. Returns the new node.
auto Graph3DPane::AddNodes(const std::string& scene,
                           graphview::Hands& hands,
                           NodeContext& context,
                           const Graph3DPlace& place) -> std::optional<graphview::NodeName>
{
    const auto picked = m_adding.Draw(hands, scene, context, place.screens);
    const DropTarget target{scene, place.origin, place.size, place.screens};
    const auto dropped = m_dropping.Draw(hands, context, target);
    return picked ? picked : dropped;
}

/// Has the pins and wires stand out that what's in the hand would go to, or that a click at the
/// `free` pointer would pick.
void Graph3DPane::GuideWires(graphview::Hands& hands,
                             NodeContext& context,
                             const std::optional<graphview::Pointer>& free,
                             const graphview::PressKeys& keys)
{
    m_wires.Guide(hands, context.SceneGraph());
    m_onWire = m_wireDrops.FindForCarried(hands, context);
    LightWhatIsTaken(hands, free, keys);
}

/// A right press on a block's own control is for the block, as in the 2D graph. The control takes
/// it from the graph's button, so it's read here.
void Graph3DPane::ReadRightOnControl(Graph3DInput& input,
                                     const graphview::Hands& hands,
                                     bool isOnControl)
{
    const bool isClicked = isOnControl && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    const bool isOnBlock =
        isClicked && hands.NodeAt(input.pointer) == m_controls.NodeAt(ImGui::GetIO().MousePos);
    const bool isDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
    m_isRightOnControl = isOnBlock || (m_isRightOnControl && isDown);

    input.isRightPressed = input.isRightPressed || isOnBlock;
    input.isHeld = input.isHeld || (m_isRightOnControl && isDown);
}

/// A press on a block's own control picks its block too, and one on the bar, or on the toolbar's
/// Arrange, asks for what it says.
void Graph3DPane::TakePresses(graphview::Hands& hands,
                              const Graph3DInput& input,
                              bool isOnControl,
                              bool isArranging)
{
    const bool isControlPressed = isOnControl && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (isControlPressed && !input.with.isAdding)
        hands.PickUnlessPicked(*m_controls.NodeAt(ImGui::GetIO().MousePos));

    const std::optional<graphview::PickedAct> pressed = m_controls.TakePressed();
    if (pressed)
        hands.AskForPicked(*pressed);
    if (isArranging)
        hands.AskForPicked(graphview::PickedAct::Arrange);
}

/// Follows the hand and changes the show as it asks, which shows in the same frame. Returns what
/// the hand did.
auto Graph3DPane::TakeHand(const std::string& scene,
                           Sight& sight,
                           NodeContext& context,
                           const Graph3DPlace& place) -> Graph3DInput
{
    const bool isTyped = m_typing.Draw(sight.hands, context, place.origin, place.size.y);
    const ImVec2 pointer = ImGui::GetIO().MousePos;
    const bool isOnControl = IsForControl(m_controls, pointer);
    Graph3DInput input = ReadInput(place, IsMenuInTheWay(), isOnControl);
    input.isOnBar = !input.isOver && IsOverBar(m_controls, pointer);
    ReadRightOnControl(input, sight.hands, isOnControl);
    if (input.key == Graph3DKey::GoOut && m_controls.HasPanel() && AreKeysOurs(input))
    {
        input.key = Graph3DKey::None;
        m_controls.ClosePanels();
    }
    const bool isForAllBlocks = input.key == Graph3DKey::HideSliders;
    if (isForAllBlocks && input.hasFocus && AreKeysOurs(input))
        HideOrShowSliders(sight.graph, place);

    const std::vector<graphview::NodeName> pickedBefore = sight.hands.PickedNames();
    LookRound(sight.hands, input);
    TakePresses(sight.hands, input, isOnControl, place.arranges);
    m_menus.Draw(sight.hands, scene, context);

    const CarriedOut done = CarryOut(sight.hands.TakeWishes(), context, m_onWire, place.screens);
    const auto added = AddNodes(scene, sight.hands, context, place);

    if (isTyped || done.isChanged || added)
        sight.hands.Renew(graphview::LayOut(ReadSceneBlocks(context, place.screens)));
    ShowResult(sight.hands, done, added);

    const bool isFree = input.isOver && !input.isHeld && !isOnControl && !input.with.isPanning;
    GuideWires(sight.hands, context, isFree ? std::optional(input.pointer) : std::nullopt,
               input.with);

    TellSelection(sight.hands, pickedBefore, place.selected);
    if (input.isOver)
        m_pointedAt = ImGui::GetFrameCount();
    return input;
}

/// The nodes' controls and the labels on wires, which go over the graph. Returns the pictures for
/// those and for the blocks.
auto Graph3DPane::DrawOverGraph(Sight& sight,
                                const graphview::View& steady,
                                const Graph3DInput& input,
                                NodeContext& context,
                                const Graph3DPlace& place) -> graphview::ScreenPictures
{
    Graph3DArea area{place.origin, place.size};
    m_wireLabels.Plan(sight.hands, sight.graph, context, area, place.recentOf, place.screens.areOn);
    area.labels = m_wireLabels.Boxes();
    m_controls.Draw(sight.graph, steady, sight.hands, context, area);

    graphview::ScreenPictures pictures =
        AskForPictures(sight.graph, sight.view, input, m_wireLabels, place);
    m_wireLabels.Draw(pictures);
    return pictures;
}

/// A frame of `scene`, as the picture to show. It can draw over the pane meanwhile: a text box.
auto Graph3DPane::MakePicture(const std::string& scene,
                              NodeContext& context,
                              GraphArtist& artist,
                              const Graph3DPlace& place) -> unsigned int
{
    constexpr float kLongestStep = 0.05f; // seconds: a pause doesn't skip a flight
    const ImGuiIO& io = ImGui::GetIO();
    const float sharpness = std::max(io.DisplayFramebufferScale.x, 1.f);
    const auto inPixels = [&](float points) {
        return static_cast<int>(std::lround(points * sharpness));
    };

    LetGoOfOtherScenes(scene, context);
    Sight& sight = SightOf(scene, context, place.screens);
    FitUntilMoved(sight, place.size);
    PickSelected(sight, place);
    const Graph3DInput input = TakeHand(scene, sight, context, place);
    SayHowToBegin(context.SceneGraph(), place);
    sight.hands.Step(std::min(io.DeltaTime, kLongestStep));

    const int height = inPixels(place.size.y);
    const int bigPixel = inPixels(kPointsPerBigPixel);
    const float bigPixelsHigh = static_cast<float>(height) / static_cast<float>(bigPixel);
    const graphview::View steady = m_steady.Follow(sight.view, bigPixelsHigh);
    const auto pictures = DrawOverGraph(sight, steady, input, context, place);

    return artist.DrawGraph({.graph = sight.graph,
                             .view = sight.view,
                             .hands = sight.hands,
                             .pictures = pictures,
                             .behind = place.behind,
                             .width = inPixels(place.size.x),
                             .height = height,
                             .sharpness = sharpness,
                             .bigPixel = bigPixel,
                             .seconds = ImGui::GetTime()});
}

auto Graph3DPane::IsPointerOver() const -> bool
{
    return ImGui::GetFrameCount() - m_pointedAt <= 1;
}

auto Graph3DPane::Draw(const std::string& scene,
                       NodeContext& context,
                       GraphArtist& artist,
                       const Graph3DPlace& place) -> bool
{
    if (!artist.CanDraw())
        return DrawCannotDraw(place);

    // The picture is made last, and goes under what was drawn over it by then.
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->ChannelsSplit(2);
    draw->ChannelsSetCurrent(1);

    unsigned int picture = 0;
    profiler::RunInZone("Graph: 3D", [&] { picture = MakePicture(scene, context, artist, place); });

    const ImVec2 corner(place.origin.x + place.size.x, place.origin.y + place.size.y);
    draw->ChannelsSetCurrent(0);
    draw->AddImage(static_cast<ImTextureID>(picture), place.origin, corner, ImVec2(0, 1),
                   ImVec2(1, 0)); // its bottom row is first
    draw->ChannelsMerge();
    return false;
}

} // namespace gv::app
