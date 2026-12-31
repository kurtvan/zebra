// The node pictures' bookkeeping (NodePictures.hpp): asks, copies waiting for the GPU, the
// pictures shown and the textures free for the next copies.

#include "engine/NodePictures.hpp"

#include "common/metrics/GlObjects.hpp"
#include "engine/TargetStack.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

/// The editor may still be drawing a picture it was just given a newer one of.
constexpr auto kSpareGrace = std::chrono::milliseconds(250);

auto IsSignalled(GLsync fence) -> bool
{
    GLint status = GL_UNSIGNALED;
    glGetSynciv(fence, GL_SYNC_STATUS, 1, nullptr, &status);
    return status == GL_SIGNALED;
}

} // namespace

void NodePictures::Ask(const std::string& scene, const std::vector<PictureAsk>& asks)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (scene != m_askedScene)
        m_asks.clear();

    m_askedScene = scene;

    for (const PictureAsk& ask : asks)
        m_asks[ask.node] = ask;
}

auto NodePictures::TakeAsks(const std::string& scene, std::uint64_t instance) -> AskedPictures
{
    std::lock_guard<std::mutex> lock(m_mutex);
    AskedPictures asked{.show = m_show};

    if (scene != m_askedScene)
        return asked;

    const auto isForThisOne = [&](const PictureAsk& ask) {
        return ask.instance == 0 || instance == 0 || ask.instance == instance;
    };

    for (const auto& [node, ask] : m_asks)
    {
        if (isForThisOne(ask))
            asked.asks.push_back(ask);
    }

    std::erase_if(m_asks, [&](const auto& entry) { return isForThisOne(entry.second); });
    return asked;
}

auto NodePictures::TakeTexture() -> GLuint
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const bool hasSpare =
            !m_spares.empty() && Clock::now() - m_spares.front().since > kSpareGrace;

        if (hasSpare)
        {
            const GLuint texture = m_spares.front().texture;
            m_spares.pop_front();
            return texture;
        }
    }

    GLuint texture = 0;
    gl::GenTextures(1, &texture);
    SizeTexture(texture, kWidth, kHeight);
    return texture;
}

void NodePictures::Publish(const std::string& scene,
                           std::uint64_t show,
                           std::vector<CopiedPicture> copies,
                           GLsync fence)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (show == m_show)
    {
        m_copied.push_back({scene, std::move(copies), fence});
        return;
    }

    for (const CopiedPicture& copy : copies)
        Retire(copy.picture.texture);

    gl::DeleteSync(fence);
}

void NodePictures::ShowFinished()
{
    m_dots.TakeFinished();

    std::lock_guard<std::mutex> lock(m_mutex);

    while (!m_copied.empty() && IsSignalled(m_copied.front().fence))
    {
        Batch batch = std::move(m_copied.front());
        m_copied.pop_front();
        gl::DeleteSync(batch.fence);

        for (CopiedPicture& copy : batch.copies)
            Show(batch.scene, std::move(copy));
    }
}

void NodePictures::Show(const std::string& scene, CopiedPicture copy)
{
    Shown& shown = m_shown[{scene, copy.node}];
    Retire(shown.picture.texture);
    shown = {std::move(copy.picture), ++m_shownCount};

    if (m_shown.size() > kMostPictures)
        ForgetOldest();
}

void NodePictures::ForgetOldest()
{
    const auto oldest =
        std::ranges::min_element(m_shown, {}, [](const auto& entry) { return entry.second.order; });

    Retire(oldest->second.picture.texture);
    m_shown.erase(oldest);
}

void NodePictures::Retire(GLuint texture)
{
    if (texture != 0)
        m_spares.push_back({texture, Clock::now()});
}

auto NodePictures::Get(const std::string& scene, const std::string& node) const -> NodePicture
{
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto found = m_shown.find({scene, node});
    return found != m_shown.end() ? found->second.picture : NodePicture{};
}

void NodePictures::KeepOnly(const std::set<Key>& nodes)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    std::erase_if(m_shown, [&](const auto& entry) {
        const bool gone = !nodes.contains(entry.first);

        if (gone)
            Retire(entry.second.picture.texture);

        return gone;
    });
}

void NodePictures::StartNewShow()
{
    m_dots.StartNewShow();
    KeepOnly({});

    std::lock_guard<std::mutex> lock(m_mutex);
    m_show++;
    m_asks.clear();

    for (Batch& batch : m_copied)
    {
        for (const CopiedPicture& copy : batch.copies)
            Retire(copy.picture.texture);

        gl::DeleteSync(batch.fence);
    }

    m_copied.clear();
}

void NodePictures::DeleteTextures()
{
    StartNewShow();
    m_dots.DeleteBuffers();

    std::lock_guard<std::mutex> lock(m_mutex);

    for (const Spare& spare : m_spares)
        gl::DeleteTextures(1, &spare.texture);

    m_spares.clear();
}

} // namespace gv::engine
