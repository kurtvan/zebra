#include "library/Library.hpp"

#include "common/FileStatus.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "io/VideoProbe.hpp"
#include "isf/IsfHeader.hpp"
#include "library/PresetParsing.hpp"
#include "model/Performance.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

namespace gv::library {

using nlohmann::json;

namespace {

constexpr const char* kLogCategory = "library";
/// Bump when parsing changes, so saved entries are re-parsed (2: author heuristic, 3: texture names as projectM
/// resolves them, 4: several folders and media types, ids are absolute paths; format 3 is upgraded on load).
constexpr int kIndexFormat = 4;
constexpr int kSingleFolderFormat = 3;

auto ModifiedTime(const std::filesystem::path& path) -> int64_t
{
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(path, ec);
    return ec ? 0 : static_cast<int64_t>(time.time_since_epoch().count());
}

auto WriteAtomically(const std::filesystem::path& file, const std::string& text) -> std::string
{
    const auto temp = std::filesystem::path(file.string() + ".tmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
            return "could not write " + temp.string();
        out << text;
    }
    std::error_code ec;
    std::filesystem::rename(temp, file, ec);
    return ec ? "could not replace " + file.string() + ": " + ec.message() : std::string();
}

auto ReadFile(const std::filesystem::path& file) -> std::string
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

void IndexPreset(const std::filesystem::path& file, MediaItem& item)
{
    for (const auto& texture : ExtractTextureNames(ReadFile(file)))
        item.textures.push_back(texture);
}

void IndexVideo(const std::filesystem::path& file, MediaItem& item)
{
    item.seconds = io::VideoSeconds(file);
}

void IndexShader(const std::filesystem::path& file, MediaItem& item)
{
    const auto parsed = isf::ParseIsf(ReadFile(file));
    const auto* shader = std::get_if<isf::IsfShader>(&parsed);
    if (shader == nullptr)
        return; // the node says what's wrong when it's used
    if (!shader->credit.empty())
        item.author = shader->credit;
    item.kind = shader->kind == isf::ShaderKind::Filter ? "filter" : shader->kind == isf::ShaderKind::Transition ? "transition" : "generator";
}

auto Registry() -> std::vector<MediaType>&
{
    static std::vector<MediaType> types{
        {kPresetType, "Presets", {".milk"}, model::NodeType::MilkdropPreset, IndexPreset},
        {kVideoType, "Videos", {".mp4", ".mov", ".m4v"}, model::NodeType::VideoSource, IndexVideo},
        {kShaderType, "Shaders", {".fs"}, model::NodeType::IsfShader, IndexShader},
    };
    return types;
}

std::mutex g_registryMutex; //!< Guards Registry(): tests may register types while an indexer starts.

/// The preset or ISF shader file `node` draws from; empty for other nodes.
auto PresetOrShaderOf(const model::Node& node) -> std::filesystem::path
{
    if (node.type == model::NodeType::MilkdropPreset)
        return model::ParamsOf<model::MilkdropPresetParams>(node).path;

    if (node.type == model::NodeType::IsfShader)
        return model::ParamsOf<model::IsfShaderParams>(node).path;

    return {};
}

} // namespace

auto MediaTypes() -> std::vector<MediaType>
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    return Registry();
}

void RegisterMediaType(MediaType type)
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    auto& types = Registry();
    auto it = std::find_if(types.begin(), types.end(), [&](const MediaType& t) { return t.id == type.id; });
    if (it != types.end())
        *it = std::move(type);
    else
        types.push_back(std::move(type));
}

void UnregisterMediaType(const std::string& id)
{
    std::lock_guard<std::mutex> lock(g_registryMutex);
    std::erase_if(Registry(), [&](const MediaType& t) { return t.id == id; });
}

auto TypeOfFile(const std::filesystem::path& file, const std::vector<MediaType>& types) -> const MediaType*
{
    const auto extension = ToLower(file.extension().string());
    for (const auto& type : types)
    {
        if (std::find(type.extensions.begin(), type.extensions.end(), extension) != type.extensions.end())
            return &type;
    }
    return nullptr;
}

auto IdForFile(const std::filesystem::path& file) -> std::string
{
    return file.lexically_normal().generic_string();
}

auto FoldersToScan(const std::vector<std::filesystem::path>& userFolders,
                   const std::filesystem::path& builtIn) -> std::vector<std::filesystem::path>
{
    auto folders = userFolders;
    std::error_code error;
    const bool builtInIsThere = std::filesystem::is_directory(builtIn, error);
    const bool alreadyListed = std::ranges::find(folders, builtIn) != folders.end();
    if (builtInIsThere && !alreadyListed)
        folders.push_back(builtIn);

    return folders;
}

auto Library::Presets() const -> std::span<const MediaItem>
{
    const std::string_view preset = kPresetType;
    const auto first = std::partition_point(m_items.begin(), m_items.end(), [&](const MediaItem& item) { return item.type < preset; });
    const auto last = std::partition_point(first, m_items.end(), [&](const MediaItem& item) { return item.type == preset; });
    return {first, last};
}

auto Library::Find(const std::string& id) const -> const MediaItem*
{
    auto it = m_byId.find(id);
    return it == m_byId.end() ? nullptr : &m_items[it->second];
}

auto Library::IdForPath(const std::filesystem::path& path) const -> std::string
{
    for (const auto& folder : m_folders)
    {
        const auto relative = path.lexically_normal().lexically_relative(folder.lexically_normal());
        if (!relative.empty() && *relative.begin() != "..")
            return IdForFile(path);
    }
    return {};
}

auto Library::PathForId(const std::string& id) const -> std::filesystem::path
{
    return std::filesystem::path(id);
}

void Library::Finish()
{
    std::sort(m_items.begin(), m_items.end(), [](const MediaItem& a, const MediaItem& b) { return std::tie(a.type, a.id) < std::tie(b.type, b.id); });
    // A folder inside another one finds the same files twice.
    m_items.erase(std::unique(m_items.begin(), m_items.end(), [](const MediaItem& a, const MediaItem& b) { return a.id == b.id; }), m_items.end());
    m_byId.clear();
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        auto& preset = m_items[i];
        preset.searchText = ToLower(preset.name + "\n" + preset.author + "\n" + preset.category + "\n" + preset.subcategory);
        m_byId[preset.id] = i;
    }
}

auto Library::Load(const std::filesystem::path& file) -> bool
{
    std::ifstream in(file);
    if (!in)
        return false;
    try
    {
        const json root = json::parse(in);
        const int format = root.value("format", 0);
        if (format != kIndexFormat && format != kSingleFolderFormat)
            return false;
        Library loaded;
        std::filesystem::path oldRoot;
        if (format == kSingleFolderFormat)
        {
            // One preset folder, ids relative to it: it becomes the first folder.
            oldRoot = root.value("root", std::string());
            if (!oldRoot.empty())
                loaded.m_folders.push_back(oldRoot);
        }
        for (const auto& folder : root.value("folders", std::vector<std::string>()))
            loaded.m_folders.emplace_back(folder);
        for (const auto& item : root.at(format == kSingleFolderFormat ? "presets" : "items"))
        {
            PresetInfo preset;
            preset.id = item.value("id", std::string());
            preset.type = item.value("type", std::string(kPresetType));
            preset.relative = item.value("relative", preset.id);
            if (format == kSingleFolderFormat)
                preset.id = IdForFile(oldRoot / preset.relative);
            preset.category = item.value("category", std::string());
            preset.subcategory = item.value("subcategory", std::string());
            preset.author = item.value("author", std::string());
            preset.name = item.value("name", std::string());
            preset.modified = item.value("modified", int64_t{0});
            preset.size = item.value("size", uint64_t{0});
            preset.textures = item.value("textures", std::vector<std::string>());
            preset.seconds = item.value("seconds", 0.0);
            preset.kind = item.value("kind", std::string());
            preset.broken = item.value("broken", false);
            preset.error = item.value("error", std::string());
            preset.frameMs = item.value("frameMs", 0.0);
            if (!preset.relative.empty())
                loaded.m_items.push_back(std::move(preset));
        }
        loaded.Finish();
        *this = std::move(loaded);
        return true;
    }
    catch (const json::exception& error)
    {
        GV_LOG_WARN(kLogCategory, "ignoring unreadable library index %s: %s", file.c_str(), error.what());
        return false;
    }
}

auto Library::Save(const std::filesystem::path& file) const -> std::string
{
    json root;
    root["format"] = kIndexFormat;
    root["folders"] = json::array();
    for (const auto& folder : m_folders)
        root["folders"].push_back(folder.string());
    root["items"] = json::array();
    for (const auto& preset : m_items)
    {
        json item = {{"id", preset.id}, {"type", preset.type}, {"relative", preset.relative}, {"category", preset.category}, {"subcategory", preset.subcategory},
                     {"author", preset.author}, {"name", preset.name}, {"modified", preset.modified}, {"size", preset.size}};
        if (!preset.textures.empty())
            item["textures"] = preset.textures;
        if (preset.seconds > 0.0)
            item["seconds"] = preset.seconds;
        if (!preset.kind.empty())
            item["kind"] = preset.kind;
        if (preset.broken)
            item["broken"] = true;
        if (!preset.error.empty())
            item["error"] = preset.error;
        if (preset.frameMs > 0.0)
            item["frameMs"] = preset.frameMs;
        root["items"].push_back(std::move(item));
    }
    return WriteAtomically(file, root.dump());
}

auto Library::Scan(const std::vector<std::filesystem::path>& folders, const Library& previous, std::atomic<int>* progress,
                   const std::vector<MediaType>& types) -> Library
{
    const auto start = std::chrono::steady_clock::now();
    Library library;
    library.m_folders = folders;
    int reused = 0;

    for (const auto& folder : folders)
    {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
        {
            const MediaType* type = TypeOfFile(it->path(), types);
            if (type == nullptr || !it->is_regular_file(ec))
                continue;
            const auto relative = it->path().lexically_relative(folder).generic_string();
            const auto id = IdForFile(it->path());
            const auto modified = ModifiedTime(it->path());
            const auto size = static_cast<uint64_t>(it->file_size(ec));

            if (const MediaItem* known = previous.Find(id);
                known != nullptr && known->type == type->id && known->relative == relative && known->modified == modified && known->size == size)
            {
                library.m_items.push_back(*known);
                reused++;
            }
            else
            {
                // A changed file may load fine now: forget what was learned about the old one.
                MediaItem item;
                item.id = id;
                item.type = type->id;
                item.relative = relative;
                auto withoutExtension = std::filesystem::path(relative);
                withoutExtension.replace_extension();
                const auto parsed = ParsePresetPath(withoutExtension.generic_string());
                item.category = parsed.category;
                item.subcategory = parsed.subcategory;
                item.author = parsed.author;
                item.name = parsed.name;
                item.modified = modified;
                item.size = size;
                if (type->index)
                    type->index(it->path(), item);
                library.m_items.push_back(std::move(item));
            }
            if (progress != nullptr)
                progress->fetch_add(1);
        }
        if (ec)
            GV_LOG_WARN(kLogCategory, "scanning %s stopped early: %s", folder.c_str(), ec.message().c_str());
    }

    library.Finish();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    GV_LOG_INFO(kLogCategory, "indexed %zu files in %zu folders (%d unchanged) in %.0f ms", library.m_items.size(), folders.size(), reused, ms);
    return library;
}

auto Library::Record(const std::filesystem::path& path, double frameMs, const std::string& error) -> bool
{
    auto it = m_byId.find(IdForPath(path));
    if (it == m_byId.end())
        return false;
    auto& preset = m_items[it->second];
    const bool broken = !error.empty();
    if (preset.broken == broken && preset.error == error && std::abs(preset.frameMs - frameMs) < 0.5)
        return false;
    preset.broken = broken;
    preset.error = error;
    if (!broken)
        preset.frameMs = frameMs;
    return true;
}

auto Library::Categories(const std::set<std::string>& types) const -> std::vector<Category>
{
    std::map<std::string, Category> byName;
    for (const auto& preset : m_items)
    {
        if (!types.empty() && types.count(preset.type) == 0)
            continue;
        auto& category = byName[preset.category];
        category.name = preset.category;
        category.count++;
        if (!preset.subcategory.empty())
            category.subcategories[preset.subcategory]++;
    }
    std::vector<Category> categories;
    for (auto& [name, category] : byName)
        categories.push_back(std::move(category));
    return categories;
}

auto Search(const Library& library, const Query& query, const Marks& marks) -> std::vector<int>
{
    // Split the text into lowercase words; every word must match.
    std::vector<std::string> words;
    std::istringstream stream(ToLower(query.text));
    for (std::string word; stream >> word;)
        words.push_back(word);

    auto marked = [](const std::set<std::string>* set, const std::string& id) { return set != nullptr && set->count(id) > 0; };
    std::vector<int> result;
    const auto& presets = library.Items();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i)
    {
        const auto& preset = presets[static_cast<size_t>(i)];
        if (!query.types.empty() && query.types.count(preset.type) == 0)
            continue;
        if (!query.folder.empty() && preset.id.compare(0, query.folder.size() + 1, query.folder + "/") != 0)
            continue;
        if (!query.category.empty() && preset.category != query.category)
            continue;
        if (!query.subcategory.empty() && preset.subcategory != query.subcategory)
            continue;
        if (query.favouritesOnly && !marked(marks.favourites, preset.id))
            continue;
        if (query.recentOnly && (marks.recent == nullptr || marks.recent->When(preset.id) == 0))
            continue;
        if (query.inShowOnly && !marked(marks.inShow, preset.id))
            continue;
        if (query.hideBroken && preset.broken)
            continue;
        bool matches = true;
        for (const auto& word : words)
        {
            if (preset.searchText.find(word) == std::string::npos)
            {
                matches = false;
                break;
            }
        }
        if (matches)
            result.push_back(i);
    }
    if (query.recentOnly)
    {
        std::stable_sort(result.begin(), result.end(), [&](int a, int b) {
            return marks.recent->When(presets[static_cast<size_t>(a)].id) > marks.recent->When(presets[static_cast<size_t>(b)].id);
        });
    }
    return result;
}

auto Search(const Library& library, const Query& query, const std::set<std::string>& favourites) -> std::vector<int>
{
    return Search(library, query, Marks{&favourites});
}

auto ShowFiles(const model::Performance& performance) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;

    for (const auto& scene : performance.scenes)
    {
        for (const auto& node : scene.graph.nodes)
            files.push_back(PresetOrShaderOf(node));

        std::ranges::move(model::VideoFilesOf(scene.graph), std::back_inserter(files));
        std::ranges::move(model::ImageFilesOf(scene.graph), std::back_inserter(files));
    }

    std::erase_if(files, [](const std::filesystem::path& file) { return file.empty(); });
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    return files;
}

auto InThisShow(const Library& library, const std::vector<std::filesystem::path>& files) -> std::vector<ShowFile>
{
    const auto types = MediaTypes();
    std::vector<ShowFile> result;
    for (const auto& file : files)
    {
        ShowFile entry;
        entry.path = file;
        entry.id = IdForFile(file);
        entry.item = library.Find(entry.id);
        if (entry.item != nullptr)
            entry.type = entry.item->type;
        else if (const MediaType* type = TypeOfFile(file, types))
            entry.type = type->id;
        entry.missing = !files::StatusOf(file).isThere;
        result.push_back(std::move(entry));
    }
    return result;
}

auto AvailableTextures(const std::vector<std::filesystem::path>& folders) -> std::set<std::string>
{
    std::set<std::string> names;
    for (const auto& folder : folders)
    {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
        {
            const auto extension = ToLower(it->path().extension().string());
            if (extension == ".jpg" || extension == ".jpeg" || extension == ".png" || extension == ".bmp" || extension == ".tga" || extension == ".dds")
                names.insert(ToLower(it->path().stem().string()));
        }
    }
    return names;
}

auto MissingTextures(const PresetInfo& preset, const std::set<std::string>& available) -> std::vector<std::string>
{
    std::vector<std::string> missing;
    for (const auto& texture : preset.textures)
    {
        if (available.count(texture) == 0)
            missing.push_back(texture);
    }
    return missing;
}

auto Favourites::Load(const std::filesystem::path& file) -> bool
{
    std::ifstream in(file);
    if (!in)
        return false;
    try
    {
        const json root = json::parse(in);
        m_ids.clear();
        for (const auto& id : root.value("favourites", std::vector<std::string>()))
            m_ids.insert(id);
        return true;
    }
    catch (const json::exception&)
    {
        return false;
    }
}

auto Favourites::Save(const std::filesystem::path& file) const -> std::string
{
    json root;
    root["favourites"] = std::vector<std::string>(m_ids.begin(), m_ids.end());
    return WriteAtomically(file, root.dump(2) + "\n");
}

void Favourites::Toggle(const std::string& id)
{
    if (!m_ids.erase(id))
        m_ids.insert(id);
}

auto Favourites::MigrateRelativeIds(const std::filesystem::path& folder) -> bool
{
    if (folder.empty())
        return false;
    std::set<std::string> migrated;
    for (const auto& id : m_ids)
        migrated.insert(std::filesystem::path(id).is_absolute() ? id : IdForFile(folder / id));
    const bool changed = migrated != m_ids;
    m_ids = std::move(migrated);
    return changed;
}

auto RecentlyUsed::Load(const std::filesystem::path& file) -> bool
{
    std::ifstream in(file);
    if (!in)
        return false;
    try
    {
        m_times = json::parse(in).value("recent", std::map<std::string, int64_t>());
        return true;
    }
    catch (const json::exception&)
    {
        return false;
    }
}

auto RecentlyUsed::Save(const std::filesystem::path& file) const -> std::string
{
    json root;
    root["recent"] = m_times;
    return WriteAtomically(file, root.dump(2) + "\n");
}

void RecentlyUsed::Use(const std::string& id, int64_t when)
{
    m_times[id] = when;
    if (m_times.size() > kMax)
        m_times.erase(std::min_element(m_times.begin(), m_times.end(), [](const auto& a, const auto& b) { return a.second < b.second; }));
}

auto RecentlyUsed::When(const std::string& id) const -> int64_t
{
    auto it = m_times.find(id);
    return it == m_times.end() ? 0 : it->second;
}

Indexer::~Indexer()
{
    if (m_thread.joinable())
        m_thread.join();
}

void Indexer::Start(const std::vector<std::filesystem::path>& folders, const Library& previous)
{
    if (m_running.load())
        return;

    if (m_thread.joinable())
        m_thread.join();

    m_running = true;
    m_progress = 0;
    m_thread = std::thread([this, folders, previous, types = MediaTypes()] {
        profiler::NameThisThread("Library indexer");
        std::unique_ptr<Library> library;

        profiler::RunInZone("Library: scan folders", [&] {
            Library scanned = Library::Scan(folders, previous, &m_progress, types);
            library = std::make_unique<Library>(std::move(scanned));
        });

        std::lock_guard<std::mutex> lock(m_mutex);
        m_result = std::move(library);
        m_running = false;
    });
}

auto Indexer::TakeResult() -> std::unique_ptr<Library>
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::move(m_result);
}

} // namespace gv::library
