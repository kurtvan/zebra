#include "app/nodes/NodeUi.hpp"

#include "app/Widgets.hpp"
#include "library/PresetStepping.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace gv::app::nodes {

namespace {

using model::PresetLayer;

auto ParamsIn(const model::Node& node) -> const model::MilkdropPresetParams&
{
    return model::ParamsOf<model::MilkdropPresetParams>(node);
}

auto PathOf(const model::Node& node) -> const std::filesystem::path&
{
    return ParamsIn(node).path;
}

auto Missing(const model::Node& node, NodeContext& context) -> bool
{
    return !PathOf(node).empty() && !context.FileExists(PathOf(node));
}

/// Puts `preset` on the node, as one undo step named `label`.
void SetPreset(const model::Node& node,
               NodeContext& context,
               const char* label,
               const std::filesystem::path& preset)
{
    context.EditOnce(node, label, [&](model::Node& n) {
        model::ParamsOf<model::MilkdropPresetParams>(n).path = preset;
    });
}

/// The preset ◀ (`by` -1) or ▶ (1) goes to: among the favourites, under the chosen folder, or else
/// in the preset's own folder.
auto FindSteppedPreset(const model::Node& node,
                       NodeContext& context,
                       const library::Library& presets,
                       int by) -> std::optional<std::filesystem::path>
{
    const auto& params = ParamsIn(node);

    if (params.favourites)
        return library::StepFavourite(presets, context.FavouriteIds(), params.path, by);
    if (params.folder)
        return library::StepPresetUnder(presets, *params.folder, params.path, by);
    return library::StepPreset(presets, params.path, by);
}

/// Which of ◀ ▶ Random can be pressed.
struct Stepping {
    bool canStep{false};
    bool canPickRandom{false};
    std::string whyGreyed; //!< Said by the greyed buttons while the favourites are chosen.
};

/// Why there's no other favourite to go to.
auto ExplainNoFavouriteToStepTo(const library::Library& presets,
                                const std::set<std::string>& favourites,
                                const std::filesystem::path& current) -> std::string
{
    const auto found = library::Search(presets, library::FavouritesQuery(), favourites);
    if (found.empty())
        return "Greyed out: none of your favourites are in the library on this Mac.";

    const auto& first = presets.Items()[static_cast<size_t>(found.front())];
    if (found.size() == 1 && first.id == presets.IdForPath(current))
        return "Greyed out: this preset is your only favourite.";

    return "Greyed out: none of your other favourites can be loaded.";
}

auto DescribeStepping(const model::Node& node, NodeContext& context) -> Stepping
{
    const library::Library* presets = context.PresetLibrary();
    const auto& params = ParamsIn(node);
    const bool any = presets != nullptr && !presets->Presets().empty();

    if (!any)
    {
        const char* why = params.favourites ? "Greyed out: there's no preset library yet." : "";
        return {false, false, why};
    }

    if (!params.favourites)
    {
        const bool hasFolder = params.folder || params.path.empty() ||
                               library::FolderOf(*presets, params.path).has_value();
        return {hasFolder, true, {}};
    }

    if (FindSteppedPreset(node, context, *presets, 1))
        return {true, true, {}};

    const auto why = ExplainNoFavouriteToStepTo(*presets, context.FavouriteIds(), params.path);
    return {false, false, why};
}

void DrawStepArrows(const model::Node& node, NodeContext& context, const Stepping& stepping)
{
    const library::Library* presets = context.PresetLibrary();
    const bool favourites = ParamsIn(node).favourites;
    auto step = [&](const char* label, int by) {
        const auto to = FindSteppedPreset(node, context, *presets, by);
        if (!to)
            return;

        SetPreset(node, context, label, *to);
    };

    ImGui::BeginDisabled(!stepping.canStep);

    if (ImGui::ArrowButton("##previous", ImGuiDir_Left))
        step("Previous preset", -1);
    context.Explain({.name = "Previous preset",
                     .what = favourites ? "Goes back to the favourite before, in the list's order."
                                        : "Goes back to the preset before, in this folder.",
                     .now = stepping.whyGreyed});
    ImGui::SameLine();

    if (ImGui::ArrowButton("##next", ImGuiDir_Right))
        step("Next preset", 1);
    context.Explain({.name = "Next preset",
                     .what = favourites ? "Goes on to the next favourite, in the list's order."
                                        : "Goes on to the next preset in this folder.",
                     .now = stepping.whyGreyed});

    ImGui::EndDisabled();
}

void DrawRandomButton(const model::Node& node, NodeContext& context, const Stepping& stepping)
{
    const library::Library* presets = context.PresetLibrary();
    const bool favourites = ParamsIn(node).favourites;

    ImGui::BeginDisabled(!stepping.canPickRandom);
    if (ImGui::Button("Random"))
    {
        const auto& path = PathOf(node);
        const auto to = favourites ? library::RandomFavourite(*presets, context.FavouriteIds(),
                                                              path, context.Random())
                                   : library::RandomPreset(*presets, path, context.Random());
        if (to)
            SetPreset(node, context, "Random preset", *to);
    }
    ImGui::EndDisabled();

    context.Explain({.name = "Random",
                     .what = favourites ? "Picks any of your favourites."
                                        : "Picks any preset from the whole library.",
                     .now = stepping.whyGreyed});
}

void DrawBrowseToggle(const model::Node& node, NodeContext& context)
{
    PresetBrowserState& browser = context.PresetBrowser(node);
    const bool open = browser.open;

    if (open)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button("Browse"))
        browser.open = !browser.open;
    if (open)
        ImGui::PopStyleColor();

    context.Tooltip("Opens the library here. Click a preset to use it, or choose the folder "
                    "that ◀ and ▶ step through.");
}

/// ◀ ▶ and Random, skipping broken presets, then the Browse toggle. Each press is one undo step.
/// Without a chosen folder or the favourites, ◀ ▶ need the preset to be in the library (with none
/// chosen, they step through all of it).
void DrawStepping(const model::Node& node, NodeContext& context)
{
    const Stepping stepping = DescribeStepping(node, context);

    DrawStepArrows(node, context, stepping);
    ImGui::SameLine();
    DrawRandomButton(node, context, stepping);
    ImGui::SameLine();
    DrawBrowseToggle(node, context);
}

constexpr int kFolderRows = 5;  //!< Folder rows the browser shows; more scroll.
constexpr int kGridColumns = 2; //!< Pictures wide enough to render down to about 60% zoom.
constexpr int kGridRows = 3;    //!< Rows of pictures shown; more scroll.
constexpr int kListRows = 8;    //!< Names shown in the list view.
constexpr float kScrollbar = 6.f;
constexpr float kStarInset = 4.f; //!< A star's distance from its picture's corner.

/// A thin bar at the right of the list from `min` to `max`, showing which of its `rows` are in view.
void DrawScrollbar(ImVec2 min, ImVec2 max, float first, int visible, int rows)
{
    if (rows <= visible)
        return;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = max.x - kScrollbar + 2.f;
    const float height = max.y - min.y;
    const float rounding = std::min(ImGui::GetStyle().ScrollbarRounding, 2.f);
    draw->AddRectFilled(ImVec2(left, min.y), max,
                        ImGui::GetColorU32(CurrentTheme().listScrollTrack), rounding);

    const float top = min.y + height * std::floor(first) / static_cast<float>(rows);
    const float bottom = top + height * static_cast<float>(visible) / static_cast<float>(rows);
    draw->AddRectFilled(ImVec2(left, top), ImVec2(max.x, bottom),
                        ImGui::GetColorU32(CurrentTheme().listScrollThumb), rounding);
}

void DrawSearchRow(NodeContext& context, PresetBrowserState& browser, bool favouritesChosen)
{
    const char* hint = browser.wholeLibrary ? "Search the whole library" : "Search this folder";
    if (favouritesChosen)
        hint = "Search your favourites";

    ImGui::SetNextItemWidth(context.width);
    ImGui::InputTextWithHint("##search", hint, &browser.search);

    ImGui::BeginDisabled(favouritesChosen);
    ImGui::Checkbox("Whole library", &browser.wholeLibrary);
    ImGui::EndDisabled();
    context.Explain(
        {.name = "Whole library",
         .what = "Searches every preset, not just this folder's.",
         .now = favouritesChosen ? "Greyed out: the search looks through your favourites." : ""});

    ImGui::SameLine();
    ImGui::Checkbox("List", &browser.list);
    context.Tooltip("Shows names in a list instead of pictures.");
}

void ExplainFolderRow(NodeContext& context, const library::FolderRow& row)
{
    if (row.favourites)
    {
        context.Explain({.name = "Favourites",
                         .what = "◀ ▶ and Random go through your favourites, from every folder."});
        return;
    }

    std::string text = "◀ ▶ step through the whole library.";
    if (row.depth > 0)
    {
        const std::string name = library::FolderName(row.category, row.subcategory);
        text = "◀ ▶ step through " + name + " and its subfolders.";
    }
    context.Tooltip(text.c_str());
}

/// Saves the clicked `row` on the node, as one undo step.
void ChooseFolderRow(const model::Node& node, NodeContext& context, const library::FolderRow& row)
{
    context.EditOnce(node, "Choose Preset Folder", [&](model::Node& n) {
        auto& params = model::ParamsOf<model::MilkdropPresetParams>(n);
        params.favourites = row.favourites;
        if (!row.favourites)
            params.folder = library::FolderName(row.category, row.subcategory);
    });
}

/// The row for what the node steps through: the favourites, the chosen folder, or the preset's own.
auto FindChosenRow(const model::Node& node, const library::Library& presets) -> library::FolderRow
{
    const auto& params = ParamsIn(node);
    const std::string folder =
        params.folder.value_or(library::FolderOf(presets, params.path).value_or(""));
    const library::Query query = library::FolderQuery(folder);

    library::FolderRow row;
    row.category = query.category;
    row.subcategory = query.subcategory;
    row.favourites = params.favourites;
    return row;
}

/// The Favourites row and the folder tree. Returns the row that's chosen after this frame's click.
auto DrawFolderList(const model::Node& node, NodeContext& context, const library::Library& presets)
    -> library::FolderRow
{
    PresetBrowserState& browser = context.PresetBrowser(node);
    const library::FolderRow chosen = FindChosenRow(node, presets);

    auto rows = library::FolderRows(presets, chosen.category);
    const auto favourites =
        library::Search(presets, library::FavouritesQuery(), context.FavouriteIds());
    library::FolderRow favouritesRow;
    favouritesRow.count = static_cast<int>(favourites.size());
    favouritesRow.favourites = true;
    rows.insert(rows.begin(), favouritesRow);

    const int rowCount = static_cast<int>(rows.size());
    const int shown = std::min(kFolderRows, rowCount);
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + context.width,
                     min.y + static_cast<float>(shown) * ImGui::GetTextLineHeightWithSpacing());
    browser.folderScroll =
        ScrollRows(browser.folderScroll, context.Wheel(min, max), rowCount, shown);

    ImGui::BeginGroup();
    const auto clicked = FolderTree(
        rows, static_cast<int>(browser.folderScroll), shown, context.width - kScrollbar - 2.f,
        chosen, [&](const library::FolderRow& row) { ExplainFolderRow(context, row); });
    ImGui::EndGroup();
    DrawScrollbar(min, max, browser.folderScroll, shown, rowCount);

    if (!clicked)
        return chosen;

    ChooseFolderRow(node, context, *clicked);
    browser.presetScroll = 0.f;
    return *clicked;
}

/// The presets to list: the favourites, or the folder's (the whole library's while searching all
/// of it), narrowed by the search box.
auto FindListedPresets(const library::Library& presets,
                       const library::FolderRow& chosen,
                       const PresetBrowserState& browser,
                       const std::set<std::string>& favourites) -> std::vector<int>
{
    const std::string folder = library::FolderName(chosen.category, chosen.subcategory);
    const bool everywhere = browser.wholeLibrary && !browser.search.empty();

    library::Query query = chosen.favourites ? library::FavouritesQuery()
                                             : library::FolderQuery(everywhere ? "" : folder);
    query.text = browser.search;
    return library::Search(presets, query, favourites);
}

/// A preset's name and author, for its tooltip.
auto Describe(const library::PresetInfo& preset) -> std::string
{
    return preset.author.empty() ? preset.name : preset.name + "\nby " + preset.author;
}

/// The star that adds `preset` to the favourites or takes it off.
void DrawPresetStar(NodeContext& context,
                    const library::PresetInfo& preset,
                    const std::filesystem::path& path)
{
    const bool favourite = context.FavouriteIds().contains(preset.id);

    if (StarButton("##star", favourite, ImGui::GetTextLineHeight()))
        context.ToggleFavourite(path);

    const std::string what = favourite ? "Takes " + preset.name + " off your favourites."
                                       : "Adds " + preset.name + " to your favourites.";
    context.Explain({.name = "Favourite", .what = what});
}

/// A line of the list view: the star, then the name. Returns whether the name was clicked.
auto DrawPresetName(NodeContext& context,
                    const library::PresetInfo& preset,
                    const std::filesystem::path& path,
                    bool chosen) -> bool
{
    const float starSpace = ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.x;
    const float nameWidth = context.width - kScrollbar - 2.f - starSpace;

    DrawPresetStar(context, preset, path);
    ImGui::SameLine();
    const bool clicked = ImGui::Selectable(preset.name.c_str(), chosen, ImGuiSelectableFlags_None,
                                           ImVec2(nameWidth, 0.f));
    context.Tooltip(Describe(preset).c_str());
    return clicked;
}

/// A picture of the grid from `min` to `max`, with its star in the corner. Returns whether the
/// picture was clicked.
auto DrawPresetCell(NodeContext& context,
                    const library::PresetInfo& preset,
                    const std::filesystem::path& path,
                    bool chosen,
                    ImVec2 min,
                    ImVec2 max) -> bool
{
    ImDrawList* draw = ImGui::GetWindowDrawList();

    ImGui::SetCursorScreenPos(min);
    ImGui::SetNextItemAllowOverlap(); // the star lies on top
    const bool clicked = ImGui::InvisibleButton("##preset", ImVec2(max.x - min.x, max.y - min.y));
    const bool hovered = ImGui::IsItemHovered();
    context.Tooltip(Describe(preset).c_str());

    const unsigned int texture = context.Thumbnail(path, min, max);
    const ImU32 outline = chosen || hovered
                              ? ImGui::GetColorU32(chosen ? kAccent : CurrentTheme().thumbnailHover)
                              : 0;
    PresetPicture(draw, min, max, texture, preset.broken ? "can't load" : "...",
                  preset.broken ? kRed : kDim, outline);

    // On a dark disc, so the star shows on a bright picture. A square, if pictures are.
    const float star = ImGui::GetTextLineHeight();
    const float round = star * 0.2f; // how far the disc sticks out
    const ImVec2 corner(min.x + kStarInset, min.y + kStarInset);
    draw->AddRectFilled({corner.x - round, corner.y - round},
                        {corner.x + star + round, corner.y + star + round},
                        ImGui::GetColorU32(CurrentTheme().thumbnailWell),
                        CurrentTheme().pictureRounding > 0.f ? star * 0.7f : 0.f);
    ImGui::SetCursorScreenPos(corner);
    DrawPresetStar(context, preset, path);

    return clicked;
}

/// Where the browser's presets go: a column of names, or a grid of pictures.
struct PresetLayout {
    bool list{false};
    int perLine{1};
    ImVec2 min;  //!< The top left of the first one shown.
    ImVec2 cell; //!< A picture's size.
    ImVec2 step; //!< From one picture to the next, across and down.
};

auto LayOutPresets(NodeContext& context, bool list) -> PresetLayout
{
    const ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
    const float inner = context.width - kScrollbar - 2.f;
    const float width = std::floor((inner - spacing.x * (kGridColumns - 1)) / kGridColumns);
    const float height = std::floor(width * 9.f / 16.f);
    const float down = list ? ImGui::GetTextLineHeightWithSpacing() : height + spacing.y;

    return {list, list ? 1 : kGridColumns, ImGui::GetCursorScreenPos(), ImVec2(width, height),
            ImVec2(width + spacing.x, down)};
}

/// The preset at `place` among those shown. Clicking it puts it on the node.
void DrawPresetAt(const model::Node& node,
                  NodeContext& context,
                  const PresetLayout& layout,
                  int place,
                  const library::PresetInfo& preset,
                  const std::filesystem::path& path,
                  bool chosen)
{
    ImGui::PushID(preset.id.c_str());

    const int column = place % layout.perLine;
    const int line = place / layout.perLine;
    const ImVec2 min(layout.min.x + static_cast<float>(column) * layout.step.x,
                     layout.min.y + static_cast<float>(line) * layout.step.y);
    const ImVec2 max(min.x + layout.cell.x, min.y + layout.cell.y);

    const bool clicked = layout.list ? DrawPresetName(context, preset, path, chosen)
                                     : DrawPresetCell(context, preset, path, chosen, min, max);
    if (clicked && !chosen)
        SetPreset(node, context, "Change Milkdrop Preset", path);

    ImGui::PopID();
}

/// The presets in `found` as pictures or names, scrolling.
void DrawPresets(const model::Node& node,
                 NodeContext& context,
                 const library::Library& presets,
                 const std::vector<int>& found,
                 const std::string& current)
{
    PresetBrowserState& browser = context.PresetBrowser(node);
    const PresetLayout layout = LayOutPresets(context, browser.list);

    const int count = static_cast<int>(found.size());
    const int lines = (count + layout.perLine - 1) / layout.perLine;
    const int shown = std::min(layout.list ? kListRows : kGridRows, lines);
    const float height = static_cast<float>(shown) * layout.step.y;

    const ImVec2 max(layout.min.x + context.width, layout.min.y + height);
    browser.presetScroll =
        ScrollRows(browser.presetScroll, context.Wheel(layout.min, max), lines, shown);
    const int first = static_cast<int>(browser.presetScroll) * layout.perLine;
    const int end = std::min(count, first + shown * layout.perLine);

    ImGui::BeginGroup();
    for (int i = first; i < end; ++i)
    {
        const auto& preset = presets.Items()[static_cast<size_t>(found[static_cast<size_t>(i)])];
        DrawPresetAt(node, context, layout, i - first, preset, presets.PathForId(preset.id),
                     preset.id == current);
    }

    // The pictures were placed by hand: take up their room.
    if (!layout.list)
    {
        ImGui::SetCursorScreenPos(layout.min);
        ImGui::Dummy(
            ImVec2(context.width - kScrollbar - 2.f, height - ImGui::GetStyle().ItemSpacing.y));
    }
    ImGui::EndGroup();

    DrawScrollbar(layout.min, max, browser.presetScroll, shown, lines);
}

/// What Browse opens inside the node: a search box, the Favourites row and folder tree (choosing
/// one sets what ◀ ▶ step through) and its presets. It zooms with the canvas; the tree and the
/// presets scroll within a fixed height.
void DrawBrowser(const model::Node& node, NodeContext& context)
{
    PresetBrowserState& browser = context.PresetBrowser(node);
    if (!browser.open)
        return;

    const library::Library* presets = context.PresetLibrary();
    if (presets == nullptr || presets->Presets().empty())
    {
        ImGui::TextColored(kDim, "No preset library yet: choose its folder in Setup.");
        return;
    }

    // Read before a click below edits the node.
    const std::string current = presets->IdForPath(PathOf(node));

    DrawSearchRow(context, browser, ParamsIn(node).favourites);
    const library::FolderRow chosen = DrawFolderList(node, context, *presets);
    ImGui::Separator();

    const auto found = FindListedPresets(*presets, chosen, browser, context.FavouriteIds());
    if (!found.empty())
    {
        DrawPresets(node, context, *presets, found, current);
        return;
    }

    const bool noneYet = chosen.favourites && browser.search.empty();
    ImGui::TextColored(kDim,
                       noneYet ? "No favourites yet: press a preset's star." : "No presets match.");
}

/// Favourite (for presets in the library), Choose..., Reveal.
void DrawButtons(const model::Node& node, NodeContext& context)
{
    const auto& path = PathOf(node);
    if (const auto favourite = path.empty() ? std::nullopt : context.IsFavourite(path))
    {
        // The star, centred on the buttons' row.
        const ImVec2 row = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(row.x, row.y + (ImGui::GetFrameHeight() - 15.f) * 0.5f));
        if (StarButton("##favourite", *favourite))
            context.ToggleFavourite(path);
        context.Tooltip("Marks it as a favourite, or takes the mark away.");
        ImGui::SetCursorScreenPos(ImVec2(row.x + 15.f + ImGui::GetStyle().ItemSpacing.x, row.y));
    }
    if (ImGui::Button("Choose..."))
    {
        if (auto file = context.ChooseFile("Choose a preset", {"milk"}))
        {
            const auto chosen = *file;
            context.EditOnce(node, "Change Milkdrop Preset", [&](model::Node& n) { model::ParamsOf<model::MilkdropPresetParams>(n).path = chosen; });
        }
    }
    context.Tooltip("Chooses a preset file. You can also drag one here from the Library.");
    ImGui::SameLine();
    ImGui::BeginDisabled(path.empty() || Missing(node, context));
    if (ImGui::Button("Reveal"))
        context.Reveal(path);
    ImGui::EndDisabled();
    context.Tooltip("Shows the file in Finder.");
}

/// The dot on the node's title: whether its preset is there, loaded and on screen.
auto DescribePresetStatus(const model::Node& node, NodeContext& context) -> NodeStatus
{
    if (PathOf(node).empty())
        return {NodeState::Empty, "No preset chosen."};

    if (Missing(node, context))
        return {NodeState::Missing, "File not found: " + PathOf(node).string()};

    if (const std::string error = context.NodeError(node); !error.empty())
        return {NodeState::Missing, "The preset didn't load: " + error};

    if (context.IsLivePreset(node))
        return {NodeState::Live, "On screen."};

    if (context.SceneReady())
        return {NodeState::Ready, "Ready."};

    return {};
}

/// What it hears, the three layers, then one input per texture the preset samples, plus any wired
/// texture it no longer has (so the wire shows).
auto ListPresetInputs(const model::Node& node, NodeContext& context) -> std::vector<InputSpec>
{
    std::vector<InputSpec> inputs = {
        {model::kPresetAudioInput, {}, model::PortKind::Audio, "Audio"},
        {static_cast<int>(PresetLayer::Feedback), {}, model::PortKind::Picture, "Feedback"},
        {static_cast<int>(PresetLayer::BeforeComposite),
         {},
         model::PortKind::Picture,
         "Before composite"},
        {static_cast<int>(PresetLayer::OnTop), {}, model::PortKind::Picture, "On top"},
    };

    const int texture = static_cast<int>(PresetLayer::Texture);
    std::vector<std::string> names = context.TexturesOf(PathOf(node));

    for (const auto& wire : context.SceneGraph().wires)
    {
        const bool isTextureWire = wire.toNode == node.id && wire.toInput == texture;

        if (isTextureWire && std::ranges::find(names, wire.textureName) == names.end())
            names.push_back(wire.textureName);
    }

    for (const auto& name : names)
        inputs.push_back({texture, name, model::PortKind::Picture, "Texture: " + name});

    return inputs;
}

/// A control that draws itself.
auto DrawnControl(const char* id, decltype(Control::draw) draw) -> Control
{
    Control control;
    control.id = id;
    control.draw = draw;
    return control;
}

auto DescribeMissingPreset(const model::Node& node, NodeContext& context) -> std::string
{
    return Missing(node, context) ? "File not found." : "";
}

auto DescribeDeafPreset(const model::Node& node, NodeContext& context) -> std::string
{
    const auto* audio = context.SceneGraph().WireInto(node.id, model::kPresetAudioInput);

    return audio == nullptr ? "Hears no audio" : "";
}

/// The node's rows, top to bottom.
auto ListPresetControls() -> std::vector<Control>
{
    Control missing;
    missing.kind = Control::Kind::Text;
    missing.warning = true;
    missing.text = DescribeMissingPreset;

    // Quiet, not a warning: a silent preset can be deliberate.
    Control deaf;
    deaf.id = "##deaf";
    deaf.kind = Control::Kind::Text;
    deaf.text = DescribeDeafPreset;

    return {DrawnControl("##stepping", DrawStepping),
            DrawnControl("##browser", DrawBrowser),
            DrawnControl("##buttons", DrawButtons),
            missing,
            deaf,
            {Control::Kind::Inputs}};
}

} // namespace

auto MilkdropPresetUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::MilkdropPreset;
    ui.width = 280.f;
    ui.header = &Theme::nodeTitlePreset;
    ui.folder = AddFolder::Shaders;
    ui.title = [](const model::Node& node, NodeContext&) -> std::string {
        return PathOf(node).empty() ? "Milkdrop preset (none chosen)"
                                    : PathOf(node).stem().string();
    };
    ui.status = DescribePresetStatus;
    ui.libraryPicture = [](const model::Node& node) { return PathOf(node); };
    ui.inputs = ListPresetInputs;
    ui.controls = ListPresetControls();
    ui.addItems = {{"Milkdrop preset"}};

    return ui;
}

} // namespace gv::app::nodes
