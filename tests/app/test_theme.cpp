// The editor's theme (app/Theme.hpp, app/ThemeJson.hpp): theme.json round-trips the default look
// exactly, a bad key falls back on its own, and no colour literal hides outside the theme code.

#include "app/FontFiles.hpp"
#include "app/ThemeJson.hpp"
#include "graphview/draw/Program.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>

using namespace gv::app;

namespace {

auto Same(const ImVec4& a, const ImVec4& b) -> bool
{
    return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

/// Every pixel ImGui would draw `colour` with: its 0–255 channels.
auto Bytes(const ImVec4& colour) -> ImU32
{
    return ImGui::ColorConvertFloat4ToU32(colour);
}

auto Contains(const std::vector<std::string>& lines, const std::string& part) -> bool
{
    for (const std::string& line : lines)
    {
        if (line.find(part) != std::string::npos)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("theme: the default theme written and read back is the same look")
{
    const Theme defaults;
    std::vector<std::string> problems;
    const Theme read = ReadTheme(WriteTheme(defaults), problems);

    CHECK(problems.empty());
    // Float-made colours come back bit for bit; 0–255 ones (the mini-map's) to the same bytes.
    CHECK(Same(read.background, defaults.background));
    CHECK(Same(read.accent, defaults.accent));
    CHECK(Same(read.grid, defaults.grid));
    CHECK(Same(read.nodeTitleNumber, defaults.nodeTitleNumber));
    CHECK(Bytes(read.miniMapView) == Bytes(defaults.miniMapView));
    CHECK(Bytes(read.wireEdge) == Bytes(defaults.wireEdge));
    CHECK(read.fontPath == defaults.fontPath);
    CHECK(read.fontSize == defaults.fontSize);
    CHECK(read.windowPadding.x == defaults.windowPadding.x);
    CHECK(read.nodePadding.w == defaults.nodePadding.w);
    CHECK(read.dockingSeparatorSize == defaults.dockingSeparatorSize);
    CHECK(WriteTheme(read) == WriteTheme(defaults));
}

TEST_CASE("theme: controls on blocks have the 3D graph's own black and white")
{
    const auto same = [](const ImVec4& colour, const gv::graphview::Vec3& drawn) {
        return Same(colour, {drawn.x, drawn.y, drawn.z, 1.f});
    };
    CHECK(same(kGraphInk, gv::graphview::kInk));
    CHECK(same(kGraphPaper, gv::graphview::kPaper));
}

TEST_CASE("theme: the font is theme.json's, else the bundled one, else Helvetica")
{
    const std::filesystem::path resources = "/resources";
    const auto bundled = resources / kBundledFont;

    const auto plain = ListFontCandidates(Theme{}.fontPath, resources);
    CHECK(plain == std::vector<std::filesystem::path>{bundled, kLastResortFont});

    const auto chosen = ListFontCandidates("/my/font.ttf", resources);
    CHECK(chosen == std::vector<std::filesystem::path>{"/my/font.ttf", bundled, kLastResortFont});
}

TEST_CASE("theme: a theme.json still naming the old default font gets the bundled one")
{
    std::vector<std::string> problems;
    const Theme read =
        ReadTheme(R"({"font": {"path": "/System/Library/Fonts/SFNS.ttf"}})", problems);

    CHECK(problems.empty());
    CHECK(read.fontPath.empty());
}

TEST_CASE("theme: a bad key or value logs it and falls back for just that key")
{
    const std::string text = R"({
        "colours": {
            "accent": [1, 0, 0],
            "warning": "orange",
            "error": [2, 0, 0, 1],
            "accnt": [0, 0, 1, 1]
        },
        "font": {"size": 500},
        "sizes": {"frameRounding": 0, "itemSpacing": [1]},
        "extras": {}
    })";
    std::vector<std::string> problems;
    const Theme theme = ReadTheme(text, problems);
    const Theme defaults;

    CHECK(Same(theme.accent, ImVec4(1, 0, 0, 1)));
    CHECK(theme.frameRounding == 0.f);

    CHECK(Same(theme.warning, defaults.warning));
    CHECK(Same(theme.error, defaults.error));
    CHECK(theme.fontSize == defaults.fontSize);
    CHECK(theme.itemSpacing.x == defaults.itemSpacing.x);

    CHECK(problems.size() == 6);
    CHECK(Contains(problems, "colours.warning"));
    CHECK(Contains(problems, "colours.error"));
    CHECK(Contains(problems, "colours.accnt: there's no such colour"));
    CHECK(Contains(problems, "font.size"));
    CHECK(Contains(problems, "sizes.itemSpacing"));
    CHECK(Contains(problems, "extras: there's no such section"));
}

TEST_CASE("theme: colours may be hex, and ImGui's own colours are set by name")
{
    std::vector<std::string> problems;
    const Theme theme = ReadTheme(R"({
        "colours": {"panel": "#ff000080", "text": "#00ff00"},
        "imguiColours": {"ScrollbarBg": [0, 0, 0, 1], "NoSuchColour": [0, 0, 0, 1]}
    })",
                                  problems);

    CHECK(Bytes(theme.panel) == IM_COL32(255, 0, 0, 128));
    CHECK(Bytes(theme.text) == IM_COL32(0, 255, 0, 255));
    CHECK(theme.imguiColours.count("ScrollbarBg") == 1);
    CHECK(theme.imguiColours.count("NoSuchColour") == 0);
    CHECK(problems.size() == 1);
    CHECK(ImGuiColourIndex("ScrollbarBg") == ImGuiCol_ScrollbarBg);
}

TEST_CASE("theme: text that isn't JSON gives the default theme and one problem")
{
    std::vector<std::string> problems;
    const Theme theme = ReadTheme("{ not json", problems);

    CHECK(Same(theme.accent, Theme{}.accent));
    CHECK(problems.size() == 1);
}

// --- The guard: drawing code asks the theme, never a literal colour ----------------------------

namespace {

/// The theme code, where the colours live.
const std::set<std::string> kThemeFiles = {"Theme.hpp", "Theme.cpp", "ThemeJson.hpp",
                                           "ThemeJson.cpp", "ShellTheme.cpp"};

/// The rare real exception, as "file: text on the line", with why.
const std::set<std::string> kAllowed = {
    // An image's tint: white draws it as it is. Not a colour anyone sees.
    "Widgets.cpp: IM_COL32_WHITE",
    "NodePicture.cpp: IM_COL32_WHITE",
    "Graph3DWireLabels.cpp: IM_COL32_WHITE",
};

auto IsAllowed(const std::string& file, const std::string& line) -> bool
{
    for (const std::string& allowed : kAllowed)
    {
        const auto colon = allowed.find(": ");
        const bool sameFile = allowed.substr(0, colon) == file;
        if (sameFile && line.find(allowed.substr(colon + 2)) != std::string::npos)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("theme guard: no colour literal in src/app outside the theme code")
{
    // IM_COL32(...), IM_COL32_WHITE/BLACK, ImColor(...), ImVec4 made from numbers, 0xAABBGGRR.
    const std::regex literal(R"(IM_COL32\(|IM_COL32_(WHITE|BLACK)\b|ImColor\(|)"
                             R"(ImVec4\s*\w*\s*[({]\s*[-0-9.]|0x[0-9A-Fa-f]{8}\b)");
    std::vector<std::string> found;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(GV_APP_SOURCE_DIR))
    {
        const std::string file = entry.path().filename().string();
        const bool source = entry.path().extension() == ".cpp" ||
                            entry.path().extension() == ".hpp" || entry.path().extension() == ".mm";
        if (!source || kThemeFiles.count(file) > 0)
            continue;

        std::ifstream in(entry.path());
        std::string line;
        for (int number = 1; std::getline(in, line); ++number)
        {
            if (std::regex_search(line, literal) && !IsAllowed(file, line))
                found.push_back(file + ":" + std::to_string(number) + ": " + line);
        }
    }

    INFO("Ask the theme for a role (CurrentTheme().warning) instead; add one to Theme.hpp "
         "if none fits");
    for (const std::string& line : found)
        UNSCOPED_INFO(line);
    CHECK(found.empty());
}
