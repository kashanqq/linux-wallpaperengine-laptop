#pragma once

#include "WallpaperEngine/Application/ApplicationContext.h"
#include "WallpaperEngine/Render/Drivers/Detectors/FullScreenDetector.h"

namespace WallpaperEngine::Application::Unload {
/**
 * Replaces the process with a fresh copy of itself (same pid and command line, nothing loaded), which
 * waits in waitWhileCovered() until the fullscreen window is gone. Only returns on failure
 */
void reexecUnloaded (const Render::Drivers::Detectors::FullScreenDetector& detector);

/** In a process started by reexecUnloaded(), blocks until no window is fullscreen anymore */
void waitWhileCovered (ApplicationContext& context);

/** Hands the window states collected before to a newly created detector */
void restoreDetectorState (Render::Drivers::Detectors::FullScreenDetector& detector);
} // namespace WallpaperEngine::Application::Unload
