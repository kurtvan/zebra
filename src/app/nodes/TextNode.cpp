// The Text node on the canvas: its words, its font and how its lines sit; its sliders are params.
// Its model is model/nodes/TextNode.cpp; the engine draws it (engine/TextPicture).

#include "app/nodes/NodeUi.hpp"

#include "app/Help.hpp"
#include "app/Widgets.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <iterator>
#include <set>

namespace gv::app::nodes {

namespace {

using model::TextParams;

constexpr const char* kAlignments[] = {"Left", "Centre", "Right"}; // by model::TextAlign
constexpr const char* kBundledFontName = "Fira Mono";

auto TextOf(const model::Node& node) -> const TextParams&
{
    return model::ParamsOf<TextParams>(node);
}

/// The first line of the node's text with something on it, or "" if there's none.
auto FirstWords(const model::Node& node) -> std::string
{
    const std::string& text = TextOf(node).text;
    const size_t start = text.find_first_not_of(" \t\r\n");

    if (start == std::string::npos)
        return {};

    return text.substr(start, text.find_first_of("\r\n", start) - start);
}

// --- The words ---

/// `words` as a button can show them: ImGui hides a label from "##" on.
auto AsLabel(std::string words) -> std::string
{
    for (size_t at = words.find("##"); at != std::string::npos; at = words.find("##", at))
        words.insert(at + 1, " ");

    return words;
}

/// A button with the first line. The words are typed in its list: a box of several lines can't be
/// drawn inside a node.
void DrawWordsButton(const model::Node& node, NodeContext& context)
{
    const std::string words = AsLabel(FirstWords(node));

    if (ChoiceButton("##text", words.empty() ? "Type some text" : words, context.width))
        context.OpenPopup(node, context.control);

    context.Tooltip("The text to show. Click to change it.");
}

/// Each keystroke is an edit that joins the one before.
void DrawWordsBox(const model::Node& node, NodeContext& context)
{
    constexpr float kLinesShown = 5.0f;
    constexpr float kLettersShown = 32.0f;
    const ImVec2 size(ImGui::GetFontSize() * kLettersShown * 0.6f,
                      ImGui::GetTextLineHeight() * kLinesShown);
    std::string text = TextOf(node).text;

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();

    const bool typed = ImGui::InputTextMultiline("##words", &text, size);

    if (typed)
    {
        context.Edit(node, "Change Text", "text",
                     [text](model::Node& n) { model::ParamsOf<TextParams>(n).text = text; });
    }

    context.EndEditIfReleased();
}

// --- The font ---

/// What's wrong with the node's font file, in a few words, or "" while it's fine (or not chosen).
auto FontFault(const model::Node& node, NodeContext& context) -> std::string
{
    const auto& font = TextOf(node).font;

    if (font.empty())
        return {};

    if (!context.FileExists(font))
        return std::string("Font not found: shown in ") + kBundledFontName + ".";

    const std::string error = context.NodeError(node);
    return error.empty() ? std::string() : "Can't use this font: " + error + ".";
}

void ChooseFont(const model::Node& node, NodeContext& context, const std::filesystem::path& file)
{
    context.EditOnce(node, "Change Font",
                     [&](model::Node& n) { model::ParamsOf<TextParams>(n).font = file; });
}

/// Every font file the show already uses, sorted.
auto ShowFonts(const model::Performance& performance) -> std::set<std::filesystem::path>
{
    std::set<std::filesystem::path> fonts;

    for (const auto& scene : performance.scenes)
    {
        for (const auto& node : scene.graph.nodes)
        {
            const bool hasFont = node.type == model::NodeType::Text && !TextOf(node).font.empty();

            if (hasFont)
                fonts.insert(TextOf(node).font);
        }
    }

    return fonts;
}

void DrawFontButton(const model::Node& node, NodeContext& context)
{
    const auto& font = TextOf(node).font;

    if (ChoiceButton("##font", font.empty() ? kBundledFontName : font.stem().string(),
                     context.width))
        context.OpenPopup(node, context.control);

    context.Tooltip(font.empty() ? "The shape of the letters: Fira Mono, or a font file you "
                                   "choose."
                                 : font.c_str());
}

void ChooseFontFile(const model::Node& node, NodeContext& context)
{
    ImGui::CloseCurrentPopup();

    const std::vector<std::string> extensions(std::begin(model::kFontExtensions),
                                              std::end(model::kFontExtensions));
    const auto file = context.ChooseFile("Choose a font", extensions);

    if (file)
        ChooseFont(node, context, *file);
}

/// Fira Mono, the fonts the show already uses, then any other file.
void DrawFontList(const model::Node& node, NodeContext& context)
{
    const std::filesystem::path current = TextOf(node).font;
    const bool choseBundled = ImGui::Selectable(kBundledFontName, current.empty());

    ExplainItemWithOption({.name = kBundledFontName, .what = "The font that comes with Zebra."});

    if (choseBundled && !current.empty())
        ChooseFont(node, context, {});

    for (const auto& font : ShowFonts(context.Performance()))
    {
        ImGui::PushID(font.string().c_str());
        const bool chosen = ImGui::Selectable(font.stem().string().c_str(), font == current);

        if (chosen && font != current)
            ChooseFont(node, context, font);

        const std::string path = font.string();
        ExplainItem({.what = "Writes the text in this font.", .next = path});

        ImGui::PopID();
    }

    ImGui::Separator();

    const bool chooseFile = ImGui::Selectable("Choose File...");
    ExplainItemWithOption({.name = "Choose File", .what = "Picks a font file from your Mac."});

    if (chooseFile)
        ChooseFontFile(node, context);
}

// --- The node ---

auto TextStatus(const model::Node& node, NodeContext& context) -> NodeStatus
{
    if (FirstWords(node).empty())
        return {NodeState::Empty, "No text yet."};

    const std::string fault = FontFault(node, context);

    if (!fault.empty())
        return {NodeState::Missing, fault};

    return {NodeState::Ready, "Ready."};
}

auto WordsControl() -> Control
{
    Control words;
    words.id = "##text";
    words.draw = DrawWordsButton;
    words.popup = DrawWordsBox;
    return words;
}

auto FontControl() -> Control
{
    Control font;
    font.id = "##font";
    font.draw = DrawFontButton;
    font.popup = DrawFontList;
    return font;
}

auto FontFaultControl() -> Control
{
    Control fault;
    fault.kind = Control::Kind::Text;
    fault.warning = true;
    fault.text = FontFault;
    return fault;
}

auto AlignControl() -> Control
{
    Control align;
    align.kind = Control::Kind::Choice;
    align.id = "##align";
    align.radio = true;
    align.options = kAlignments;
    align.get = ParamGet<TextParams, &TextParams::align>;
    align.set = ParamSet<TextParams, &TextParams::align>;
    align.undo = "Change Text Alignment";
    align.tooltip = "Where the lines of text start: at the left, in the middle, or at the "
                    "right.";
    return align;
}

} // namespace

auto TextUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Text;
    ui.width = 240.f;
    ui.header = &Theme::nodeTitleVideo;
    ui.folder = AddFolder::Video;
    ui.title = [](const model::Node& node, NodeContext&) -> std::string {
        const std::string words = FirstWords(node);
        return words.empty() ? "Text (empty)" : words;
    };
    ui.status = TextStatus;
    ui.controls = {WordsControl(),
                   FontControl(),
                   FontFaultControl(),
                   AlignControl(),
                   {Control::Kind::Params}};
    ui.addItems = {{"Text"}};
    return ui;
}

} // namespace gv::app::nodes
