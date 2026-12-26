// The Library pane's grid of tiles: a live thumbnail (a hovered video plays), type badge, name, notes and star per
// item, and which thumbnails to prepare (on screen first, then a row either side). The list view is ShellLibrary.cpp.

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <utility>

namespace gv::app {

/// The grid's measurements, from the thumbnail's aspect and the style.
struct Shell::LibraryTileSize
{
    float imageWidth{176.f};
    float imageHeight{0.f};
    float lineHeight{0.f};
    float cellWidth{0.f};  //!< A tile plus the gap after it.
    float cellHeight{0.f}; //!< The image, two lines of text and the gap below.
    float spacingX{0.f};
    float spacingY{0.f};
};

namespace {

auto MeasureLibraryTile() -> Shell::LibraryTileSize
{
    const ImGuiStyle& style = ImGui::GetStyle();
    Shell::LibraryTileSize size;
    size.imageHeight = size.imageWidth * thumbnails::ThumbnailService::kHeight / thumbnails::ThumbnailService::kWidth;
    size.lineHeight = ImGui::GetTextLineHeight();
    size.cellWidth = size.imageWidth + style.ItemSpacing.x;
    size.cellHeight = size.imageHeight + size.lineHeight * 2.f + 10.f + style.ItemSpacing.y;
    size.spacingX = style.ItemSpacing.x;
    size.spacingY = style.ItemSpacing.y;
    return size;
}

/// Asks for `item`'s thumbnail, if its type has one; the tile hovered last frame plays if it's a video.
void RequestTileThumbnail(const library::MediaItem& item, const std::string& hoveredTile, std::vector<thumbnails::Request>& into)
{
    const std::string version = std::to_string(item.modified) + ":" + std::to_string(item.size);
    if (auto wanted = thumbnails::TileRequest(item.id, item.type, version, item.missing, item.id == hoveredTile))
        into.push_back(std::move(*wanted));
}

/// The image (or a placeholder), outlined when selected or hovered, with the type's badge in the top-right corner.
/// Returns true if the thumbnail starts dark.
auto DrawTilePicture(const ShellState& state, const library::MediaItem& item, ImVec2 imageMin, ImVec2 imageMax, bool selected, bool hovered) -> bool
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto preview = thumbnails::PreviewFor(item.type);
    const auto tile = preview ? state.thumbnails->Get(item.id) : std::nullopt;
    const auto tileState = tile ? tile->state : thumbnails::TileState::Loading;
    const bool broken = tileState == thumbnails::TileState::Broken;
    PresetPicture(draw, imageMin, imageMax, tile ? tile->texture : 0, preview ? thumbnails::Placeholder(*preview, tileState) : item.name.c_str(), broken ? kRed : kDim,
                  selected || hovered ? ImGui::GetColorU32(selected ? kAccent : CurrentTheme().thumbnailHover) : 0);
    TypeBadge(draw, ImVec2(imageMax.x - ImGui::CalcTextSize(item.type.c_str()).x - 13.f, imageMin.y + 5.f), item.type);
    return tile && tile->state == thumbnails::TileState::Dark;
}

/// Name and second line (notes, else the type's facts), clipped to the tile.
void DrawTileCaption(const library::MediaItem& item, ImVec2 origin, ImVec2 imageMax, const Shell::LibraryTileSize& size, const std::string& notes, bool dark)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec4 clip(origin.x, origin.y, origin.x + size.imageWidth, origin.y + size.cellHeight);
    draw->AddText(nullptr, 0.f, ImVec2(origin.x + 2.f, imageMax.y + 4.f), ImGui::GetColorU32(ImGuiCol_Text), item.name.c_str(), nullptr, 0.f, &clip);
    const std::string second = !notes.empty() ? notes : (dark ? "starts dark" : library::ItemFacts(item));
    draw->AddText(nullptr, 0.f, ImVec2(origin.x + 2.f, imageMax.y + 4.f + size.lineHeight), ImGui::GetColorU32(!notes.empty() ? kAmber : kDim), second.c_str(), nullptr,
                  0.f, &clip);
}

/// Favourite star over the image's top-left corner: always when starred, else while the tile is hovered.
void DrawTileStar(const ShellState& state, AppActions& actions, const library::MediaItem& item, ImVec2 imageMin, ImVec2 imageMax, bool hovered)
{
    const bool favourite = state.favourites != nullptr && state.favourites->Contains(item.id);
    if (!favourite && !hovered && !ImGui::IsMouseHoveringRect(imageMin, imageMax))
        return;
    ImGui::SetCursorScreenPos(ImVec2(imageMin.x + 5.f, imageMin.y + 5.f));
    if (StarButton("##fav", favourite))
        actions.ToggleFavourite(item.id);

    ExplainItem(help::kStar);
}

void ShowTileTooltip(const library::MediaItem& item, const std::string& details)
{
    ShowTip("%s\n%s%s%s\n%s%s%s", item.name.c_str(),
            item.author.empty() ? "" : (item.author + "  ·  ").c_str(), item.category.c_str(),
            item.subcategory.empty() ? "" : (" / " + item.subcategory).c_str(), details.c_str(),
            details.empty() ? "" : "\n", ItemHint(item));
}

/// Prepares the thumbnails one row above and below what's on screen.
void RequestNeighbourRows(const std::vector<const library::MediaItem*>& results, int firstRow, int lastRow, int rows, int columns, const std::string& hoveredTile,
                          std::vector<thumbnails::Request>& prefetch)
{
    const int count = static_cast<int>(results.size());
    for (int row : {firstRow - 1, lastRow + 1})
    {
        for (int column = 0; row >= 0 && row < rows && column < columns; ++column)
        {
            const int index = row * columns + column;
            if (index < count)
                RequestTileThumbnail(*results[static_cast<size_t>(index)], hoveredTile, prefetch);
        }
    }
}

} // namespace

void Shell::HoverNextTourTile(const LibraryTileSize& size, int columns)
{
    const int tour =
        thumbnails::TourTileIndex(ImGui::GetTime(), static_cast<int>(m_results.size()));
    m_tourTile = m_results[static_cast<size_t>(tour)]->id;

    const float rowTop = static_cast<float>(tour / columns) * size.cellHeight;
    ImGui::SetScrollY(rowTop);
}

void Shell::DrawLibraryGrid(ShellState& state, AppActions& actions)
{
    const LibraryTileSize size = MeasureLibraryTile();
    const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + size.spacingX) / size.cellWidth));
    const int count = static_cast<int>(m_results.size());
    const int rows = (count + columns - 1) / columns;

    std::vector<thumbnails::Request> visible;
    std::vector<thumbnails::Request> prefetch;
    const std::string hoveredTile = std::exchange(m_hoveredTile, {});
    if (state.hoverLibraryTiles)
        HoverNextTourTile(size, columns);
    ImGuiListClipper clipper;
    clipper.Begin(rows, size.cellHeight);
    int firstRow = rows;
    int lastRow = -1;
    while (clipper.Step())
    {
        firstRow = std::min(firstRow, clipper.DisplayStart);
        lastRow = std::max(lastRow, clipper.DisplayEnd - 1);
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
        {
            for (int column = 0; column < columns && row * columns + column < count; ++column)
            {
                const auto& item = *m_results[static_cast<size_t>(row * columns + column)];
                RequestTileThumbnail(item, hoveredTile, visible);
                if (column > 0)
                    ImGui::SameLine(0, size.spacingX);
                DrawLibraryTile(state, actions, item, size);
            }
        }
    }
    clipper.End();
    RequestNeighbourRows(m_results, firstRow, lastRow, rows, columns, hoveredTile, prefetch);
    m_gridVisible = std::move(visible);
    m_gridPrefetch = std::move(prefetch);
}

void Shell::DrawLibraryTile(ShellState& state, AppActions& actions, const library::MediaItem& item, const LibraryTileSize& size)
{
    ImGui::PushID(item.id.c_str());
    ImGui::BeginGroup(); // the tile plus its overlaid star count as one item in the grid layout
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::SetNextItemAllowOverlap();
    const bool clicked = ImGui::InvisibleButton("##tile", ImVec2(size.imageWidth, size.cellHeight - size.spacingY));
    const bool hovered = ImGui::IsItemHovered() || item.id == m_tourTile;
    if (clicked)
    {
        ClickLibraryItem(state, actions, item);
    }
    MediaDragSource(item.type, item.id, item.name);
    DrawLibraryItemMenu(state, actions, item);
    std::string details;
    const std::string notes = PresetNotes(item, state.availableTextures, &details);

    const ImVec2 imageMax(origin.x + size.imageWidth, origin.y + size.imageHeight);
    if (hovered)
        m_hoveredTile = item.id;
    const bool dark = DrawTilePicture(state, item, origin, imageMax, m_selectedItem == item.id, hovered);
    DrawTileCaption(item, origin, imageMax, size, notes, dark);
    DrawTileStar(state, actions, item, origin, imageMax, hovered);
    ImGui::EndGroup();

    if (hovered && !ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        ShowTileTooltip(item, details);
    ImGui::PopID();
}

} // namespace gv::app
