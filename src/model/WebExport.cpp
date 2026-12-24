// Export for web: the plan for one scene's folder (the Viewport's upstream nodes, their files
// renamed under media/), writing it to disk, and the message the artist reads afterwards. See
// WebExport.hpp.

#include "model/WebExport.hpp"

#include "model/GraphJson.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <set>

namespace gv::model {

namespace {

// --- The nodes feeding the Viewport ---

/// The ids of `graph`'s Viewport and every node wired into it, directly or through other nodes.
auto NodesFeedingViewport(const Graph& graph) -> std::set<std::string>
{
    std::set<std::string> found;
    const Node* viewport = graph.Viewport();
    if (viewport == nullptr)
        return found;

    std::vector<std::string> toVisit{viewport->id};
    while (!toVisit.empty())
    {
        const std::string id = toVisit.back();
        toVisit.pop_back();

        const bool isNew = found.insert(id).second;
        if (!isNew)
            continue;

        for (const auto& wire : graph.wires)
            if (wire.toNode == id)
                toVisit.push_back(wire.fromNode);
    }
    return found;
}

// --- Media files ---

/// The file `node` draws from, to rewrite in place; null for a node without one (or a Syphon feed).
auto FileOf(Node& node) -> std::filesystem::path*
{
    switch (node.type)
    {
        case NodeType::MilkdropPreset:
            return &ParamsOf<MilkdropPresetParams>(node).path;
        case NodeType::Image:
            return &ParamsOf<ImageParams>(node).path;
        case NodeType::IsfShader:
            return &ParamsOf<IsfShaderParams>(node).path;
        case NodeType::VideoSource: {
            auto& source = ParamsOf<VideoSourceParams>(node).source;
            return source.type == VideoSourceType::File ? &source.path : nullptr;
        }
        default:
            return nullptr;
    }
}

/// The folder in the export that `type`'s files go in.
auto MediaFolderOf(NodeType type) -> std::string
{
    switch (type)
    {
        case NodeType::MilkdropPreset:
            return "media/presets/";
        case NodeType::Image:
            return "media/images/";
        case NodeType::IsfShader:
            return "media/shaders/";
        default:
            return "media/video/";
    }
}

auto LowerCase(std::string text) -> std::string
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

/// Gives each file the show uses one place in the export, so a file used twice is copied once and
/// two files with the same name don't overwrite each other.
class MediaPlaces
{
public:
    /// Where `file` goes under `folder`, and whether it's new (so it needs copying).
    auto Place(const std::filesystem::path& file, const std::string& folder)
        -> std::pair<std::string, bool>
    {
        const auto source = file.lexically_normal();
        const auto known = m_placeOf.find(source);
        if (known != m_placeOf.end())
            return {known->second, false};

        const std::string place = FreePlace(folder, source);
        m_placeOf[source] = place;
        return {place, true};
    }

private:
    /// "<folder><name>", or "<folder><stem>-2<extension>" and up while that's taken. Compared in
    /// lower case, as macOS folders are.
    auto FreePlace(const std::string& folder, const std::filesystem::path& file) -> std::string
    {
        const std::string stem = file.stem().string();
        const std::string extension = file.extension().string();

        std::string place = folder + stem + extension;
        for (int copy = 2; m_taken.contains(LowerCase(place)); ++copy)
            place = folder + stem + "-" + std::to_string(copy) + extension;

        m_taken.insert(LowerCase(place));
        return place;
    }

    std::map<std::filesystem::path, std::string> m_placeOf; //!< By the show's file.
    std::set<std::string> m_taken;                          //!< Places given, in lower case.
};

/// Points every node's file at its place under media/, listing each new file in `copies`.
void MoveFilesIntoMedia(Graph& graph, std::vector<WebExportCopy>& copies)
{
    MediaPlaces places;
    for (auto& node : graph.nodes)
    {
        std::filesystem::path* file = FileOf(node);
        const bool hasFile = file != nullptr && !file->empty();
        if (!hasFile)
            continue;

        const auto [place, isNew] = places.Place(*file, MediaFolderOf(node.type));
        if (isNew)
            copies.push_back({*file, place});

        *file = place;
    }
}

// --- What the web player can't play ---

/// What the artist knows `node` by, then its type: "CRT (ISF shader)". Just the type for a node
/// with no name of its own.
auto NameForArtist(const Node& node) -> std::string
{
    const std::string type = Def(node.type).displayName;
    std::filesystem::path file;
    if (node.type == NodeType::IsfShader)
        file = ParamsOf<IsfShaderParams>(node).path;
    if (node.type == NodeType::MilkdropPreset)
        file = ParamsOf<MilkdropPresetParams>(node).path;

    const std::string name = file.empty() ? Label(node) : file.stem().string();
    return name == type ? type : name + " (" + type + ")";
}

void AddOnce(std::vector<std::string>& names, const std::string& name)
{
    if (std::find(names.begin(), names.end(), name) == names.end())
        names.push_back(name);
}

auto JoinWithCommas(const std::vector<std::string>& items) -> std::string
{
    std::string text;
    for (const auto& item : items)
        text += (text.empty() ? "" : ", ") + item;
    return text;
}

auto ListUndrawnNodes(const Graph& graph) -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& node : graph.nodes)
    {
        if (!WebPlayerDraws(node.type))
            AddOnce(names, NameForArtist(node));
    }
    return names;
}

/// The nodes of `graph` with a wire into `ignored`.
auto ListNodesWiredInto(const Graph& graph, const WebPlayerIgnoredInput& ignored)
    -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& wire : graph.wires)
    {
        const Node* to = graph.Find(wire.toNode);
        const bool isIgnored =
            to != nullptr && to->type == ignored.type && wire.toInput == ignored.input;
        if (isIgnored)
            AddOnce(names, NameForArtist(*to));
    }
    return names;
}

/// WebExportPlan::refusal for `graph`, the nodes an export would hold.
auto DescribeRefusal(const Graph& graph) -> std::string
{
    std::string reasons;
    for (const auto& reason : ListWebRefusals(graph))
        reasons += " " + reason;

    if (reasons.empty())
        return reasons;

    return "This scene can't be exported for the web yet." + reasons;
}

// --- Videos browsers can't play ---

auto BrowsersPlay(const std::filesystem::path& video) -> bool
{
    const std::string extension = LowerCase(video.extension().string());
    return extension == ".mp4" || extension == ".mov";
}

/// Run before MoveFilesIntoMedia, so the names are the show's.
auto ListUnplayableVideos(const Graph& graph) -> std::vector<std::string>
{
    std::vector<std::string> videos;
    for (const auto& node : graph.nodes)
    {
        if (node.type != NodeType::VideoSource)
            continue;

        const auto& source = ParamsOf<VideoSourceParams>(node).source;
        if (source.type == VideoSourceType::Syphon)
            videos.push_back("the Syphon feed from " + source.appName);
        else if (!source.path.empty() && !BrowsersPlay(source.path))
            videos.push_back(source.path.filename().string());
    }
    return videos;
}

// --- Writing the folder ---

/// False if any of it couldn't be written.
auto WriteSceneFile(const nlohmann::json& scene, const std::filesystem::path& file) -> bool
{
    std::ofstream stream(file);
    stream << scene.dump(2) << '\n';

    // A small file sits in the buffer until here, so a full disk only shows on flushing.
    stream.flush();
    return static_cast<bool>(stream);
}

/// Copies one file into `folder`. Returns why it failed, or an empty string.
auto CopyFile(const WebExportCopy& copy, const std::filesystem::path& folder) -> std::string
{
    const auto target = folder / copy.to;
    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    std::filesystem::copy_file(copy.from, target, std::filesystem::copy_options::overwrite_existing,
                               error);
    if (error)
        return "Could not copy " + copy.from.string() + ": " + error.message() + ".";
    return "";
}

/// Media files written under another name than planned: a picture now .jpg, by its planned path.
using RenamedFiles = std::map<std::string, std::string>;

/// Copies each file into `folder`, pictures through `writeImage` if given, carrying on past
/// failures. Notes each renamed picture in `renamed`; returns one sentence per failure.
auto CopyMedia(const std::vector<WebExportCopy>& copies,
               const std::filesystem::path& folder,
               const WriteImageForWeb& writeImage,
               RenamedFiles& renamed) -> std::vector<std::string>
{
    std::vector<std::string> problems;
    for (const auto& copy : copies)
    {
        const bool makeLighter = writeImage && IsStillImage(copy.to);
        if (!makeLighter)
        {
            const auto problem = CopyFile(copy, folder);
            if (!problem.empty())
                problems.push_back(problem);
            continue;
        }

        const auto written = writeImage(copy.from, folder, copy.to);
        if (!written.failure.empty())
            problems.push_back(written.failure);
        else if (written.to != copy.to)
            renamed[copy.to] = written.to;
    }
    return problems;
}

/// `scene` with each node's file path that `renamed` lists changed to its new name.
auto RenameScenePaths(nlohmann::json scene, const RenamedFiles& renamed) -> nlohmann::json
{
    for (auto& node : scene["graph"]["nodes"])
    {
        const bool namesFile = node.contains("path") && node["path"].is_string();
        if (!namesFile)
            continue;

        const auto found = renamed.find(node["path"].get<std::string>());
        if (found != renamed.end())
            node["path"] = found->second;
    }
    return scene;
}

} // namespace

auto WebPlayerDraws(NodeType type) -> bool
{
    return std::find(std::begin(kWebPlayerNodeTypes), std::end(kWebPlayerNodeTypes), type) !=
           std::end(kWebPlayerNodeTypes);
}

auto KeepNodesFeedingViewport(const Graph& graph) -> Graph
{
    Graph flat = Flatten(graph);
    const auto kept = NodesFeedingViewport(flat);
    const auto isLeftOut = [&](const std::string& id) { return !kept.contains(id); };

    std::erase_if(flat.nodes, [&](const Node& node) { return isLeftOut(node.id); });
    std::erase_if(flat.wires, [&](const Wire& wire) {
        return isLeftOut(wire.fromNode) || isLeftOut(wire.toNode);
    });
    return flat;
}

auto ListWebRefusals(const Graph& graph) -> std::vector<std::string>
{
    std::vector<std::string> reasons;
    const auto undrawn = ListUndrawnNodes(graph);
    if (!undrawn.empty())
        reasons.push_back("The web player can't draw: " + JoinWithCommas(undrawn) + ".");

    for (const auto& ignored : kWebPlayerIgnoredInputs)
    {
        const auto wired = ListNodesWiredInto(graph, ignored);
        if (!wired.empty())
            reasons.push_back(std::string("The web player can't use the ") + ignored.label +
                              " input of: " + JoinWithCommas(wired) + ".");
    }
    return reasons;
}

auto PlanWebScene(const Scene& scene, Graph kept) -> WebExportPlan
{
    WebExportPlan plan;
    plan.unplayableVideos = ListUnplayableVideos(kept);
    MoveFilesIntoMedia(kept, plan.copies);

    plan.scene = {
        {"version", kWebExportFormatVersion},
        {"name", scene.name.empty() ? scene.id : scene.name},
        {"tempo", kWebExportTempo},
        {"graph", GraphJson(kept)},
    };
    return plan;
}

auto PlanSceneExportForWeb(const Performance& show, const std::string& sceneId)
    -> std::optional<WebExportPlan>
{
    const int index = show.SceneIndex(sceneId);
    if (index < 0)
        return std::nullopt;

    const Scene& scene = show.scenes[static_cast<size_t>(index)];
    Graph graph = KeepNodesFeedingViewport(scene.graph);

    const auto refusal = DescribeRefusal(graph);
    if (!refusal.empty())
        return WebExportPlan{.refusal = refusal};

    return PlanWebScene(scene, std::move(graph));
}

auto WriteWebExport(const WebExportPlan& plan,
                    const std::filesystem::path& folder,
                    const WebExportTools& tools) -> WebExportResult
{
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error)
        return {"Could not make the folder " + folder.string() + ": " + error.message() + ".", {}};

    // The media first: a picture's new name goes into scene.json.
    RenamedFiles renamed;
    auto problems = CopyMedia(plan.copies, folder, tools.writeImage, renamed);

    const auto scene = RenameScenePaths(plan.scene, renamed);
    const bool wroteScene = WriteSceneFile(scene, folder / "scene.json");
    if (!wroteScene)
        return {"Could not write scene.json in " + folder.string() + ".", {}};

    const auto finishing = FinishWebFolder(plan, folder, tools);
    problems.insert(problems.end(), finishing.begin(), finishing.end());
    return {"", problems};
}

auto DescribeWebExport(const WebExportPlan& plan,
                       const std::filesystem::path& folder,
                       const WebExportResult& result) -> std::string
{
    if (!result.failure.empty())
        return "Scene not exported: " + result.failure;

    const std::string name = plan.scene.value("name", std::string());
    const bool isComplete = result.missingFiles.empty();
    const std::string opening = isComplete ? "Exported" : "Exported with missing files:";
    std::string message = opening + " \"" + name + "\" for the web to " + folder.string() + ".";
    // Messages are one line each, so the snippet's two lines are joined with a space.
    auto snippet = MakeEmbedSnippet(folder.filename().string());
    std::replace(snippet.begin(), snippet.end(), '\n', ' ');
    message += " To show it on a site, upload the folder and paste " + snippet +
               " (embed.html has the same lines).";

    if (!plan.unplayableVideos.empty())
        message += " Browsers can't play " + JoinWithCommas(plan.unplayableVideos) +
                   " (use H.264 in .mp4 or .mov).";

    for (const auto& missing : result.missingFiles)
        message += " " + missing;
    return message;
}

} // namespace gv::model
