// The Library pane: search and filters, the folder and category tree, the results as a list (the grid is in
// ShellLibraryGrid.cpp), each item's right-click menu, and the library folders. The search logic is LibraryPane.hpp.

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "app/macos/FileDialog.hpp"
#include "common/paths.hpp"
#include "library/LibraryPane.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>

namespace gv::app {

namespace {

/// A small button that stays lit while `on`. Returns true when clicked.
auto ToggleButton(const char* label, bool on) -> bool
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(on ? ImGuiCol_ButtonActive : ImGuiCol_Button));
    const bool clicked = ImGui::SmallButton(label);
    ImGui::PopStyleColor();
    return clicked;
}

/// Asks for a folder and adds it to the library, unless the artist cancels.
void ChooseLibraryFolderToAdd(AppActions& actions)
{
    const auto folder =
        ChooseFolder("Add a library folder: presets, videos and ISF shaders in it are found");
    if (!folder)
        return;

    actions.AddLibraryFolder(*folder);
}

/// One toggle per media type ("Presets", "Videos"...): lit ones narrow the results to those types.
void DrawTypeChips(library::PaneControls& controls)
{
    for (const auto& type : library::MediaTypes())
    {
        ImGui::SameLine();

        const bool isLit = controls.chips.count(type.id) > 0;
        const bool clicked = ToggleButton(type.label.c_str(), isLit);

        HelpText chip = help::kTypeChip;
        chip.name = type.label;
        ExplainItemWithOption(chip);

        if (!clicked)
            continue;

        if (isLit)
            controls.chips.erase(type.id);
        else
            controls.chips.insert(type.id);
    }
}

/// The name shown for a row of the category tree.
auto CategoryRowName(const library::PaneRow& row) -> std::string
{
    if (row.depth == 0)
        return "Everything";
    if (row.depth == 1)
        return library::FolderName(row.folder, paths::BuiltInShadersDir());
    return row.depth == 2 ? row.category : row.subcategory;
}

/// The last item is `row` of the category tree; a library folder's row also gives its path.
void ExplainCategoryRow(const library::PaneRow& row)
{
    const std::string name = CategoryRowName(row);
    const std::string folder = row.depth == 1 ? row.folder : std::string();
    HelpText category = help::WithNow(help::kCategory, folder);
    category.name = name;
    ExplainItemWithOption(category);

    if (!folder.empty() && !HelpIsShowing())
        ShowTip("%s", folder.c_str());
}

void SetUpLibraryListColumns()
{
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 20.f);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 60.f);
    ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch, 0.8f);
    ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    DrawTableHeaders({help::kStarColumn, help::kNameColumn, help::kTypeColumn, help::kDetailsColumn,
                      help::kCategoryColumn, help::kNotesColumn});
}

} // namespace

void TypeBadge(ImDrawList* draw, ImVec2 at, std::string name)
{
    name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    const ImVec2 size = ImGui::CalcTextSize(name.c_str());
    draw->AddRectFilled(at, ImVec2(at.x + size.x + 8.f, at.y + size.y + 2.f),
                        ImGui::GetColorU32(CurrentTheme().badgeBackground), 3.f);
    draw->AddText(ImVec2(at.x + 4.f, at.y + 1.f), ImGui::GetColorU32(kAccent), name.c_str());
}

auto ItemHint(const library::MediaItem& item) -> const char*
{
    if (item.type == library::kPresetType)
        return "Double-click to put it in the live scene (with nothing live, in a new one), "
               "or drag it onto a scene or the Graph.";
    if (item.type == library::kVideoType)
        return "Drag it onto the Graph to add a Video node, or onto a scene to use it.";
    return "Drag it onto the Graph to add its node.";
}

auto PresetNotes(const library::MediaItem& preset, const std::set<std::string>* availableTextures, std::string* details) -> std::string
{
    std::string notes;
    auto add = [&](const std::string& note) { notes += (notes.empty() ? "" : ", ") + note; };
    if (preset.missing)
    {
        add("missing");
        if (details != nullptr)
            *details += "The file isn't there any more.\n";
    }
    if (preset.broken)
    {
        add("broken");
        if (details != nullptr)
            *details += "Failed to load: " + preset.error + "\n";
    }
    if (preset.frameMs > 1000.0 / 60.0)
    {
        char text[48];
        std::snprintf(text, sizeof(text), "heavy %.0f ms", preset.frameMs);
        add(text);
        if (details != nullptr)
            *details += "Measured " + std::string(text + 6) + " per frame: can't reach 60 fps on this machine.\n";
    }
    if (availableTextures != nullptr && !preset.textures.empty())
    {
        const auto missing = library::MissingTextures(preset, *availableTextures);
        if (!missing.empty())
        {
            add(std::to_string(missing.size()) + " texture" + (missing.size() == 1 ? "" : "s") + " missing");
            if (details != nullptr)
            {
                std::string list;
                for (const auto& name : missing)
                    list += (list.empty() ? "" : ", ") + name;
                *details += "Not in your texture folder: " + list + " (renders black).\n";
            }
        }
    }
    return notes;
}

void Shell::DrawLibrary(ShellState& state, AppActions& actions)
{
    const bool focusRequested = m_showBrowserTab > 0 && --m_showBrowserTab == 0;
    if (focusRequested)
        ImGui::SetNextWindowFocus();

    const bool onScreen = ImGui::Begin(kLibrary);
    ExplainPane(help::kLibraryPane);

    if (!onScreen)
    {
        ImGui::End(); // hidden tab: no previews needed
        return;
    }

    // The shaders shipped with the app count as a folder, so the library shows even before the
    // artist adds their own. Folders() stays empty until the first scan, so the artist's own
    // folders count too.
    const bool nothingToList =
        state.library == nullptr ||
        (state.settings->libraryFolders.empty() && state.library->Folders().empty());
    if (nothingToList)
    {
        ImGui::TextColored(kDim, "Add the folders with your MilkDrop presets (e.g. the Cream of "
                                 "the Crop pack), videos and ISF shaders.");
        DrawLibraryFolders(*state.settings, actions);
        ImGui::End();
        return;
    }

    DrawLibraryToolbar(state, actions);
    RefreshLibraryResults(state);
    DrawLibraryResultCount(state, actions);

    // Left: library folders and their categories. Right: results.
    DrawLibraryCategories(*state.library);
    ImGui::SameLine();
    DrawLibraryResults(state, actions);
    ImGui::End();
}

void Shell::DrawLibraryToolbar(ShellState& state, AppActions& actions)
{
    constexpr const char* kSearchHint = "Search name, author, category";
    const float hintWidth = ImGui::CalcTextSize(kSearchHint).x;
    ImGui::SetNextItemWidth(hintWidth + ImGui::GetStyle().FramePadding.x * 2.f);
    ImGui::InputTextWithHint("##search", kSearchHint, &m_controls.text);
    ExplainItemWithOption(help::kSearch);
    DrawTypeChips(m_controls);
    ImGui::SameLine();
    static const char* const kFilters[] = {"Everything", "Favourites", "Recently used", "In this show"};
    int filter = static_cast<int>(m_controls.filter);
    ImGui::SetNextItemWidth(130);
    static constexpr HelpText kFilterHelp[] = {help::kShowEverything, help::kShowFavourites,
                                               help::kShowRecent, help::kShowInShow};

    if (ChooseFromList("##filter", filter, kFilters, kFilterHelp, help::kLibraryFilter))
        m_controls.filter = static_cast<library::PaneFilter>(filter);

    SameLineIfCheckboxFits("Hide broken");
    ImGui::Checkbox("Hide broken", &m_controls.hideBroken);
    ExplainItem(help::kHideBroken);
    SameLineIfCheckboxFits("Grid");
    bool previews = !state.settings->namesOnly;
    if (ImGui::Checkbox("Grid", &previews))
    {
        state.settings->namesOnly = !previews;
        actions.SettingsChanged();
    }
    ExplainItem(help::kGrid);
}

void Shell::RefreshLibraryResults(const ShellState& state)
{
    const auto& library = *state.library;
    const auto query = library::PaneQuery(m_controls);
    const bool inShow = query.inShowOnly;
    if (query == m_lastQuery && m_lastLibraryVersion == state.libraryVersion && !(inShow && m_lastShowRevision != state.document->Revision()))
        return;
    m_inShow.clear();
    m_outside.clear();
    if (inShow)
    {
        const auto files = library::InThisShow(library, library::ShowFiles(state.document->Get()));
        for (const auto& file : files)
            m_inShow.insert(file.id);
        if (query.folder.empty())
            m_outside = library::OutsideItems(files, query.types);
    }
    static const std::set<std::string> noFavourites;
    const library::Marks marks{state.favourites != nullptr ? &state.favourites->Ids() : &noFavourites, state.recent, &m_inShow};
    m_results.clear();
    for (int index : library::Search(library, query, marks))
        m_results.push_back(&library.Items()[static_cast<size_t>(index)]);
    for (const auto& item : m_outside)
        m_results.push_back(&item);
    m_lastQuery = query;
    m_lastLibraryVersion = state.libraryVersion;
    m_lastShowRevision = state.document->Revision();
}

void Shell::DrawLibraryResultCount(const ShellState& state, AppActions& actions)
{
    ImGui::SameLine();
    ImGui::TextColored(kDim, "%zu of %zu", m_results.size(), state.library->Items().size());
    ExplainItemWithOption(help::kResultCount);
    ImGui::SameLine();
    if (state.indexing)
    {
        ImGui::TextColored(kAmber, "Indexing... %d", state.indexProgress);
        ExplainItemWithOption(help::kIndexing);
    }
    else
    {
        if (ImGui::SmallButton("Rescan"))
            actions.RescanLibrary();

        ExplainItem(help::kRescan);
    }

    ImGui::SameLine();

    if (ImGui::SmallButton("Folders..."))
        ImGui::OpenPopup("library-folders");

    ExplainItem(help::kFolders);

    if (ImGui::BeginPopup("library-folders"))
    {
        DrawLibraryFolders(*state.settings, actions);
        ImGui::EndPopup();
    }
}

void Shell::DrawLibraryCategories(const library::Library& library)
{
    const float treeWidth = 230.f;
    ImGui::BeginChild("categories", ImVec2(treeWidth, 0), ImGuiChildFlags_Borders);
    for (const auto& row : library::PaneRows(library, m_controls.chips, m_controls.folder, m_controls.category))
    {
        const std::string label = CategoryRowName(row) + "  " + std::to_string(row.count) + "##" + row.folder + "/" + row.category + "/" + row.subcategory;
        const float indent = static_cast<float>(std::max(row.depth - 1, 0)) * 12.f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        if (ImGui::Selectable(label.c_str(), row.folder == m_controls.folder && row.category == m_controls.category && row.subcategory == m_controls.subcategory))
        {
            m_controls.folder = row.folder;
            m_controls.category = row.category;
            m_controls.subcategory = row.subcategory;
        }

        if (ImGui::IsItemHovered())
            ExplainCategoryRow(row);
    }
    ImGui::EndChild();
}

void Shell::DrawLibraryResults(ShellState& state, AppActions& actions)
{
    ImGui::BeginChild("results", ImVec2(0, 0));
    if (m_results.empty())
        ImGui::TextColored(kDim, state.indexing && state.library->Items().empty() ? "Indexing your library..." : "Nothing matches.");
    else if (!state.settings->namesOnly && state.thumbnails != nullptr)
        DrawLibraryGrid(state, actions);
    else
        DrawLibraryList(state, actions);
    ImGui::EndChild();
}

void Shell::DrawLibraryList(ShellState& state, AppActions& actions)
{
    if (!ImGui::BeginTable("items", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable))
        return;
    SetUpLibraryListColumns();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(m_results.size()));
    while (clipper.Step())
    {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            DrawLibraryListRow(state, actions, *m_results[static_cast<size_t>(row)]);
    }
    ImGui::EndTable();
}

void Shell::DrawLibraryListRow(ShellState& state, AppActions& actions, const library::MediaItem& item)
{
    ImGui::TableNextRow();
    ImGui::PushID(item.id.c_str());

    ImGui::TableNextColumn();
    const bool favourite = state.favourites != nullptr && state.favourites->Contains(item.id);
    if (StarButton("##fav", favourite))
        actions.ToggleFavourite(item.id);

    ExplainItem(help::kStar);

    ImGui::TableNextColumn();
    if (ImGui::Selectable(item.name.c_str(), m_selectedItem == item.id,
                          ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick))
    {
        ClickLibraryItem(state, actions, item);
    }
    if (ImGui::IsItemHovered() && !ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        ShowTip("%s\n%s", item.id.c_str(), ItemHint(item));
    MediaDragSource(item.type, item.id, item.name);
    DrawLibraryItemMenu(state, actions, item);

    ImGui::TableNextColumn();
    TypeBadge(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), item.type);
    ImGui::TableNextColumn();
    ImGui::TextColored(kDim, "%s", library::ItemFacts(item).c_str());
    ImGui::TableNextColumn();
    ImGui::TextColored(kDim, "%s%s%s", item.category.c_str(), item.subcategory.empty() ? "" : " / ", item.subcategory.c_str());

    ImGui::TableNextColumn();
    std::string details;
    ImGui::TextColored(item.missing || item.broken ? kRed : kAmber, "%s", PresetNotes(item, state.availableTextures, &details).c_str());
    if (!details.empty() && ImGui::IsItemHovered())
        ShowTip("%s", details.c_str());
    ImGui::PopID();
}

void Shell::ClickLibraryItem(ShellState& state, AppActions& actions, const library::MediaItem& item)
{
    m_selectedItem = item.id;
    if (item.type == library::kPresetType && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        DoubleClickPreset(state, actions, item.id);
}

void Shell::DrawLibraryItemMenu(ShellState& state,
                                AppActions& actions,
                                const library::MediaItem& item)
{
    if (!ImGui::BeginPopupContextItem("item-menu"))
        return;

    m_selectedItem = item.id;
    DrawSceneItemsForFile(state, actions, item);

    const bool hasFavourites = state.favourites != nullptr;

    if (hasFavourites)
    {
        const char* label = library::FavouriteLabel(*state.favourites, item.id);

        if (ImGui::MenuItem(label))
            actions.ToggleFavourite(item.id);

        HelpText star = help::kStar;
        star.name = label;
        ExplainItem(star);
    }

    ImGui::Separator();

    if (ImGui::MenuItem("Reveal in Finder", nullptr, false, !item.missing))
        RevealInFinder(std::filesystem::path(item.id));

    const char* now = item.missing ? "The file is missing." : "";
    ExplainItem(help::WithNow(help::kRevealFile, now));
    ImGui::EndPopup();
}

/// The menu's items that put the file in a scene.
void Shell::DrawSceneItemsForFile(ShellState& state,
                                  AppActions& actions,
                                  const library::MediaItem& item)
{
    const std::filesystem::path path(item.id);
    const int selected = *state.selectedScene;
    const int sceneCount = static_cast<int>(state.document->Get().scenes.size());
    const bool sceneOpen = selected >= 0 && selected < sceneCount;
    const char* now = sceneOpen ? "" : "Select a scene first.";

    if (item.type == library::kPresetType)
    {
        if (ImGui::MenuItem("Use in Selected Scene", nullptr, false, sceneOpen))
            AssignPreset(state, actions, path, selected);

        ExplainItem(help::WithNow(help::kUseInScene, now));

        if (ImGui::MenuItem("Add as New Scene"))
            AssignPreset(state, actions, path, -1);

        ExplainItem(help::kAddAsScene);
    }

    if (ImGui::MenuItem("Add to the Open Scene", nullptr, false, sceneOpen))
        m_graph.DropFiles(state, actions, selected, {path});

    ExplainItem(help::WithNow(help::kAddToGraph, now));
}

/// The shaders shipped with the app, listed above the artist's folders without a Remove button:
/// they're always there and can't be taken away.
void Shell::DrawBuiltInShadersFolder()
{
    const auto folder = paths::BuiltInShadersDir();
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error))
        return;

    ImGui::TextUnformatted(library::kBuiltInFolderName);
    ImGui::SameLine();
    ImGui::TextColored(kDim, "built in, always listed");
    ExplainItem(help::WithNow(help::kBuiltInFolder, folder.string()));
}

void Shell::DrawLibraryFolders(const Settings& settings, AppActions& actions)
{
    DrawBuiltInShadersFolder();

    std::filesystem::path remove;
    for (const auto& folder : settings.libraryFolders)
    {
        ImGui::PushID(folder.c_str());
        if (ImGui::SmallButton("Remove"))
            remove = folder;

        ExplainItem(help::kRemoveFolder);
        ImGui::SameLine();
        DimTextWrapped("%s", folder.c_str());
        ImGui::PopID();
    }

    if (ImGui::Button("Add Folder..."))
        ChooseLibraryFolderToAdd(actions);

    ExplainItem(help::kAddFolder);

    if (!remove.empty())
        actions.RemoveLibraryFolder(remove);
}

} // namespace gv::app
