#include "app/Widgets.hpp"
#include "app/Help.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace gv::app {

auto Lower(std::string text) -> std::string
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

auto IsVideoFile(const std::filesystem::path& file) -> bool
{
    const auto extension = Lower(file.extension().string());
    return extension == ".mp4" || extension == ".mov" || extension == ".m4v";
}

namespace {

/// A five-pointed star's ten corners, `size` across, in the square at `position`.
void PlaceStarCorners(ImVec2 position, float size, ImVec2 (&corners)[10])
{
    const ImVec2 center(position.x + size * 0.5f, position.y + size * 0.5f + 0.5f);
    for (int i = 0; i < 10; ++i)
    {
        const float radius = (i % 2 == 0) ? size * 0.5f : size * 0.21f;
        const float angle = -1.5707963f + static_cast<float>(i) * 0.6283185f;
        corners[i] =
            ImVec2(center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius);
    }
}

} // namespace

auto StarButton(const char* id, bool on, float size) -> bool
{
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(size, size));
    const bool hovered = ImGui::IsItemHovered();

    ImVec2 corners[10];
    PlaceStarCorners(position, size, corners);

    const Theme& theme = CurrentTheme();
    const ImVec4 offColour = hovered ? theme.starHover : theme.starOff;
    const ImU32 colour = ImGui::GetColorU32(on ? theme.warning : offColour);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (on)
        draw->AddConcavePolyFilled(corners, 10, colour);
    else
        draw->AddPolyline(corners, 10, colour, ImDrawFlags_Closed, 1.2f);
    return pressed;
}

void PresetDragSource(const std::filesystem::path& preset, const std::string& label)
{
    if (!ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
        return;

    const std::string path = preset.string();
    ImGui::SetDragDropPayload(kPresetDragPayload, path.c_str(), path.size() + 1);
    ImGui::Text("%s", label.c_str());
    ImGui::TextColored(
        kDim, "Drop on a scene to use it, below the list to add a scene, or on the Graph:\n"
              "on a node to change it, or on the clean view's picture to put it in the live scene");
    ImGui::EndDragDropSource();
}

void MediaDragSource(const std::string& type, const std::filesystem::path& file, const std::string& label)
{
    if (type == library::kPresetType)
    {
        PresetDragSource(file, label);
        return;
    }
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
    {
        const std::string path = file.string();
        const bool video = type == library::kVideoType;
        ImGui::SetDragDropPayload(video ? kVideoDragPayload : kShaderDragPayload, path.c_str(), path.size() + 1);
        ImGui::Text("%s", label.c_str());
        ImGui::TextColored(kDim, video ? "Drop on the Graph to add a Video node, or on a scene to use it" : "Drop on the Graph to add a shader node");
        ImGui::EndDragDropSource();
    }
}

void PresetPicture(ImDrawList* draw,
                   ImVec2 min,
                   ImVec2 max,
                   unsigned int texture,
                   const char* placeholder,
                   ImVec4 colour,
                   ImU32 outline)
{
    const float rounding = CurrentTheme().pictureRounding;
    draw->AddRectFilled(min, max, ImGui::GetColorU32(CurrentTheme().thumbnailWell), rounding);

    if (texture != 0)
    {
        draw->AddImageRounded(static_cast<ImTextureID>(texture), min, max, ImVec2(0, 1),
                              ImVec2(1, 0), IM_COL32_WHITE, rounding); // GL is bottom-up
    }
    else
    {
        const ImVec2 size = ImGui::CalcTextSize(placeholder);
        const ImVec2 at(min.x + (max.x - min.x - size.x) * 0.5f,
                        min.y + (max.y - min.y - size.y) * 0.5f);
        draw->AddText(at, ImGui::GetColorU32(colour), placeholder);
    }

    if (outline != 0)
        draw->AddRect(min, max, outline, rounding, 0, 2.f);
}

namespace {

auto FolderRowLabel(const library::FolderRow& row) -> std::string
{
    std::string name = row.depth == 2 ? row.subcategory : row.category;
    if (row.depth == 0)
        name = row.favourites ? "Favourites" : "All presets";

    const std::string id = row.favourites ? "favourites" : row.category + "/" + row.subcategory;
    return name + "  " + std::to_string(row.count) + "##" + id;
}

auto IsSameFolder(const library::FolderRow& row, const library::FolderRow& chosen) -> bool
{
    if (row.favourites || chosen.favourites)
        return row.favourites == chosen.favourites;

    const bool sameNames = row.category == chosen.category && row.subcategory == chosen.subcategory;
    return sameNames && (row.depth > 0 || chosen.category.empty());
}

} // namespace

auto FolderTree(std::span<const library::FolderRow> rows,
                int first,
                int count,
                float width,
                const library::FolderRow& chosen,
                const std::function<void(const library::FolderRow&)>& afterRow)
    -> std::optional<library::FolderRow>
{
    std::optional<library::FolderRow> clicked;
    const int end = std::min(static_cast<int>(rows.size()), first + count);

    for (int i = std::max(first, 0); i < end; ++i)
    {
        const auto& row = rows[static_cast<size_t>(i)];
        const std::string label = FolderRowLabel(row);
        const bool selected = IsSameFolder(row, chosen);
        const float indent = static_cast<float>(std::max(row.depth - 1, 0)) * 12.f;

        if (indent > 0.f)
            ImGui::Indent(indent);

        const bool pressed = ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_None,
                                               ImVec2(width - indent, 0.f));
        if (pressed && !selected)
            clicked = row;

        if (afterRow)
            afterRow(row);

        if (indent > 0.f)
            ImGui::Unindent(indent);
    }

    return clicked;
}

auto ScrollRows(float position, float wheel, int rows, int visible) -> float
{
    const float last = static_cast<float>(std::max(rows - visible, 0));
    return std::clamp(position - wheel, 0.f, last);
}

auto ChoiceButton(const char* id, const std::string& label, float width) -> bool
{
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
    const bool pressed = ImGui::Button((label + "  v" + id).c_str(), ImVec2(width, 0.f));
    ImGui::PopStyleVar();
    return pressed;
}

void SameLineIfCheckboxFits(const char* label)
{
    const float width = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                        ImGui::CalcTextSize(label).x;
    // Between items the cursor is at the next line's start, so this is the panel's right edge.
    const float edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= edge)
        ImGui::SameLine();
}

void DimTextWrapped(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextV(format, args);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    va_end(args);
}

void HelpLine(const char* text)
{
    ImGui::SameLine(0.f, 16.f);
    const bool fits = ImGui::CalcTextSize(text).x <= ImGui::GetContentRegionAvail().x;

    if (fits)
        ImGui::TextColored(kDim, "%s", text);
    else
        ImGui::NewLine();
}

auto ChooseFromList(const char* label,
                    int& chosen,
                    std::span<const char* const> names,
                    std::span<const HelpText> help,
                    const HelpText& listHelp) -> bool
{
    const bool open = ImGui::BeginCombo(label, names[static_cast<size_t>(chosen)]);
    ExplainItem(listHelp);

    if (!open)
        return false;

    bool changed = false;

    for (size_t i = 0; i < names.size(); ++i)
    {
        const bool isChosen = static_cast<int>(i) == chosen;

        if (ImGui::Selectable(names[i], isChosen) && !isChosen)
        {
            chosen = static_cast<int>(i);
            changed = true;
        }

        ExplainItemWithOption(help[i]);
    }

    ImGui::EndCombo();
    return changed;
}

void DrawCheckerboard(ImDrawList* draw, ImVec2 min, ImVec2 max, float square)
{
    const ImU32 colour = ImGui::GetColorU32(CurrentTheme().previewChecker);
    const int rows = static_cast<int>(std::ceil((max.y - min.y) / square));
    const int columns = static_cast<int>(std::ceil((max.x - min.x) / square));

    for (int row = 0; row < rows; ++row)
    {
        for (int column = row % 2; column < columns; column += 2)
        {
            const ImVec2 corner(min.x + static_cast<float>(column) * square,
                                min.y + static_cast<float>(row) * square);
            const ImVec2 opposite(std::min(corner.x + square, max.x),
                                  std::min(corner.y + square, max.y));
            draw->AddRectFilled(corner, opposite, colour);
        }
    }
}

void DrawTableHeaders(std::initializer_list<HelpText> help)
{
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    int column = 0;

    for (const HelpText& header : help)
    {
        ImGui::TableSetColumnIndex(column);
        ImGui::PushID(column);
        ImGui::TableHeader(ImGui::TableGetColumnName(column));
        ImGui::PopID();
        ExplainItemWithOption(header);
        ++column;
    }
}

} // namespace gv::app
