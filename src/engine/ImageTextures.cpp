// Image nodes' textures: decoded on threads of their own, uploaded once, shared by every lane.

#include "engine/ImageTextures.hpp"

#include "common/metrics/GlObjects.hpp"

#include <chrono>

namespace gv::engine {

namespace {

/// A texture holding `image`, with mipmaps so a big picture shrinks smoothly.
auto UploadImage(const DecodedImage& image) -> GLuint
{
    GLuint texture = 0;
    gl::GenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, image.pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    // Other lanes' contexts see the texture once this one has sent its commands.
    glFlush();
    return texture;
}

} // namespace

ImageTextures::~ImageTextures() = default;

auto ImageTextures::TextureFor(const std::filesystem::path& path) -> Texture
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto found = m_entries.find(path);
    const bool failed = found != m_entries.end() && !found->second.error.empty();
    const bool isAnotherFile = failed && files::StatusOf(path) != found->second.asked;

    if (found == m_entries.end() || isAnotherFile)
    {
        Entry& entry = m_entries[path];
        entry = {.asked = files::StatusOf(path)};
        entry.decoding = std::async(std::launch::async, [path] { return DecodeImage(path); });
        return {};
    }

    TakeFinishedDecode(found->second);
    return found->second.texture;
}

void ImageTextures::TakeFinishedDecode(Entry& entry)
{
    if (!entry.decoding.valid())
        return;

    const bool finished =
        entry.decoding.wait_for(std::chrono::seconds(0)) == std::future_status::ready;

    if (!finished)
        return;

    const DecodedImage image = entry.decoding.get();

    if (!image.Ok())
    {
        entry.error = image.error;
        return;
    }

    entry.texture = {UploadImage(image), image.width, image.height};
}

auto ImageTextures::ErrorFor(const std::filesystem::path& path) const -> std::string
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto found = m_entries.find(path);
    return found != m_entries.end() ? found->second.error : std::string();
}

void ImageTextures::DeleteTextures()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    for (auto& [path, entry] : m_entries)
    {
        if (entry.texture.texture != 0)
            gl::DeleteTextures(1, &entry.texture.texture);
    }

    m_entries.clear(); // waits for any decode still running
}

} // namespace gv::engine
