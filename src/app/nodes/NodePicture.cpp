// The picture under a picture node's title: what the node itself outputs, never a later step's.
// Dimmed while its scene doesn't draw it; a preset that has none yet shows the Library's instead.

#include "app/nodes/NodeUi.hpp"

#include "app/Widgets.hpp"
#include "common/FitRect.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

namespace {

constexpr float kBoxAspect = 16.f / 9.f;
constexpr float kRounding = 4.f;
constexpr float kCheckerSize = 8.f; //!< One square of the checkerboard, in canvas units.

struct Box {
    ImVec2 min;
    ImVec2 max;
};

/// The largest box of `aspect` inside `box`, centred: the whole canvas shows, whatever its shape.
auto FitInside(const Box& box, float aspect) -> Box
{
    constexpr float kUnit = 1000.f; // FitRect's shapes are whole numbers
    const Rect fitted =
        FitRect(static_cast<int>(std::lround(aspect * kUnit)), static_cast<int>(kUnit),
                static_cast<int>(box.max.x - box.min.x), static_cast<int>(box.max.y - box.min.y));
    const ImVec2 min(box.min.x + static_cast<float>(fitted.x),
                     box.min.y + static_cast<float>(fitted.y));
    return {min, ImVec2(min.x + static_cast<float>(fitted.width),
                        min.y + static_cast<float>(fitted.height))};
}

/// A quiet checkerboard, which shows through a picture's transparent parts.
void DrawCheckerboard(ImDrawList* draw, const Box& box)
{
    const ImU32 colour = ImGui::GetColorU32(CurrentTheme().previewChecker);
    const int rows = static_cast<int>(std::ceil((box.max.y - box.min.y) / kCheckerSize));
    const int columns = static_cast<int>(std::ceil((box.max.x - box.min.x) / kCheckerSize));

    for (int row = 0; row < rows; ++row)
    {
        for (int column = row % 2; column < columns; column += 2)
        {
            const ImVec2 min(box.min.x + static_cast<float>(column) * kCheckerSize,
                             box.min.y + static_cast<float>(row) * kCheckerSize);
            const ImVec2 max(std::min(min.x + kCheckerSize, box.max.x),
                             std::min(min.y + kCheckerSize, box.max.y));
            draw->AddRectFilled(min, max, colour);
        }
    }
}

/// The node's own picture; an old one is dimmed.
void DrawOwnPicture(const Box& box, const NodePictureView& picture, ImU32 outline)
{
    const Theme& theme = CurrentTheme();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Box fitted = FitInside(box, picture.aspect);
    const ImU32 tint = picture.drawnNow ? IM_COL32_WHITE : ImGui::GetColorU32(theme.previewOld);

    draw->AddRectFilled(box.min, box.max, ImGui::GetColorU32(theme.thumbnailWell), kRounding);

    if (picture.seeThrough)
        DrawCheckerboard(draw, fitted);

    const auto drawPicture = [&](unsigned int texture, ImU32 colour) {
        draw->AddImageRounded(static_cast<ImTextureID>(texture), fitted.min, fitted.max,
                              ImVec2(0, 1), ImVec2(1, 0), colour, kRounding); // GL is bottom-up
    };

    if (picture.fadingFrom != 0)
    {
        drawPicture(picture.fadingFrom, IM_COL32_WHITE);
        drawPicture(picture.texture, ImGui::GetColorU32(IM_COL32_WHITE, picture.mix));
    }
    else
    {
        drawPicture(picture.texture, tint);
    }

    draw->AddRect(box.min, box.max, outline, kRounding, 0, 2.f);
}

/// Why a node has no picture, not even a preset's from the Library.
auto DescribeNoPicture(bool isPreset, bool hasFile, bool drawnNow) -> const char*
{
    if (isPreset)
        return hasFile ? "no preview" : "no preset";

    return drawnNow ? "..." : "not playing";
}

/// A preset's picture from the Library, on its own, else `placeholder`.
void DrawStandIn(const Box& box,
                 const std::string& presetFile,
                 const char* placeholder,
                 NodeContext& context,
                 ImU32 outline)
{
    const unsigned int tile =
        presetFile.empty() ? 0 : context.Thumbnail(presetFile, box.min, box.max);
    PresetPicture(ImGui::GetWindowDrawList(), box.min, box.max, tile, placeholder, kDim, outline);
}

/// `hasOwn`: it shows the node's own picture. `file`: a preset's.
auto TooltipOf(const NodePictureView& shown, bool hasOwn, const std::string& file, bool onScreen)
    -> std::string
{
    if (onScreen)
        return "On screen now.";

    const bool isOld = hasOwn && !shown.drawnNow;

    if (!isOld)
        return file;

    return "Its picture when it last played." + (file.empty() ? "" : "\n" + file);
}

} // namespace

void DrawNodePicture(const model::Node& node, NodeContext& context)
{
    const std::optional<NodePictureView> picture = context.NodePicture(node);

    if (!picture)
        return;

    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size(context.width, context.width / kBoxAspect);
    ImGui::Dummy(size);

    const Box box{at, ImVec2(at.x + size.x, at.y + size.y)};
    const bool onScreen = context.IsLivePreset(node);
    const Theme& theme = CurrentTheme();
    const ImU32 outline = ImGui::GetColorU32(onScreen ? theme.ok : theme.previewOutline);

    // A preset stepped to another file has no picture of its own until it's drawn with that one.
    const auto libraryPicture = Ui(node.type).libraryPicture;
    const bool isPreset = libraryPicture != nullptr;
    const std::string file = isPreset ? libraryPicture(node).string() : "";
    // A switcher's is drawn by the preset it passes, whose file it has none to compare with.
    const bool isOfThisFile = !isPreset || picture->file == file;
    const bool hasOwn = picture->texture != 0 && isOfThisFile;

    if (hasOwn)
        DrawOwnPicture(box, *picture, outline);
    else
        DrawStandIn(box, file, DescribeNoPicture(isPreset, !file.empty(), picture->drawnNow),
                    context, outline);

    const std::string tooltip = TooltipOf(*picture, hasOwn, file, onScreen);

    if (!tooltip.empty())
        context.Tooltip(tooltip.c_str());
}

} // namespace gv::app
