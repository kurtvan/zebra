#pragma once

#include "model/Graph.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace gv::model {
struct Performance;
}

namespace gv::library {

/// The built-in media types (MediaType::id).
inline constexpr const char* kPresetType = "preset";
inline constexpr const char* kVideoType = "video";
inline constexpr const char* kShaderType = "shader";

/// One file in the library index: a preset, a video, a shader, or any other registered media type.
struct MediaItem
{
    std::string id;       //!< Its absolute path with '/' separators (library folder + relative), so it's unique across folders.
    std::string type;     //!< Its MediaType::id.
    std::string relative; //!< Path within its library folder; its first two folders are the category and subcategory.
    std::string category;
    std::string subcategory;
    std::string author;
    std::string name;
    int64_t modified{0}; //!< File modification time (for incremental re-indexing).
    uint64_t size{0};
    std::vector<std::string> textures; //!< Image textures the preset samples (see ExtractTextureNames).
    double seconds{0.0};               //!< Videos: length in seconds; 0 if unknown.
    std::string kind;                  //!< Shaders: "generator", "filter" or "transition".

    // Learned while playing (engine measurements), kept across launches.
    bool broken{false};
    std::string error;
    double frameMs{0.0}; //!< Measured render time per frame; 0 if never measured.

    std::string searchText; //!< Lowercase name + author + tags, for search. Not saved.
    bool missing{false};    //!< Not saved: a file of the open show that isn't there (see OutsideItems).
};
using PresetInfo = MediaItem;

/// A kind of file the library indexes. Adding a type is one entry: RegisterMediaType with its indexer.
struct MediaType
{
    std::string id;                      //!< Stored in MediaItem::type, e.g. "video".
    std::string label;                   //!< Plural, for the artist: "Videos".
    std::vector<std::string> extensions; //!< Lowercase, with the dot: ".mov".
    model::NodeType node{model::NodeType::MilkdropPreset}; //!< What dropping one on the canvas creates.
    /// Fills in what the file itself says (author, per-type facts) on the scanning thread. Before it runs, the
    /// item has its id, type, relative path, size, and the category, author and name its path gives.
    std::function<void(const std::filesystem::path& file, MediaItem& item)> index;
};

/// The registered media types: presets, videos and shaders, plus any registered since.
auto MediaTypes() -> std::vector<MediaType>;
/// Adds `type`, or replaces the one with its id.
void RegisterMediaType(MediaType type);
void UnregisterMediaType(const std::string& id);
/// The type (in `types`) whose extensions `file` has, or nullptr.
auto TypeOfFile(const std::filesystem::path& file, const std::vector<MediaType>& types) -> const MediaType*;

/// The library id of any file: its normalized path with '/' separators.
auto IdForFile(const std::filesystem::path& file) -> std::string;

/// The folders the library scans: the user's, then `builtIn` (the shaders shipped with the app)
/// if it's there and not already one of them. A build without it scans just the user's.
auto FoldersToScan(const std::vector<std::filesystem::path>& userFolders,
                   const std::filesystem::path& builtIn) -> std::vector<std::filesystem::path>;

/// The indexed library: every registered media type in a list of folders. Load/save, scanning, search.
class Library
{
public:
    auto Folders() const -> const std::vector<std::filesystem::path>&
    {
        return m_folders;
    }
    /// Every item, sorted by type, then id.
    auto Items() const -> const std::vector<MediaItem>&
    {
        return m_items;
    }
    /// The presets: a run of Items().
    auto Presets() const -> std::span<const MediaItem>;
    auto Find(const std::string& id) const -> const MediaItem*;

    /// Id of an absolute path inside one of the folders, or empty.
    auto IdForPath(const std::filesystem::path& path) const -> std::string;
    auto PathForId(const std::string& id) const -> std::filesystem::path;

    /// Reads a saved index, upgrading one from the single preset folder. Returns false (and leaves the library
    /// empty) if it's missing or unreadable.
    auto Load(const std::filesystem::path& file) -> bool;
    auto Save(const std::filesystem::path& file) const -> std::string;

    /// Scans `folders` (blocking) for every type in `types`, reusing entries of `previous` whose file is
    /// unchanged. `progress` counts files.
    static auto Scan(const std::vector<std::filesystem::path>& folders, const Library& previous, std::atomic<int>* progress = nullptr,
                     const std::vector<MediaType>& types = MediaTypes()) -> Library;
    static auto Scan(const std::filesystem::path& folder, const Library& previous) -> Library
    {
        return Scan(std::vector<std::filesystem::path>{folder}, previous);
    }

    /// Records an engine measurement for the preset at `path`. Returns true if anything changed.
    auto Record(const std::filesystem::path& path, double frameMs, const std::string& error) -> bool;

    // --- Categories --------------------------------------------------------------------------

    struct Category
    {
        std::string name;
        int count{0};
        std::map<std::string, int> subcategories; //!< name -> count
    };
    /// The categories of the items of `types` (empty: all types).
    auto Categories(const std::set<std::string>& types = {}) const -> std::vector<Category>;

private:
    void Finish(); //!< Sorts, drops duplicates, builds search text and the id map.

    std::vector<std::filesystem::path> m_folders;
    std::vector<MediaItem> m_items;
    std::map<std::string, size_t> m_byId;
};

/// Which items to show.
struct Query
{
    std::string text;        //!< Words that must all appear in name, author or tags (case-insensitive).
    std::string category;    //!< Empty: all.
    std::string subcategory; //!< Empty: all in the category.
    bool favouritesOnly{false};
    bool hideBroken{false};
    std::set<std::string> types; //!< MediaType ids to show; empty: all.
    bool recentOnly{false};      //!< Only items added to a show before, most recent first.
    bool inShowOnly{false};      //!< Only the open show's files.
    std::string folder;          //!< A library folder's id: only its items. Empty: every folder.

    auto operator==(const Query&) const -> bool = default;
};

class RecentlyUsed;

/// What a Query's filters look at besides the items themselves.
struct Marks
{
    const std::set<std::string>* favourites{nullptr};
    const RecentlyUsed* recent{nullptr};
    const std::set<std::string>* inShow{nullptr}; //!< Ids of the open show's files.
};

/// Indices into library.Items() matching `query`, in library order (most recent first with recentOnly).
auto Search(const Library& library, const Query& query, const Marks& marks) -> std::vector<int>;
auto Search(const Library& library, const Query& query, const std::set<std::string>& favourites) -> std::vector<int>;

/// The files `performance` uses (presets, shaders, videos, images), each once.
auto ShowFiles(const model::Performance& performance) -> std::vector<std::filesystem::path>;

/// One file of the open show, for the "In this show" list.
struct ShowFile
{
    std::filesystem::path path;
    std::string id;
    std::string type;               //!< By its extension; empty if no registered type has it.
    const MediaItem* item{nullptr}; //!< Its library entry, if it's in a library folder.
    bool missing{false};            //!< The file isn't there.
};
auto InThisShow(const Library& library, const std::vector<std::filesystem::path>& files) -> std::vector<ShowFile>;

/// Lowercase file stems of the images in `folders` (recursively): the textures projectM can find.
auto AvailableTextures(const std::vector<std::filesystem::path>& folders) -> std::set<std::string>;

/// The textures `preset` needs that aren't in `available`.
auto MissingTextures(const PresetInfo& preset, const std::set<std::string>& available) -> std::vector<std::string>;

/// Favourite items, by id. Stored in favourites.json.
class Favourites
{
public:
    auto Load(const std::filesystem::path& file) -> bool;
    auto Save(const std::filesystem::path& file) const -> std::string;
    auto Contains(const std::string& id) const -> bool
    {
        return m_ids.count(id) > 0;
    }
    void Toggle(const std::string& id);
    auto Ids() const -> const std::set<std::string>&
    {
        return m_ids;
    }
    /// Turns ids saved before there were several folders (paths relative to the one preset folder) into ids.
    /// True if any changed.
    auto MigrateRelativeIds(const std::filesystem::path& folder) -> bool;

private:
    std::set<std::string> m_ids;
};

/// When items were last added to a show, by id. Stored in recent.json.
class RecentlyUsed
{
public:
    static constexpr size_t kMax = 200; //!< The oldest are forgotten beyond this.

    auto Load(const std::filesystem::path& file) -> bool;
    auto Save(const std::filesystem::path& file) const -> std::string;
    /// Records that `id` was added to a show at `when` (seconds since 1970).
    void Use(const std::string& id, int64_t when);
    /// When `id` was last used, or 0.
    auto When(const std::string& id) const -> int64_t;

private:
    std::map<std::string, int64_t> m_times;
};

/// Scans the library on a background thread.
class Indexer
{
public:
    ~Indexer();

    /// Starts scanning `folders` for the registered types, reusing what `previous` already knows. Ignored
    /// while a scan is running.
    void Start(const std::vector<std::filesystem::path>& folders, const Library& previous);
    auto Running() const -> bool
    {
        return m_running.load();
    }
    auto Progress() const -> int
    {
        return m_progress.load();
    }
    /// The finished scan, once (then empty until the next Start).
    auto TakeResult() -> std::unique_ptr<Library>;

private:
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<int> m_progress{0};
    std::mutex m_mutex;
    std::unique_ptr<Library> m_result;
};

} // namespace gv::library
