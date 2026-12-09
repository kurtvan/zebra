// Preset texture overrides on a lane: video drawn into an image a preset loaded (a Texture input), with
// a copy of the original image to put back when nothing draws into it any more.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

auto DrawsTexture(const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds, const std::string& name) -> bool
{
    return std::any_of(branches.begin(), branches.end(), [&](const VideoBranch& branch) {
               return branch.layer == model::PresetLayer::Texture && branch.textureName == name;
           }) ||
           std::any_of(feeds.begin(), feeds.end(), [&](const StepFeed& feed) { return feed.layer == model::PresetLayer::Texture && feed.textureName == name; });
}

auto AttachedFbo(GLuint texture) -> GLuint
{
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete)
    {
        glDeleteFramebuffers(1, &fbo);
        return 0;
    }
    return fbo;
}

} // namespace

void Lane::DeleteOverride(TextureOverride& override)
{
    if (override.fbo != 0)
        glDeleteFramebuffers(1, &override.fbo);
    if (override.backupFbo != 0)
        glDeleteFramebuffers(1, &override.backupFbo);
    if (override.backup != 0)
        glDeleteTextures(1, &override.backup);
    override = {};
}

auto Lane::Override(InstanceId id, projectm_handle instance, const std::string& name, TextureOverrides& overrides) -> TextureOverride*
{
    if (auto it = overrides.find(name); it != overrides.end())
        return it->second.texture != 0 ? &it->second : nullptr;

    TextureOverride& override = overrides[name];
    uint32_t texture = 0;
    if (!projectm_get_preset_texture(instance, name.c_str(), &texture, &override.width, &override.height) || override.width <= 0 ||
        override.height <= 0)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: instance %llu: the preset has no texture \"%s\" to put video into", m_id,
                    static_cast<unsigned long long>(id), name.c_str());
        override = {};
        return nullptr;
    }
    override.texture = texture;
    override.fbo = AttachedFbo(texture);
    glGenTextures(1, &override.backup);
    glBindTexture(GL_TEXTURE_2D, override.backup);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, override.width, override.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    override.backupFbo = AttachedFbo(override.backup);
    if (override.fbo == 0 || override.backupFbo == 0)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: instance %llu: texture \"%s\" can't be drawn into", m_id, static_cast<unsigned long long>(id),
                    name.c_str());
        DeleteOverride(override);
        return nullptr;
    }
    Blit(override.fbo, override.width, override.height, override.backupFbo, override.width, override.height, false);
    GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: video replaces texture \"%s\" (%dx%d)", m_id, static_cast<unsigned long long>(id),
                name.c_str(), override.width, override.height);
    return &override;
}

void Lane::RestoreTextures(InstanceId id, const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds,
                           TextureOverrides& overrides)
{
    for (auto it = overrides.begin(); it != overrides.end();)
    {
        if (DrawsTexture(branches, feeds, it->first))
        {
            ++it;
            continue;
        }
        TextureOverride& override = it->second;
        if (override.texture != 0)
        {
            Blit(override.backupFbo, override.width, override.height, override.fbo, override.width, override.height, false);
            GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: texture \"%s\" is the preset's image again", m_id,
                        static_cast<unsigned long long>(id), it->first.c_str());
        }
        DeleteOverride(override);
        it = overrides.erase(it);
    }
}

} // namespace gv::engine
