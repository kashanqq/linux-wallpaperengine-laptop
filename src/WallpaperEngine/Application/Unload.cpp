#include "Unload.h"

#include "WallpaperEngine/Logging/Log.h"

#if defined(ENABLE_WAYLAND) && defined(ENABLE_KDE_EXPERIMENTAL_FEATURES)
#include "WallpaperEngine/Render/Drivers/Detectors/KDEWaylandFullScreenDetector.h"
#endif

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace WallpaperEngine::Application::Unload {
namespace {
    constexpr const char* WAIT_VARIABLE = "LWE_WAIT_WHILE_COVERED";
    constexpr const char* STATE_VARIABLE = "LWE_DETECTOR_STATE";
} // namespace

void reexecUnloaded (const Render::Drivers::Detectors::FullScreenDetector& detector) {
    std::ifstream file ("/proc/self/cmdline", std::ios::binary);
    std::string cmdline { std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char> () };
    std::vector<char*> argv;

    for (size_t start = 0; start < cmdline.size (); start = cmdline.find ('\0', start) + 1) {
	argv.push_back (cmdline.data () + start);
    }

    argv.push_back (nullptr);

    setenv (WAIT_VARIABLE, "1", 1);
    setenv (STATE_VARIABLE, detector.saveState ().c_str (), 1);

    sLog.out ("Fullscreen window detected, unloading the wallpaper");

    // anything left open (GPU devices, wayland, DBus) would keep its resources alive
    close_range (3, ~0U, CLOSE_RANGE_CLOEXEC);
    execv ("/proc/self/exe", argv.data ());

    unsetenv (WAIT_VARIABLE);
    unsetenv (STATE_VARIABLE);
    sLog.error ("Could not unload the wallpaper, only pausing it");
}

void waitWhileCovered (ApplicationContext& context) {
    if (std::getenv (WAIT_VARIABLE) == nullptr) {
	return;
    }

    unsetenv (WAIT_VARIABLE);

#if defined(ENABLE_WAYLAND) && defined(ENABLE_KDE_EXPERIMENTAL_FEATURES)
    Render::Drivers::Detectors::KDEWaylandFullScreenDetector detector (context);

    if (!detector.isInitialized ()) {
	return;
    }

    restoreDetectorState (detector);

    auto lastCovered = std::chrono::steady_clock::now ();

    // wait for a moment without fullscreen windows, so quick switches don't reload everything
    while (std::chrono::steady_clock::now () - lastCovered < std::chrono::seconds (1)) {
	if (detector.coveredByFullscreen ()) {
	    lastCovered = std::chrono::steady_clock::now ();
	}

	std::this_thread::sleep_for (std::chrono::milliseconds (200));
	detector.pruneDeadWindows ();
    }

    setenv (STATE_VARIABLE, detector.saveState ().c_str (), 1);
    sLog.out ("No fullscreen window anymore, loading the wallpaper again");
#endif
}

void restoreDetectorState (Render::Drivers::Detectors::FullScreenDetector& detector) {
    if (const char* state = std::getenv (STATE_VARIABLE); state != nullptr) {
	detector.restoreState (state);
    }
}
} // namespace WallpaperEngine::Application::Unload
