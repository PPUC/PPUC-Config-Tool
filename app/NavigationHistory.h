#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ppucconfig::app {

// The toolbar's back and forward buttons, as in a web browser (after ColorizingDMD's
// CanvasHistory): the places the window showed, each a key of a tree item ("c:<id>" a
// component, "p:<page>" a page of the game's settings, "t:<kind>" a table). Noting a new place
// drops the ones ahead; going back or forward notes nothing.
class NavigationHistory {
public:
    static constexpr std::size_t kMaxPlaces = 100;
    using Exists = std::function<bool(const std::string&)>;

    // The place now shown; the same place again is ignored.
    void note(const std::string& place)
    {
        if (place.empty() || (!m_places.empty() && m_places[m_position] == place)) {
            return;
        }
        if (!m_places.empty()) {
            m_places.erase(m_places.begin() + static_cast<std::ptrdiff_t>(m_position) + 1,
                           m_places.end());
        }
        m_places.push_back(place);
        if (m_places.size() > kMaxPlaces) {
            m_places.erase(m_places.begin());
        }
        m_position = m_places.size() - 1;
    }

    void clear()
    {
        m_places.clear();
        m_position = 0;
    }

    [[nodiscard]] bool canGoBack() const { return !m_places.empty() && m_position > 0; }
    [[nodiscard]] bool canGoForward() const { return m_position + 1 < m_places.size(); }

    // The place to show; the history moves to it. Places that are gone (a deleted part) are
    // dropped on the way.
    std::optional<std::string> back(const Exists& exists) { return step(-1, exists); }
    std::optional<std::string> forward(const Exists& exists) { return step(1, exists); }

    [[nodiscard]] std::size_t size() const { return m_places.size(); }

private:
    std::optional<std::string> step(int direction, const Exists& exists)
    {
        while (direction < 0 ? canGoBack() : canGoForward()) {
            const std::size_t next = direction < 0 ? m_position - 1 : m_position + 1;
            if (exists(m_places[next])) {
                m_position = next;
                return m_places[next];
            }
            m_places.erase(m_places.begin() + static_cast<std::ptrdiff_t>(next));
            if (direction < 0) {
                --m_position;
            }
        }
        return std::nullopt;
    }

    std::vector<std::string> m_places;
    std::size_t m_position = 0;
};

} // namespace ppucconfig::app
