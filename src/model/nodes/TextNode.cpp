// The Text node: lines of text as a picture, transparent where there's no ink, one Picture output.
// The engine draws the letters (engine/TextFont, TextMask, TextPicture); its canvas UI is
// app/nodes/TextNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kAlignNames[] = {"left", "centre", "right"}; // by TextAlign, in show files

template<float TextParams::* Field>
auto GetText(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<TextParams>(node).*Field;
}

template<float TextParams::* Field>
void SetText(Node& node, const ParamDef&, float value)
{
    ParamsOf<TextParams>(node).*Field = value;
}

constexpr ParamDef kParams[] = {
    {.name = "size",
     .label = "Size",
     .high = 0.5f,
     .get = GetText<&TextParams::size>,
     .set = SetText<&TextParams::size>,
     .format = "size %.3f",
     .tooltip = "How big the letters are, as a share of the picture's width.",
     .undo = "Change Text Size"},
    {.name = "anchorX",
     .label = "Left to right",
     .get = GetText<&TextParams::anchorX>,
     .set = SetText<&TextParams::anchorX>,
     .format = "left to right %.2f",
     .tooltip = "Where the text is: 0 at the left edge, 1 at the right.",
     .undo = "Move Text"},
    {.name = "anchorY",
     .label = "Bottom to top",
     .get = GetText<&TextParams::anchorY>,
     .set = SetText<&TextParams::anchorY>,
     .format = "bottom to top %.2f",
     .tooltip = "Where the text is: 0 at the bottom edge, 1 at the top.",
     .undo = "Move Text"},
    {.name = "marginX",
     .label = "Side margin",
     .high = 0.5f,
     .get = GetText<&TextParams::marginX>,
     .set = SetText<&TextParams::marginX>,
     .format = "side margin %.3f",
     .tooltip = "The space kept clear at the sides, as a share of the picture's width.",
     .undo = "Change Text Margin"},
    {.name = "marginY",
     .label = "Top/bottom margin",
     .high = 0.5f,
     .get = GetText<&TextParams::marginY>,
     .set = SetText<&TextParams::marginY>,
     .format = "top/bottom margin %.3f",
     .tooltip = "The space kept clear above and below, as a share of the picture's width.",
     .undo = "Change Text Margin"},
    {.name = "lineSpacing",
     .label = "Line spacing",
     .low = 0.5f,
     .high = 3.0f,
     .get = GetText<&TextParams::lineSpacing>,
     .set = SetText<&TextParams::lineSpacing>,
     .format = "line spacing %.2f",
     .tooltip = "How far apart the lines are: 1 is the letters' own size.",
     .undo = "Change Line Spacing"},
    {.name = "red",
     .label = "Red",
     .get = GetText<&TextParams::red>,
     .set = SetText<&TextParams::red>,
     .format = "red %.2f",
     .tooltip = "How much red is in its colour.",
     .undo = "Change Text Colour"},
    {.name = "green",
     .label = "Green",
     .get = GetText<&TextParams::green>,
     .set = SetText<&TextParams::green>,
     .format = "green %.2f",
     .tooltip = "How much green is in its colour.",
     .undo = "Change Text Colour"},
    {.name = "blue",
     .label = "Blue",
     .get = GetText<&TextParams::blue>,
     .set = SetText<&TextParams::blue>,
     .format = "blue %.2f",
     .tooltip = "How much blue is in its colour.",
     .undo = "Change Text Colour"},
};

void CheckText(const Node& node, std::vector<GraphError>& errors)
{
    CheckParamRanges(kParams, node, errors);

    const TextAlign align = ParamsOf<TextParams>(node).align;

    if (align < TextAlign::Left || align > TextAlign::Right)
        errors.push_back({node.id, Label(node) + ": its lines go left, centre or right."});
}

void WriteText(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<TextParams>(node);
    object["text"] = params.text;

    if (!params.font.empty())
        object["font"] = params.font.string();

    object["align"] = kAlignNames[static_cast<size_t>(params.align)];
    WriteParams(kParams, node, object);
}

void ReadAlign(const nlohmann::json& object,
               TextAlign& align,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kAlignNames[static_cast<size_t>(align)];
    ReadField(object, "align", name, path, issues);
    const auto* found = std::ranges::find(kAlignNames, name);

    if (found == std::end(kAlignNames))
    {
        issues.push_back(JsonError(path + "/align", "unknown alignment \"" + name +
                                                        "\" (expected left, centre or right)"));
        return;
    }

    align = static_cast<TextAlign>(found - std::begin(kAlignNames));
}

void ReadText(const nlohmann::json& object,
              Node& node,
              const std::string& path,
              std::vector<Issue>& issues)
{
    auto& params = ParamsOf<TextParams>(node);
    std::string font;

    ReadField(object, "text", params.text, path, issues);
    ReadField(object, "font", font, path, issues);
    params.font = font;
    ReadAlign(object, params.align, path, issues);
    ReadParams(kParams, object, node, path, issues);
}

constexpr ColourDef kColours[] = {
    {.tooltip = "The colour of the letters."},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Shows words as a picture, see-through around the letters.",
    .next = "To put it over a picture, use a preset's On top, or a Blend's B with Mode On top and "
            "Amount 1.",
    .outputs = kPictureOutputHelp,
};

/// Lines of text in a font and a colour, placed on the frame: one Picture output.
auto TextDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Text;
    def.jsonName = "text";
    def.idPrefix = "text";
    def.displayName = "Text";
    def.help = kHelp;
    def.defaults = TextParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.params = kParams;
    def.colours = kColours;
    def.checkParams = CheckText;
    def.write = WriteText;
    def.read = ReadText;
    return def;
}

} // namespace gv::model::nodes
