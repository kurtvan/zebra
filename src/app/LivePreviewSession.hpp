#pragma once

// One run of the live web preview, from switching it on to switching it off: publishes the scene
// being edited to its server (io/LivePreviewServer.hpp) as it changes. AppLivePreview.cpp starts
// it, and hands it the show once a frame.

#include "io/LivePreviewServer.hpp"
#include "model/Document.hpp"
#include "model/LivePreview.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gv::app {

class LivePreviewSession
{
public:
    using TimePoint = std::chrono::steady_clock::time_point;

    /// A slider moves every frame; pages get its place about seven times a second.
    static constexpr auto kPublishInterval = std::chrono::milliseconds(150);

    explicit LivePreviewSession(std::unique_ptr<io::LivePreviewServer> server);

    /// Publishes scene `scene` of `document` if it isn't what was published last, unless that was
    /// under kPublishInterval ago (then a later call does). An index of no scene keeps the last
    /// one on show. Call once a frame.
    void PublishWhenChanged(const model::Document& document, int scene, TimePoint now);

    /// Another show was opened: its revisions start again, so publish whatever the last was.
    void ForgetDocument();

    /// See LivePreviewServer::StopListening. Then destroy the session off the frame loop.
    void StopListening();

    /// The page's address on this Mac.
    auto Address() const -> std::string;

    /// Its address on other devices, if the server answers them; empty if this Mac has none.
    auto NetworkAddress() const -> std::string;

    /// What the web player can't draw of the scene being served, a sentence each.
    auto Refusals() const -> const std::vector<std::string>&;

    /// Asks the server for scene.json, as a browser would: true if it has a scene in it. Blocks,
    /// so only for smoke runs and tests.
    auto ServesItsScene() const -> bool;

private:
    std::unique_ptr<io::LivePreviewServer> m_server;
    model::LiveFeed m_feed;
    std::vector<std::string> m_refusals;
    TimePoint m_publishedAt{};
    uint64_t m_publishedRevision{0};
    std::string m_publishedScene; //!< Its id; empty: publish whatever comes next.
};

} // namespace gv::app
