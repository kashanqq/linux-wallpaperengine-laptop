#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace WallpaperEngine::Render::Drivers::Detectors {
/**
 * What is known about the windows that may cover the wallpaper, as reported by the compositor.
 */
class WindowStates {
public:
    struct Window {
	bool horizontal = false; ///< Maximized horizontally.
	bool vertical = false; ///< Maximized vertically.
	bool fullscreen = false;
	std::string appId {};
	int pid = 0;
    };

    /** Which windows count as covering */
    struct Policy {
	bool fullscreen = true;
	bool maximized = false;
	bool onlyActive = false;
	std::vector<std::string> ignoredAppIds {};
    };

    /** Stores a report, which also makes the window the active one */
    void update (const std::string& key, const Window& window);
    void clear ();

    [[nodiscard]] bool covers (const Policy& policy) const;

    [[nodiscard]] std::string serialize () const;
    /** Adds the windows from a serialize() result, skipping anything unreadable */
    void restore (const std::string& saved);
    /** Forgets windows whose process is gone, their closing may have gone unheard */
    void prune (const std::function<bool (int pid)>& isAlive);

private:
    std::unordered_map<std::string, Window> m_windows;
    std::string m_activeKey;
};
} // namespace WallpaperEngine::Render::Drivers::Detectors
