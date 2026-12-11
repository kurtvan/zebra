// Preset texture overrides on a lane: video drawn into an image a preset loaded (a Texture input),
// with a copy of the original image to put back when nothing draws into it any more.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

/// True if one of `branches` or `feeds` draws into the preset's texture `name`.
auto DrawsTexture(const std::vector<VideoBranch>& branches,
                  const std::vector<StepFeed>& feeds,
                  const std::string& name) -> bool
{
    const bool branchDraws =
        std::any_of(branches.begin(), branches.end(), [&](const VideoBranch& branch) {
            return branch.layer == model::PresetLayer::Texture && branch.textureName == name;
        });
    const bool feedDraws = std::any_of(feeds.begin(), feeds.end(), [&](const StepFeed& feed) {
        return feed.layer == model::PresetLayer::Texture && feed.textureName == name;
    });

    return branchDraws || feedDraws;
}

/// A framebuffer drawing into `texture`, or 0 if it isn't complete.
auto AttachedFbo(GLuint texture) -> GLuint
{
    GLuint fbo = 0;
    gl::GenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (complete)
        return fbo;

    gl::DeleteFramebuffers(1, &fbo);
    return 0;
}

/// An empty texture the size of a preset's image, to keep a copy of it in.
auto CreateBackupTexture(int width, int height) -> GLuint
{
    GLuint texture = 0;
    gl::GenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

} // namespace

void Lane::DeleteOverride(TextureOverride& override)
{
    if (override.fbo != 0)
        gl::DeleteFramebuffers(1, &override.fbo);

    if (override.backupFbo != 0)
        gl::DeleteFramebuffers(1, &override.backupFbo);

    if (override.backup != 0)
        gl::DeleteTextures(1, &override.backup);

    override = {};
}

void Lane::DeleteOverrides(TextureOverrides& overrides)
{
    for (auto& [name, override] : overrides)
        DeleteOverride(override);
}

auto Lane::FindOrCreateOverride(InstanceId id,
                                projectm_handle instance,
                                const std::string& name,
                                TextureOverrides& overrides) -> TextureOverride*
{
    const auto found = overrides.find(name);

    if (found != overrides.end())
    {
        const bool drawable = found->second.texture != 0;
        return drawable ? &found->second : nullptr;
    }

    TextureOverride& override = overrides[name];
    const bool created = CreateOverride(id, instance, name, override);

    return created ? &override : nullptr;
}

auto Lane::CreateOverride(InstanceId id,
                          projectm_handle instance,
                          const std::string& name,
                          TextureOverride& override) -> bool
{
    const auto instanceNumber = static_cast<unsigned long long>(id);
    uint32_t texture = 0;
    const bool presetHasTexture = projectm_get_preset_texture(instance, name.c_str(), &texture,
                                                              &override.width, &override.height);
    const bool hasImage = presetHasTexture && override.width > 0 && override.height > 0;

    if (!hasImage)
    {
        GV_LOG_WARN(kLogCategory,
                    "lane %d: instance %llu: the preset has no texture \"%s\" to put video into",
                    m_id, instanceNumber, name.c_str());
        override = {};
        return false;
    }

    override.texture = texture;
    override.fbo = AttachedFbo(texture);
    override.backup = CreateBackupTexture(override.width, override.height);
    override.backupFbo = AttachedFbo(override.backup);

    const bool drawable = override.fbo != 0 && override.backupFbo != 0;

    if (!drawable)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: instance %llu: texture \"%s\" can't be drawn into",
                    m_id, instanceNumber, name.c_str());
        DeleteOverride(override);
        return false;
    }

    const int width = override.width;
    const int height = override.height;
    Blit(override.fbo, width, height, override.backupFbo, width, height, false);
    GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: video replaces texture \"%s\" (%dx%d)", m_id,
                instanceNumber, name.c_str(), width, height);
    return true;
}

void Lane::RestoreTextures(InstanceId id,
                           const std::vector<VideoBranch>& branches,
                           const std::vector<StepFeed>& feeds,
                           TextureOverrides& overrides)
{
    for (auto it = overrides.begin(); it != overrides.end();)
    {
        const bool stillDrawn = DrawsTexture(branches, feeds, it->first);

        if (stillDrawn)
        {
            ++it;
            continue;
        }

        RestoreOriginalImage(id, it->first, it->second);
        DeleteOverride(it->second);
        it = overrides.erase(it);
    }
}

void Lane::RestoreOriginalImage(InstanceId id, const std::string& name, TextureOverride& override)
{
    if (override.texture == 0)
        return;

    const int width = override.width;
    const int height = override.height;
    Blit(override.backupFbo, width, height, override.fbo, width, height, false);
    GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: texture \"%s\" is the preset's image again",
                m_id, static_cast<unsigned long long>(id), name.c_str());
}

} // namespace gv::engine
