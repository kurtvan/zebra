#pragma once

// The Image nodes' pictures as GL textures, one per file, shared by every lane (their contexts
// share objects). A file is decoded on a thread of its own the first time a lane asks for it
// (engine/ImageFile), then uploaded once by the next lane that asks. VideoChain draws them.

#include "common/FileStatus.hpp"
#include "engine/ImageFile.hpp"

#include <OpenGL/gl3.h>

#include <filesystem>
#include <future>
#include <map>
#include <mutex>
#include <string>

namespace gv::engine {

/// The textures of the image files the engine's scenes show, by path. Thread-safe.
class ImageTextures
{
public:
    /// An uploaded image: GL_TEXTURE_2D, its top row at v = 0. A texture of 0: not ready yet, or
    /// the file can't be read.
    struct Texture {
        GLuint texture{0};
        int width{0};
        int height{0};
    };

    ImageTextures() = default;
    ~ImageTextures(); // waits for decodes still running; textures are DeleteTextures's
    ImageTextures(const ImageTextures&) = delete;
    auto operator=(const ImageTextures&) -> ImageTextures& = delete;

    /// `path`'s texture, on a GL thread whose context shares with the engine's. The first ask
    /// starts decoding it; once decoded, this uploads it. Until then, and for a file that can't
    /// be read, the texture is 0. A file that couldn't be read is tried again once it's another
    /// one, as when it was still being copied.
    auto TextureFor(const std::filesystem::path& path) -> Texture;

    /// Why `path` can't be shown ("file not found"), or "" while it's fine, loading, or not
    /// asked for yet.
    auto ErrorFor(const std::filesystem::path& path) const -> std::string;

    /// Frees every texture, on a GL thread whose context shares with the engine's. Later asks
    /// decode again.
    void DeleteTextures();

private:
    struct Entry {
        std::future<DecodedImage> decoding; //!< Valid until the decode is taken.
        Texture texture;
        std::string error;
        files::FileStatus asked; //!< The file's status when it was asked for.
    };

    /// Uploads `entry`'s decoded image (or keeps its error) if its decode has finished.
    static void TakeFinishedDecode(Entry& entry);

    mutable std::mutex m_mutex;
    std::map<std::filesystem::path, Entry> m_entries;
};

} // namespace gv::engine
