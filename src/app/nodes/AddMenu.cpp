#include "app/nodes/AddMenu.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <utility>

namespace gv::app {

namespace {

constexpr std::array kFolders = {
    AddFolder::Video,       AddFolder::Shaders, AddFolder::Scene3D, AddFolder::Fields,
    AddFolder::FieldShapes, AddFolder::Effects, AddFolder::Audio,   AddFolder::Signals,
    AddFolder::Math,        AddFolder::Routing, AddFolder::Unfiled,
};

auto Lower(std::string_view text) -> std::string
{
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

auto Trim(std::string_view text) -> std::string_view
{
    const auto space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
    while (!text.empty() && space(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && space(text.back()))
        text.remove_suffix(1);
    return text;
}

/// Whether a word of `text` (after a space or punctuation) starts with `query`.
auto WordStartsWith(std::string_view text, std::string_view query) -> bool
{
    for (std::size_t at = text.find(query); at != std::string_view::npos; at = text.find(query, at + 1))
    {
        if (at == 0 || std::isalnum(static_cast<unsigned char>(text[at - 1])) == 0)
            return true;
    }
    return false;
}

/// How well `entry` matches `query` (lower case, trimmed): 0 best, -1 not at all.
auto Rank(const AddEntry& entry, std::string_view query) -> int
{
    const std::string name = Lower(entry.item->label);
    if (name.starts_with(query))
        return 0;
    if (WordStartsWith(name, query))
        return 1;
    if (name.find(query) != std::string::npos)
        return 2;
    const std::string both = name + " " + Lower(AddFolderName(entry.ui->folder));
    for (std::size_t start = 0; start < query.size();)
    {
        std::size_t end = query.find(' ', start);
        if (end == std::string_view::npos)
            end = query.size();
        const std::string_view word = query.substr(start, end - start);
        if (!word.empty() && both.find(word) == std::string::npos)
            return -1;
        start = end + 1;
    }
    return 3;
}

} // namespace

auto AddMenuFolders() -> std::span<const AddFolder>
{
    return kFolders;
}

auto ParentAddFolder(AddFolder folder) -> std::optional<AddFolder>
{
    const bool isInFields = folder == AddFolder::FieldShapes;
    return isInFields ? std::optional(AddFolder::Fields) : std::nullopt;
}

auto AddFolderName(AddFolder folder) -> const char*
{
    switch (folder)
    {
    case AddFolder::Video: return "Video";
    case AddFolder::Shaders: return "Presets & shaders";
    case AddFolder::Scene3D: return "3D";
    case AddFolder::Fields: return "Fields";
    case AddFolder::FieldShapes:
        return "Shapes";
    case AddFolder::Effects: return "Effects";
    case AddFolder::Audio: return "Audio";
    case AddFolder::Signals: return "Signals";
    case AddFolder::Math: return "Math";
    case AddFolder::Routing: return "Routing";
    case AddFolder::Unfiled: break;
    }
    return "Other";
}

auto AddFolderHelp(AddFolder folder) -> const char*
{
    switch (folder)
    {
        case AddFolder::Video:
            return "Video files, images, text and pictures from other apps.";
        case AddFolder::Shaders:
            return "Presets and shaders: moving pictures that are ready to use.";
        case AddFolder::Scene3D:
            return "Shapes, lights and particles, and the Camera that turns them into a picture.";
        case AddFolder::Fields:
            return "The pieces for making your own patterns.";
        case AddFolder::FieldShapes:
            return "How far every point is from a ball, a box and other shapes.";
        case AddFolder::Effects:
            return "Change a picture, or mix two, on the way to the screen.";
        case AddFolder::Audio:
            return "Listen to the music, or to one part of it.";
        case AddFolder::Signals:
            return "Numbers and switches that change by themselves or with the music.";
        case AddFolder::Math:
            return "Sums, differences and other maths on numbers.";
        case AddFolder::Routing:
            return "Choose which picture shows and what reaches the screen, or group nodes.";
        case AddFolder::Unfiled:
            break;
    }
    return "Everything else.";
}

auto AddMenuEntries(const model::Graph& graph) -> std::vector<AddEntry>
{
    std::vector<AddEntry> entries;
    for (AddFolder folder : kFolders)
    {
        for (const NodeUi& ui : NodeUis())
        {
            if (ui.folder != folder)
                continue;
            for (const AddItem& item : ui.addItems)
            {
                if (item.available == nullptr || item.available(graph))
                    entries.push_back({&ui, &item});
            }
        }
    }
    return entries;
}

auto HelpOf(const AddEntry& entry) -> model::NodeHelp
{
    model::Node node;
    node.type = entry.ui->type;
    node.params = model::Def(node.type).defaults;

    if (entry.item->configure != nullptr)
        entry.item->configure(node);

    return model::HelpFor(node);
}

auto ShownAddFolders(std::span<const AddEntry> entries) -> std::vector<AddFolder>
{
    std::vector<AddFolder> shown;
    for (AddFolder folder : kFolders)
    {
        if (std::ranges::any_of(entries, [&](const AddEntry& entry) { return entry.ui->folder == folder; }))
            shown.push_back(folder);
    }
    return shown;
}

auto SearchAddMenu(std::span<const AddEntry> entries, std::string_view query) -> std::vector<AddEntry>
{
    const std::string needle = Lower(Trim(query));
    if (needle.empty())
        return {};
    std::vector<std::pair<int, AddEntry>> ranked;
    for (const AddEntry& entry : entries)
    {
        if (const int rank = Rank(entry, needle); rank >= 0)
            ranked.emplace_back(rank, entry);
    }
    std::ranges::stable_sort(ranked, {}, &std::pair<int, AddEntry>::first);
    std::vector<AddEntry> found;
    found.reserve(ranked.size());
    for (const auto& [rank, entry] : ranked)
        found.push_back(entry);
    return found;
}

auto AddEntryNode(model::Graph& graph, const AddEntry& entry, float x, float y) -> std::string
{
    const model::NodeType type = entry.ui->type;
    const std::string id = model::AddNode(graph, type, x, y);

    if (entry.item->configure)
        entry.item->configure(*graph.Find(id));
    if (type == model::NodeType::MilkdropPreset)
        model::WireToAudioIn(graph, id); // a new preset hears the scene's audio

    return id;
}

auto AddLabel(const AddEntry& entry) -> std::string
{
    return std::string("Add ") + model::DisplayName(entry.ui->type);
}

} // namespace gv::app
