// Drawing the Add menu. See AddMenuPopup.hpp.

#include "app/AddMenuPopup.hpp"

#include "app/Help.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>

namespace gv::app {

namespace {

constexpr const char* kPopup = "add-node";

void ExplainEntry(const AddEntry& entry)
{
    const model::NodeHelp help = HelpOf(entry);
    ExplainItem({.name = entry.item->label, .what = help.what, .next = help.next});
}

} // namespace

void AddMenuPopup::Open()
{
    ImGui::OpenPopup(kPopup);
}

void AddMenuPopup::Close()
{
    if (!ImGui::BeginPopup(kPopup))
        return;

    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

auto AddMenuPopup::Draw(const model::Graph& graph) -> std::optional<AddEntry>
{
    if (!ImGui::BeginPopup(kPopup))
        return std::nullopt;

    if (ImGui::IsWindowAppearing())
    {
        m_search.clear();
        m_selected = 0;
        ImGui::SetKeyboardFocusHere(); // typing searches straight away
    }
    ImGui::TextColored(kDim, "Add");

    // Typing lists the matching items of every folder: Enter picks the selected one (the arrow keys
    // move it), Esc clears the search and a second Esc closes the menu.
    const std::vector<AddEntry> entries = AddMenuEntries(graph);
    const bool isEntered = DrawSearchField();
    const std::optional<AddEntry> picked =
        m_search.empty() ? DrawFolders(entries) : DrawFound(entries, isEntered);

    ImGui::EndPopup();
    return picked;
}

auto AddMenuPopup::DrawSearchField() -> bool
{
    constexpr auto kFlags = ImGuiInputTextFlags_EnterReturnsTrue |
                            ImGuiInputTextFlags_EscapeClearsAll |
                            ImGuiInputTextFlags_CallbackHistory; // the field keeps the arrow keys
    const std::string before = m_search;
    const bool isEscape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);

    ImGui::SetNextItemWidth(12.f * ImGui::GetFontSize());
    const bool isEntered =
        ImGui::InputTextWithHint("##add-search", "Type to search", &m_search, kFlags);
    const bool isActive = ImGui::IsItemActive();

    if (isActive && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        ++m_selected;
    if (isActive && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        --m_selected;
    if (m_search != before)
        m_selected = 0;
    if (isEscape && before.empty())
        ImGui::CloseCurrentPopup();

    return isEntered;
}

auto AddMenuPopup::DrawFound(const std::vector<AddEntry>& entries, bool isEntered)
    -> std::optional<AddEntry>
{
    const std::vector<AddEntry> found = SearchAddMenu(entries, m_search);
    m_selected = std::clamp(m_selected, 0, std::max(0, static_cast<int>(found.size()) - 1));

    if (found.empty())
    {
        ImGui::TextColored(kDim, "Nothing matches");
        return std::nullopt;
    }

    std::optional<AddEntry> picked;
    if (isEntered)
    {
        picked = found[static_cast<std::size_t>(m_selected)];
        ImGui::CloseCurrentPopup();
    }

    for (int i = 0; i < static_cast<int>(found.size()); ++i)
    {
        const AddEntry& entry = found[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        if (ImGui::Selectable(entry.item->label, i == m_selected))
            picked = entry;

        ExplainEntry(entry);
        ImGui::SameLine(0.f, 2.f * ImGui::GetFontSize());
        ImGui::TextColored(kDim, "%s", AddFolderName(entry.ui->folder));
        ImGui::PopID();
    }
    return picked;
}

auto AddMenuPopup::DrawFolders(const std::vector<AddEntry>& entries,
                               std::optional<AddFolder> parent) -> std::optional<AddEntry>
{
    std::optional<AddEntry> picked;
    for (AddFolder folder : ShownAddFolders(entries))
    {
        if (ParentAddFolder(folder) != parent)
            continue;

        const bool isOpen = ImGui::BeginMenu(AddFolderName(folder));

        // The folder is still the last item when its submenu is open.
        ExplainItemWithOption({.name = AddFolderName(folder), .what = AddFolderHelp(folder)});

        if (!isOpen)
            continue;

        const std::optional<AddEntry> inFolders = DrawFolders(entries, folder);
        const std::optional<AddEntry> inItems = DrawItems(entries, folder);
        ImGui::EndMenu();

        if (inFolders || inItems)
            picked = inFolders ? inFolders : inItems;
    }
    return picked;
}

auto AddMenuPopup::DrawItems(const std::vector<AddEntry>& entries, AddFolder folder)
    -> std::optional<AddEntry>
{
    std::optional<AddEntry> picked;
    for (const AddEntry& entry : entries)
    {
        if (entry.ui->folder != folder)
            continue;

        if (ImGui::MenuItem(entry.item->label))
            picked = entry;

        ExplainEntry(entry);
    }
    return picked;
}

} // namespace gv::app
