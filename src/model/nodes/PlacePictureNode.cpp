// The Place picture node: one picture moved, scaled, turned and cropped on the frame, see-through all
// round it. Where its settings put it: model/PicturePlacement; the engine draws it
// (engine/PicturePlacer); its canvas UI is app/nodes/PlacePictureNode.cpp.

#include "model/PictureDrag.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>
#include <type_traits>

namespace gv::model::nodes {

namespace {

using P = PlacePictureParams;

// By PlaceFit and PlaceAlign: in show files, then on the canvas.
constexpr const char* kFitNames[] = {"off", "fill", "fit", "stretch"};
constexpr const char* kAlignXNames[] = {"free", "left", "centre", "right"};
constexpr const char* kAlignYNames[] = {"free", "bottom", "middle", "top"};
constexpr const char* kFitLabels[] = {"Off", "Fill", "Fit", "Stretch"};
constexpr const char* kAlignXLabels[] = {"Free", "Left", "Centre", "Right"};
constexpr const char* kAlignYLabels[] = {"Free", "Bottom", "Middle", "Top"};

template<auto Field>
auto GetPlace(const Node& node, const ParamDef&) -> float
{
    return static_cast<float>(ParamsOf<P>(node).*Field);
}

template<float P::* Field>
void SetPlace(Node& node, const ParamDef&, float value)
{
    ParamsOf<P>(node).*Field = value;
}

/// The option nearest `value`, as a wire can land between two.
template<auto Field>
void SetOption(Node& node, const ParamDef& def, float value)
{
    auto& option = ParamsOf<P>(node).*Field;
    const float nearest = std::round(std::clamp(value, def.low, def.high));
    option = static_cast<std::remove_reference_t<decltype(option)>>(nearest);
}

template<float P::* Field>
constexpr auto Slider(const char* name,
                      const char* label,
                      float low,
                      float high,
                      const char* format,
                      const char* tooltip,
                      const char* undo) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = low,
            .high = high,
            .get = GetPlace<Field>,
            .set = SetPlace<Field>,
            .format = format,
            .tooltip = tooltip,
            .undo = undo};
}

template<auto Field>
constexpr auto Options(const char* name,
                       const char* label,
                       std::span<const char* const> options,
                       const char* tooltip,
                       const char* undo) -> ParamDef
{
    return {.name = name,
            .label = label,
            .high = static_cast<float>(options.size() - 1),
            .get = GetPlace<Field>,
            .set = SetOption<Field>,
            .integer = true,
            .tooltip = tooltip,
            .undo = undo,
            .kind = ParamKind::Choice,
            .options = options};
}

constexpr ParamDef kParams[] = {
    Slider<&P::moveX>(
        "moveX",
        "Left to right",
        -1.0f,
        1.0f,
        "left to right %.3f",
        "Moves it right, or left below 0, in widths of the frame. 0 is the middle; at 0.5 "
        "its middle is on the right edge.",
        "Move Picture"),
    Slider<&P::moveY>(
        "moveY",
        "Bottom to top",
        -1.0f,
        1.0f,
        "bottom to top %.3f",
        "Moves it up, or down below 0, in heights of the frame. 0 is the middle; at 0.5 "
        "its middle is on the top edge.",
        "Move Picture"),
    Options<&P::alignX>("alignX",
                        "Align across",
                        kAlignXLabels,
                        "Puts it against the left or right edge of the frame, or in the centre, "
                        "whatever its size. Left to right then moves it from there.",
                        "Align Picture"),
    Options<&P::alignY>("alignY",
                        "Align up/down",
                        kAlignYLabels,
                        "Puts it against the bottom or top edge of the frame, or in the middle, "
                        "whatever its size. Bottom to top then moves it from there.",
                        "Align Picture"),
    Slider<&P::scale>("scale",
                      "Scale",
                      0.0f,
                      4.0f,
                      "scale %.3f",
                      "How big it is: 1 is its own size, 0.5 half as wide and half as high.",
                      "Scale Picture"),
    Slider<&P::width>("width",
                      "Width",
                      0.0f,
                      4.0f,
                      "width %.3f",
                      "Makes it wider or narrower only; 1 leaves its shape alone.",
                      "Scale Picture"),
    Slider<&P::height>("height",
                       "Height",
                       0.0f,
                       4.0f,
                       "height %.3f",
                       "Makes it taller or shorter only; 1 leaves its shape alone.",
                       "Scale Picture"),
    Slider<&P::angle>("angle",
                      "Turn",
                      -180.0f,
                      180.0f,
                      "turn %.1f°",
                      "Turns it anticlockwise, or clockwise below 0.",
                      "Turn Picture"),
    Slider<&P::pivotX>("pivotX",
                       "Pivot left to right",
                       -0.5f,
                       0.5f,
                       "pivot left to right %.3f",
                       "The point it scales and turns around: -0.5 is its left edge, 0 its middle, "
                       "0.5 its right edge, before any crop.",
                       "Move Pivot"),
    Slider<&P::pivotY>("pivotY",
                       "Pivot bottom to top",
                       -0.5f,
                       0.5f,
                       "pivot bottom to top %.3f",
                       "The point it scales and turns around: -0.5 is its bottom edge, 0 its "
                       "middle, 0.5 its top edge, before any crop.",
                       "Move Pivot"),
    Slider<&P::cropLeft>("cropLeft",
                         "Crop left",
                         0.0f,
                         1.0f,
                         "crop left %.3f",
                         "Cuts this much off its left side, as a share of its width.",
                         "Crop Picture"),
    Slider<&P::cropRight>("cropRight",
                          "Crop right",
                          0.0f,
                          1.0f,
                          "crop right %.3f",
                          "Cuts this much off its right side, as a share of its width.",
                          "Crop Picture"),
    Slider<&P::cropTop>("cropTop",
                        "Crop top",
                        0.0f,
                        1.0f,
                        "crop top %.3f",
                        "Cuts this much off its top, as a share of its height.",
                        "Crop Picture"),
    Slider<&P::cropBottom>("cropBottom",
                           "Crop bottom",
                           0.0f,
                           1.0f,
                           "crop bottom %.3f",
                           "Cuts this much off its bottom, as a share of its height.",
                           "Crop Picture"),
    Options<&P::fit>("fit",
                     "Fit",
                     kFitLabels,
                     "What's left after the crop: Off leaves it where it was. Fill covers the "
                     "frame, Fit shows all of it, Stretch pulls it to the frame's shape. Scale "
                     "starts from there.",
                     "Change Picture Fit"),
};

void CheckPlace(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<P>(node);
    CheckParamRanges(kParams, node, errors);

    const bool knownFit = params.fit >= PlaceFit::Off && params.fit <= PlaceFit::Stretch;
    const auto isKnown = [](PlaceAlign align) {
        return align >= PlaceAlign::Free && align <= PlaceAlign::High;
    };

    if (!knownFit)
        errors.push_back({node.id, Label(node) + ": it has a fit Zebra doesn't know."});

    if (!isKnown(params.alignX) || !isKnown(params.alignY))
        errors.push_back({node.id, Label(node) + ": it's lined up in a way Zebra doesn't know."});
}

/// The names of a Choice's options in show files.
struct OptionNames {
    std::string_view param;
    std::span<const char* const> names;
};

constexpr OptionNames kOptionNames[] = {{"fit", kFitNames},
                                        {"alignX", kAlignXNames},
                                        {"alignY", kAlignYNames}};

auto NamesOf(const ParamDef& def) -> std::span<const char* const>
{
    return std::ranges::find(kOptionNames, std::string_view(def.name), &OptionNames::param)->names;
}

void WritePlace(const Node& node, nlohmann::json& object)
{
    for (const ParamDef& def : kParams)
    {
        const float value = def.get(node, def);

        if (def.kind == ParamKind::Choice)
            object[def.name] = NamesOf(def)[static_cast<size_t>(value)];
        else
            object[def.name] = value;
    }
}

void ReadOption(const nlohmann::json& object,
                Node& node,
                const ParamDef& def,
                const std::string& path,
                std::vector<Issue>& issues)
{
    const auto names = NamesOf(def);
    std::string name = names[static_cast<size_t>(def.get(node, def))];
    ReadField(object, def.name, name, path, issues);
    const auto found = std::ranges::find(names, name);

    if (found == names.end())
    {
        issues.push_back(JsonError(path + "/" + def.name, "unknown option \"" + name + "\""));
        return;
    }

    def.set(node, def, static_cast<float>(found - names.begin()));
}

void ReadPlace(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    for (const ParamDef& def : kParams)
    {
        if (def.kind == ParamKind::Choice)
        {
            ReadOption(object, node, def, path, issues);
            continue;
        }

        float value = def.get(node, def);
        ReadField(object, def.name, value, path, issues);
        def.set(node, def, value);
    }
}

constexpr DragPart kDragParts[] = {DragPart::Inside,   DragPart::BottomLeft, DragPart::BottomRight,
                                   DragPart::TopRight, DragPart::TopLeft,    DragPart::Left,
                                   DragPart::Right,    DragPart::Bottom,     DragPart::Top,
                                   DragPart::Turn,     DragPart::Pivot};

auto ParamDraggedBy(DragPart part) -> const char*
{
    switch (part)
    {
        case DragPart::Inside:
            return "moveX";
        case DragPart::BottomLeft:
        case DragPart::BottomRight:
        case DragPart::TopRight:
        case DragPart::TopLeft:
            return "scale";
        case DragPart::Left:
            return "cropLeft";
        case DragPart::Right:
            return "cropRight";
        case DragPart::Bottom:
            return "cropBottom";
        case DragPart::Top:
            return "cropTop";
        case DragPart::Turn:
            return "angle";
        case DragPart::Pivot:
            return "pivotX";
    }

    return "";
}

constexpr OnFrameDef kOnFrame{
    .place = [](const Node& node,
                float frameHeight) { return PlacePicture(ParamsOf<P>(node), frameHeight); },
    .drag =
        [](Node& node, const PictureDrag& drag, const SnapLines& lines, float frameHeight) {
            return DragPicture(ParamsOf<P>(node), drag, lines, frameHeight);
        },
    .parts = kDragParts,
    .param = ParamDraggedBy,
};

} // namespace

constexpr const char* kInputHelp[] = {
    "The picture to place: a video, an image, a preset or any other. What's see-through stays "
    "see-through.",
};

constexpr NodeHelp kHelp{
    .what = "Moves, resizes, turns or crops a picture, and leaves the rest of the frame see- "
            "through.",
    .next = "Wire it into a Blend's B, with Mode On top and Amount 1.",
    .inputs = kInputHelp,
    .outputs = kPictureOutputHelp,
};

/// One Picture input, and the same picture placed on the frame.
auto PlacePictureDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::PlacePicture;
    def.jsonName = "placePicture";
    def.idPrefix = "place";
    def.displayName = "Place picture";
    def.help = kHelp;
    def.defaults = PlacePictureParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Picture; };
    def.params = kParams;
    def.checkParams = CheckPlace;
    def.write = WritePlace;
    def.read = ReadPlace;
    def.onFrame = &kOnFrame;
    return def;
}

} // namespace gv::model::nodes
