// theme.json: which key is which Theme field, reading each key on its own (a bad one keeps its
// default and says why), and writing every key back, one per line.

#include "app/ThemeJson.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <optional>

namespace gv::app {

namespace {

using nlohmann::json;

/// A theme.json key and the Theme field it sets.
template<typename Value>
struct Key {
    const char* name;
    Value Theme::* member;
};

using ColourKey = Key<ImVec4>;
using PairKey = Key<ImVec2>;
using SizeKey = Key<float>;

// The order the file and the user docs list them in.
const ColourKey kColourKeys[] = {
    // Surfaces and text
    {"background", &Theme::background},
    {"panel", &Theme::panel},
    {"raised", &Theme::raised},
    {"hover", &Theme::hover},
    {"pressed", &Theme::pressed},
    {"popup", &Theme::popup},
    {"border", &Theme::border},
    {"separator", &Theme::separator},
    {"tableRowAlt", &Theme::tableRowAlt},
    {"text", &Theme::text},
    {"dimText", &Theme::dimText},
    // Accent and selection
    {"accent", &Theme::accent},
    {"accentActive", &Theme::accentActive},
    {"selection", &Theme::selection},
    {"selectionHover", &Theme::selectionHover},
    {"selectionActive", &Theme::selectionActive},
    // States
    {"ok", &Theme::ok},
    {"warning", &Theme::warning},
    {"error", &Theme::error},
    {"ready", &Theme::ready},
    {"idle", &Theme::idle},
    {"liveRow", &Theme::liveRow},
    {"errorPopup", &Theme::errorPopup},
    {"badgeBackground", &Theme::badgeBackground},
    // Pictures and lists
    {"thumbnailWell", &Theme::thumbnailWell},
    {"thumbnailHover", &Theme::thumbnailHover},
    {"previewOutline", &Theme::previewOutline},
    {"previewChecker", &Theme::previewChecker},
    {"previewOld", &Theme::previewOld},
    {"listScrollTrack", &Theme::listScrollTrack},
    {"listScrollThumb", &Theme::listScrollThumb},
    {"starOff", &Theme::starOff},
    {"starHover", &Theme::starHover},
    {"plotMarker", &Theme::plotMarker},
    {"plotFill", &Theme::plotFill},
    {"plotGuide", &Theme::plotGuide},
    // The node canvas
    {"canvasBackground", &Theme::canvasBackground},
    {"letterbox", &Theme::letterbox},
    {"pictureDim", &Theme::pictureDim},
    {"grid", &Theme::grid},
    {"nodeBackground", &Theme::nodeBackground},
    {"nodeBorder", &Theme::nodeBorder},
    {"wireEdge", &Theme::wireEdge},
    {"wireDragged", &Theme::wireDragged},
    {"placedOutline", &Theme::placedOutline},
    {"placedNow", &Theme::placedNow},
    {"placedHover", &Theme::placedHover},
    {"handle", &Theme::handle},
    {"handleEdge", &Theme::handleEdge},
    {"snapLine", &Theme::snapLine},
    // Wires and pins
    {"wirePicture", &Theme::wirePicture},
    {"wireNumber", &Theme::wireNumber},
    {"wireAudio", &Theme::wireAudio},
    {"wire3D", &Theme::wire3D},
    {"wireField", &Theme::wireField},
    {"wireBroken", &Theme::wireBroken},
    // Node title bars
    {"nodeTitle", &Theme::nodeTitle},
    {"nodeTitleNumber", &Theme::nodeTitleNumber},
    {"nodeTitleAudio", &Theme::nodeTitleAudio},
    {"nodeTitleVideo", &Theme::nodeTitleVideo},
    {"nodeTitleOutput", &Theme::nodeTitleOutput},
    {"nodeTitleShader", &Theme::nodeTitleShader},
    {"nodeTitlePreset", &Theme::nodeTitlePreset},
    {"nodeTitleSwitcher", &Theme::nodeTitleSwitcher},
    {"nodeTitle3D", &Theme::nodeTitle3D},
    {"nodeTitleField", &Theme::nodeTitleField},
    // The mini-map
    {"miniMapBackground", &Theme::miniMapBackground},
    {"miniMapNode", &Theme::miniMapNode},
    {"miniMapView", &Theme::miniMapView},
    {"miniMapViewBorder", &Theme::miniMapViewBorder},
    {"miniMapBorder", &Theme::miniMapBorder}};

const PairKey kPairKeys[] = {{"windowPadding", &Theme::windowPadding},
                             {"framePadding", &Theme::framePadding},
                             {"itemSpacing", &Theme::itemSpacing},
                             {"itemInnerSpacing", &Theme::itemInnerSpacing},
                             {"cellPadding", &Theme::cellPadding}};

const SizeKey kSizeKeys[] = {{"scrollbarSize", &Theme::scrollbarSize},
                             {"grabMinSize", &Theme::grabMinSize},
                             {"windowRounding", &Theme::windowRounding},
                             {"childRounding", &Theme::childRounding},
                             {"frameRounding", &Theme::frameRounding},
                             {"popupRounding", &Theme::popupRounding},
                             {"scrollbarRounding", &Theme::scrollbarRounding},
                             {"grabRounding", &Theme::grabRounding},
                             {"tabRounding", &Theme::tabRounding},
                             {"windowBorderSize", &Theme::windowBorderSize},
                             {"frameBorderSize", &Theme::frameBorderSize},
                             {"tabBarBorderSize", &Theme::tabBarBorderSize},
                             {"dockingSeparatorSize", &Theme::dockingSeparatorSize},
                             {"nodeRounding", &Theme::nodeRounding},
                             {"nodeBorderWidth", &Theme::nodeBorderWidth},
                             {"nodeBorderWidthHovered", &Theme::nodeBorderWidthHovered},
                             {"nodeBorderWidthSelected", &Theme::nodeBorderWidthSelected},
                             {"pinRounding", &Theme::pinRounding},
                             {"pictureRounding", &Theme::pictureRounding}};

const std::string kSections[] = {"colours", "imguiColours", "font", "sizes"};
constexpr float kLargestSize = 100.f; //!< No spacing, rounding or border is bigger.
constexpr const char* kColourHelp =
    "expected [red, green, blue] or [red, green, blue, alpha] from 0 to 1, or \"#rrggbb\" or "
    "\"#rrggbbaa\"";

/// The key of `keys` called `name`, or null.
template<typename Key, size_t Count>
auto FindKey(const Key (&keys)[Count], const std::string& name) -> const Key*
{
    for (const Key& key : keys)
    {
        if (name == key.name)
            return &key;
    }
    return nullptr;
}

/// `value` as a number from `low` to `high`, or nothing.
auto ReadNumber(const json& value, float low, float high) -> std::optional<float>
{
    const bool inRange =
        value.is_number() && value.get<double>() >= low && value.get<double>() <= high;
    if (!inRange)
        return std::nullopt;

    return value.get<float>();
}

/// `value` as `count` numbers from `low` to `high` (the rest are 0, 0, 0, 1), or nothing.
auto ReadNumbers(const json& value, size_t count, float low, float high)
    -> std::optional<std::array<float, 4>>
{
    if (!value.is_array() || value.size() != count)
        return std::nullopt;

    std::array<float, 4> numbers{0, 0, 0, 1};
    for (size_t i = 0; i < count; ++i)
    {
        const auto number = ReadNumber(value[i], low, high);
        if (!number)
            return std::nullopt;

        numbers[i] = *number;
    }
    return numbers;
}

/// "#rrggbb" or "#rrggbbaa" as a colour, or nothing.
auto ReadHexColour(const std::string& text) -> std::optional<ImVec4>
{
    const bool hexLength = text.size() == 7 || text.size() == 9;
    if (!hexLength || text[0] != '#')
        return std::nullopt;

    unsigned int channels[4]{0, 0, 0, 255};
    for (size_t i = 0; i * 2 + 1 < text.size(); ++i)
    {
        const std::string pair = text.substr(1 + i * 2, 2);
        if (pair.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            return std::nullopt;

        channels[i] = static_cast<unsigned int>(std::stoul(pair, nullptr, 16));
    }

    const auto channel = [&](int i) { return static_cast<int>(channels[i]); };
    return Rgba255(channel(0), channel(1), channel(2), channel(3));
}

/// `value` as a colour: three or four numbers from 0 to 1, or a hex string; or nothing.
auto ReadColour(const json& value) -> std::optional<ImVec4>
{
    if (value.is_string())
        return ReadHexColour(value.get<std::string>());

    const size_t count = value.is_array() && value.size() == 3 ? 3 : 4;
    const auto numbers = ReadNumbers(value, count, 0.f, 1.f);
    if (!numbers)
        return std::nullopt;

    return ImVec4((*numbers)[0], (*numbers)[1], (*numbers)[2], (*numbers)[3]);
}

/// Reads one key's value into the theme; returns what's wrong with it, or "".
using KeyReader = std::function<std::string(const std::string& key, const json& value)>;

/// Runs `readKey` over each key of `root[section]`, adding "section.key: problem" lines.
void ReadSection(const json& root,
                 const char* section,
                 const KeyReader& readKey,
                 std::vector<std::string>& problems)
{
    if (!root.contains(section))
        return;

    const json& keys = root[section];
    if (!keys.is_object())
    {
        problems.push_back(std::string(section) + ": expected { \"key\": value, ... }");
        return;
    }

    for (const auto& [key, value] : keys.items())
    {
        const std::string problem = readKey(key, value);
        if (!problem.empty())
            problems.push_back(std::string(section) + "." + key + ": " + problem);
    }
}

auto ReadColourKey(Theme& theme, const std::string& key, const json& value) -> std::string
{
    const ColourKey* found = FindKey(kColourKeys, key);
    if (found == nullptr)
        return "there's no such colour";

    const auto colour = ReadColour(value);
    if (!colour)
        return std::string(kColourHelp) + "; keeping the default";

    theme.*found->member = *colour;
    return {};
}

auto ReadImGuiColourKey(Theme& theme, const std::string& key, const json& value) -> std::string
{
    if (ImGuiColourIndex(key) < 0)
        return "ImGui has no colour by that name (see ImGuiCol_ in imgui.h)";

    const auto colour = ReadColour(value);
    if (!colour)
        return std::string(kColourHelp) + "; ignoring it";

    theme.imguiColours[key] = *colour;
    return {};
}

/// The default before the bundled font. Every theme.json Zebra wrote then names it, so it isn't
/// taken as a choice.
constexpr const char* kOldDefaultFont = "/System/Library/Fonts/SFNS.ttf";

auto ReadFontKey(Theme& theme, const std::string& key, const json& value) -> std::string
{
    if (key == "path" && value.is_string())
    {
        const auto path = value.get<std::string>();
        theme.fontPath = path == kOldDefaultFont ? std::string() : path;
        return {};
    }

    const auto size = ReadNumber(value, 6.f, 72.f);
    if (key == "size" && size)
    {
        theme.fontSize = *size;
        return {};
    }

    if (key == "path" || key == "size")
        return "expected a file path, or a size from 6 to 72; keeping the default";

    return "there's no such font setting (only \"path\" and \"size\")";
}

auto ReadSingleSize(float& size, const json& value) -> std::string
{
    const auto number = ReadNumber(value, 0.f, kLargestSize);
    if (!number)
        return "expected a number from 0 to 100; keeping the default";

    size = *number;
    return {};
}

auto ReadPairSize(ImVec2& pair, const json& value) -> std::string
{
    const auto numbers = ReadNumbers(value, 2, 0.f, kLargestSize);
    if (!numbers)
        return "expected [x, y], numbers from 0 to 100; keeping the default";

    pair = ImVec2((*numbers)[0], (*numbers)[1]);
    return {};
}

auto ReadNodePadding(ImVec4& padding, const json& value) -> std::string
{
    const auto numbers = ReadNumbers(value, 4, 0.f, kLargestSize);
    if (!numbers)
        return "expected [left, top, right, bottom], numbers from 0 to 100; keeping the default";

    padding = ImVec4((*numbers)[0], (*numbers)[1], (*numbers)[2], (*numbers)[3]);
    return {};
}

auto ReadSizeKey(Theme& theme, const std::string& key, const json& value) -> std::string
{
    const SizeKey* size = FindKey(kSizeKeys, key);
    if (size != nullptr)
        return ReadSingleSize(theme.*size->member, value);

    const PairKey* pair = FindKey(kPairKeys, key);
    if (pair != nullptr)
        return ReadPairSize(theme.*pair->member, value);

    if (key == "nodePadding")
        return ReadNodePadding(theme.nodePadding, value);

    return "there's no such size";
}

/// Short text for `number`: enough digits to give the same float back.
auto NumberText(float number) -> std::string
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4g", static_cast<double>(number));
    return text;
}

auto NumbersText(std::initializer_list<float> numbers) -> std::string
{
    std::string text = "[";
    for (float number : numbers)
        text += (text.size() > 1 ? ", " : "") + NumberText(number);
    return text + "]";
}

auto ColourText(const ImVec4& colour) -> std::string
{
    return NumbersText({colour.x, colour.y, colour.z, colour.w});
}

/// `lines` as the body of a JSON object called `name`, indented, with commas between them.
auto SectionText(const char* name, const std::vector<std::string>& lines, bool last) -> std::string
{
    std::string text = "  \"" + std::string(name) + "\": {\n";
    for (size_t i = 0; i < lines.size(); ++i)
        text += "    " + lines[i] + (i + 1 < lines.size() ? ",\n" : "\n");
    return text + "  }" + (last ? "\n" : ",\n");
}

auto Line(const std::string& key, const std::string& value) -> std::string
{
    return "\"" + key + "\": " + value;
}

auto ColourLines(const Theme& theme) -> std::vector<std::string>
{
    std::vector<std::string> lines;
    for (const ColourKey& key : kColourKeys)
        lines.push_back(Line(key.name, ColourText(theme.*key.member)));
    return lines;
}

auto SizeLines(const Theme& theme) -> std::vector<std::string>
{
    std::vector<std::string> lines;
    for (const PairKey& key : kPairKeys)
    {
        const ImVec2 pair = theme.*key.member;
        lines.push_back(Line(key.name, NumbersText({pair.x, pair.y})));
    }

    for (const SizeKey& key : kSizeKeys)
        lines.push_back(Line(key.name, NumberText(theme.*key.member)));

    const ImVec4 padding = theme.nodePadding;
    lines.push_back(Line("nodePadding", NumbersText({padding.x, padding.y, padding.z, padding.w})));
    return lines;
}

auto ImGuiColourLines(const Theme& theme) -> std::vector<std::string>
{
    std::vector<std::string> lines;
    for (const auto& [name, colour] : theme.imguiColours)
        lines.push_back(Line(name, ColourText(colour)));
    return lines;
}

} // namespace

auto ReadTheme(const std::string& text, std::vector<std::string>& problems) -> Theme
{
    Theme theme;
    const json root = json::parse(text, nullptr, false);
    if (!root.is_object())
    {
        problems.push_back("it isn't a JSON object, so the whole default theme is used");
        return theme;
    }

    for (const auto& [section, value] : root.items())
    {
        const bool known =
            std::find(std::begin(kSections), std::end(kSections), section) != std::end(kSections);
        if (!known)
            problems.push_back(section + ": there's no such section");
    }

    const auto into = [&theme](auto readKey) -> KeyReader {
        return [&theme, readKey](const std::string& key, const json& value) {
            return readKey(theme, key, value);
        };
    };

    ReadSection(root, "colours", into(ReadColourKey), problems);
    ReadSection(root, "imguiColours", into(ReadImGuiColourKey), problems);
    ReadSection(root, "font", into(ReadFontKey), problems);
    ReadSection(root, "sizes", into(ReadSizeKey), problems);
    return theme;
}

auto WriteTheme(const Theme& theme) -> std::string
{
    const std::vector<std::string> font = {
        Line("path", json(theme.fontPath).dump()),
        Line("size", NumberText(theme.fontSize)),
    };

    return "{\n" + SectionText("colours", ColourLines(theme), false) +
           SectionText("imguiColours", ImGuiColourLines(theme), false) +
           SectionText("font", font, false) + SectionText("sizes", SizeLines(theme), true) + "}\n";
}

auto ImGuiColourIndex(const std::string& name) -> int
{
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
    {
        if (name == ImGui::GetStyleColorName(i))
            return i;
    }
    return -1;
}

} // namespace gv::app
