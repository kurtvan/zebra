#pragma once

// The app's messages ("Could not open ..."): the list the Messages tab shows, how many of them
// haven't been seen, and the newest one for the status bar. Pure; ShellStatus.cpp draws it.

#include <algorithm>
#include <cstddef>
#include <deque>
#include <string>
#include <utility>

namespace gv::app {

class MessageLog
{
public:
    static constexpr size_t kMaxMessages = 200;
    static constexpr double kShownSeconds = 8.0; //!< How long the status bar shows a new one.

    void Add(std::string message)
    {
        m_messages.push_back(std::move(message));

        if (m_messages.size() > kMaxMessages)
            m_messages.pop_front();

        m_unread = std::min(m_unread + 1, static_cast<int>(m_messages.size()));
        m_newestAge = 0.0;
    }

    void AdvanceTime(double seconds)
    {
        m_newestAge += seconds;
    }

    /// The Messages tab is on screen.
    void MarkRead()
    {
        m_unread = 0;
    }

    auto All() const -> const std::deque<std::string>&
    {
        return m_messages;
    }

    auto Unread() const -> int
    {
        return m_unread;
    }

    /// The newest message while it's still new; else null.
    auto RecentMessage() const -> const std::string*
    {
        const bool isRecent = !m_messages.empty() && m_newestAge < kShownSeconds;
        return isRecent ? &m_messages.back() : nullptr;
    }

    /// The Messages tab's title, with the unread count. The window's id stays "Messages".
    auto TabTitle() const -> std::string
    {
        if (m_unread == 0)
            return "Messages";

        return "Messages (" + std::to_string(m_unread) + ")###Messages";
    }

private:
    std::deque<std::string> m_messages;
    int m_unread{0};
    double m_newestAge{0.0};
};

} // namespace gv::app
