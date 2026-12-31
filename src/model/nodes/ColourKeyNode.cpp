// The Colour key node: an effect that makes a range of colours transparent (or, inverted, keeps
// only that range), picked by hue, saturation and brightness, the way Luma gate cuts by
// brightness alone. Its canvas UI: app/nodes/ColourKeyNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float ColourKeyParams::* Field>
auto GetKey(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<ColourKeyParams>(node).*Field;
}

template<float ColourKeyParams::* Field>
void SetKey(Node& node, const ParamDef&, float value)
{
    ParamsOf<ColourKeyParams>(node).*Field = value;
}

auto GetInvert(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<ColourKeyParams>(node).invert ? 1.0f : 0.0f;
}

void SetInvert(Node& node, const ParamDef&, float value)
{
    ParamsOf<ColourKeyParams>(node).invert = value >= 0.5f;
}

/// A 0..1 slider for one of the key's settings.
template<float ColourKeyParams::* Field>
constexpr auto KeySlider(const char* name,
                         const char* label,
                         const char* format,
                         const char* tooltip,
                         const char* undo) -> ParamDef
{
    return {.name = name,
            .label = label,
            .get = GetKey<Field>,
            .set = SetKey<Field>,
            .format = format,
            .tooltip = tooltip,
            .undo = undo};
}

constexpr ParamDef kParams[] = {
    KeySlider<&ColourKeyParams::hue>("hue",
                                     "Hue",
                                     "hue %.2f",
                                     "The colour to cut out. 0 is red, 0.33 green, 0.67 blue, "
                                     "and 1 is red again.",
                                     "Change Key Hue"),
    KeySlider<&ColourKeyParams::hueWidth>(
        "hueWidth",
        "Hue width",
        "hue width %.2f",
        "How many of the colours beside it count too. Higher takes in more.",
        "Change Key Hue Width"),
    KeySlider<&ColourKeyParams::saturationMin>(
        "saturationMin",
        "Saturation min",
        "saturation from %.2f",
        "Parts greyer than this don't count as the colour. Keep it above 0 so greys and whites "
        "don't.",
        "Change Key Saturation"),
    KeySlider<&ColourKeyParams::saturationMax>("saturationMax",
                                               "Saturation max",
                                               "saturation to %.2f",
                                               "Parts more colourful than this don't "
                                               "count as the colour.",
                                               "Change Key Saturation"),
    KeySlider<&ColourKeyParams::brightnessMin>(
        "brightnessMin",
        "Brightness min",
        "brightness from %.2f",
        "Parts darker than this don't count, because in deep shadow all colours look alike.",
        "Change Key Brightness"),
    KeySlider<&ColourKeyParams::brightnessMax>("brightnessMax",
                                               "Brightness max",
                                               "brightness to %.2f",
                                               "Parts brighter than this don't count as "
                                               "the colour.",
                                               "Change Key Brightness"),
    KeySlider<&ColourKeyParams::softness>(
        "softness",
        "Softness",
        "softness %.2f",
        "How soft the edges of the cut are. 0 is a hard edge.",
        "Change Key Softness"),
    {.name = "invert",
     .label = "Invert",
     .get = GetInvert,
     .set = SetInvert,
     .format = "invert %.0f",
     .integer = true,
     .tooltip = "Keeps only the colour you chose, and cuts everything else.",
     .undo = "Invert Colour Key",
     .kind = ParamKind::Checkbox,
     .undoOff = "Uninvert Colour Key"},
};

void WriteColourKey(const Node& node, nlohmann::json& object)
{
    const auto& key = ParamsOf<ColourKeyParams>(node);
    object["hue"] = key.hue;
    object["hueWidth"] = key.hueWidth;
    object["saturationMin"] = key.saturationMin;
    object["saturationMax"] = key.saturationMax;
    object["brightnessMin"] = key.brightnessMin;
    object["brightnessMax"] = key.brightnessMax;
    object["softness"] = key.softness;
    object["invert"] = key.invert;
}

void ReadColourKey(const nlohmann::json& object,
                   Node& node,
                   const std::string& path,
                   std::vector<Issue>& issues)
{
    auto& key = ParamsOf<ColourKeyParams>(node);
    ReadField(object, "hue", key.hue, path, issues);
    ReadField(object, "hueWidth", key.hueWidth, path, issues);
    ReadField(object, "saturationMin", key.saturationMin, path, issues);
    ReadField(object, "saturationMax", key.saturationMax, path, issues);
    ReadField(object, "brightnessMin", key.brightnessMin, path, issues);
    ReadField(object, "brightnessMax", key.brightnessMax, path, issues);
    ReadField(object, "softness", key.softness, path, issues);
    ReadField(object, "invert", key.invert, path, issues);
}

/// param = (hue, hue width, softness, unused), more = (saturation min, max, brightness min, max).
auto PassOfColourKey(const Node& node) -> EffectPass
{
    const auto& key = ParamsOf<ColourKeyParams>(node);
    const std::array<float, 6> more = {key.softness,      0.0f,
                                       key.saturationMin, key.saturationMax,
                                       key.brightnessMin, key.brightnessMax};
    return EffectPass{NodeType::ColourKey, key.hue, key.hueWidth, key.invert, more};
}

constexpr ColourDef kColours[] = {
    {.tooltip = "The colour to cut out. Only its hue counts: how strong and how light it must be "
                "are the settings under it.",
     .hue = "hue"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Cuts one colour out of a picture, like filming in front of a green screen.",
    .next = "To put it over another picture, use a Blend's B, with Mode On top and Amount 1.",
    .inputs = kEffectInputHelp,
    .outputs = kEffectOutputHelp,
};

auto ColourKeyDef() -> NodeDef
{
    NodeDef def =
        EffectBase(NodeType::ColourKey, "colourKey", "key", "Colour key", ColourKeyParams{});
    def.help = kHelp;
    def.params = kParams;
    def.colours = kColours;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.write = WriteColourKey;
    def.read = ReadColourKey;
    def.pass = PassOfColourKey;
    // The pixel's hue, saturation and brightness (the branchless RGB-to-HSV of Sam Hocevar), each
    // tested against its range; the hue's distance wraps around the wheel. Softness fades the key
    // out past each edge, so a range that reaches 0 or 1 keys its end fully. Like Luma gate, only
    // alpha changes: keyed pixels are cut, or with Invert all the others are.
    def.shader = R"GLSL(
            color = clamp(color, 0.0, 1.0);
            vec4 k = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
            vec4 p = mix(vec4(color.bg, k.wz), vec4(color.gb, k.xy), step(color.b, color.g));
            vec4 q = mix(vec4(p.xyw, color.r), vec4(color.r, p.yzx), step(p.x, color.r));
            float chroma = q.x - min(q.w, q.y);
            float hue = abs(q.z + (q.w - q.y) / (6.0 * chroma + 1e-10));
            float hueGap = min(abs(hue - param.x), 1.0 - abs(hue - param.x));
            vec3 value = vec3(hueGap, chroma / (q.x + 1e-10), q.x);
            vec3 low = vec3(-1.0, more.x, more.z);
            vec3 high = vec3(param.y * 0.5, more.y, more.w);
            float edge = param.z;
            vec3 inside = edge > 0.0
                ? smoothstep(low - edge, low, value) * (1.0 - smoothstep(high, high + edge, value))
                : step(low, value) * step(value, high);
            float keyed = inside.x * inside.y * inside.z;
            alpha *= flag ? keyed : 1.0 - keyed;)GLSL";
    return def;
}

} // namespace gv::model::nodes
