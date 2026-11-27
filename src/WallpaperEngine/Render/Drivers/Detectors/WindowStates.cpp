#include "WindowStates.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace WallpaperEngine::Render::Drivers::Detectors {
namespace {
    std::string lower (std::string value) {
	std::ranges::transform (value, value.begin (), [] (unsigned char c) { return std::tolower (c); });
	return value;
    }
} // namespace

void WindowStates::update (const std::string& key, const Window& window) {
    // forget windows that have nothing to report (restored, minimized or closed)
    if (!window.horizontal && !window.vertical && !window.fullscreen) {
	this->m_windows.erase (key);
    } else {
	this->m_windows.insert_or_assign (key, window);
    }

    if (!key.empty ()) {
	this->m_activeKey = key;
    }
}

void WindowStates::clear () {
    this->m_windows.clear ();
    this->m_activeKey.clear ();
}

bool WindowStates::covers (const Policy& policy) const {
    const auto relevant = [&policy] (const Window& window) {
	const bool fullscreen = policy.fullscreen && window.fullscreen;
	const bool maximized = policy.maximized && window.horizontal && window.vertical;

	if (!fullscreen && !maximized) {
	    return false;
	}

	const auto appId = lower (window.appId);

	return appId.empty () || std::ranges::none_of (policy.ignoredAppIds, [&appId] (const std::string& ignored) {
		   return !ignored.empty () && appId.find (lower (ignored)) != std::string::npos;
	       });
    };

    if (policy.onlyActive) {
	const auto active = this->m_windows.find (this->m_activeKey);
	return active != this->m_windows.end () && relevant (active->second);
    }

    return std::ranges::any_of (this->m_windows, [&relevant] (const auto& entry) { return relevant (entry.second); });
}

std::string WindowStates::serialize () const {
    std::ostringstream out;

    out << this->m_activeKey << '\n';

    for (const auto& [key, window] : this->m_windows) {
	out << key << '\t' << window.horizontal << '\t' << window.vertical << '\t' << window.fullscreen << '\t'
	    << window.pid << '\t' << window.appId << '\n';
    }

    return out.str ();
}

void WindowStates::restore (const std::string& saved) {
    std::istringstream in (saved);
    std::string line;

    std::getline (in, this->m_activeKey);

    while (std::getline (in, line)) {
	std::istringstream fields (line);
	std::string key;
	Window window;

	if (!std::getline (fields, key, '\t')
	    || !(fields >> window.horizontal >> window.vertical >> window.fullscreen >> window.pid)) {
	    continue;
	}

	fields.ignore ();
	std::getline (fields, window.appId);

	this->m_windows.insert_or_assign (key, window);
    }
}

void WindowStates::prune (const std::function<bool (int)>& isAlive) {
    std::erase_if (this->m_windows, [&isAlive] (const auto& entry) {
	return entry.second.pid > 0 && !isAlive (entry.second.pid);
    });
}
} // namespace WallpaperEngine::Render::Drivers::Detectors
