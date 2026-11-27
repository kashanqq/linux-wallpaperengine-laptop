#pragma once

#include "WallpaperEngine/Application/ApplicationContext.h"

#include <string>

namespace WallpaperEngine::Render::Drivers::Detectors {
class FullScreenDetector {
public:
    explicit FullScreenDetector (Application::ApplicationContext& appContext);
    virtual ~FullScreenDetector () = default;

    /**
     * @return If anything is fullscreen
     */
    [[nodiscard]] virtual bool anythingFullscreen () const;
    /**
     * @return If a window is truly fullscreen (not merely maximized). Used by --unload-on-fullscreen,
     * detectors that can't tell never report it
     */
    [[nodiscard]] virtual bool coveredByFullscreen () const { return false; }
    /**
     * @return The detector's knowledge about windows, to hand over to a re-executed process
     */
    [[nodiscard]] virtual std::string saveState () const { return {}; }
    virtual void restoreState (const std::string& state) { }
    /**
     * Restarts the fullscreen detector, specially useful if there's any resources tied to the output driver
     */
    virtual void reset ();
    /**
     * @return The application context using this detector
     */
    [[nodiscard]] Application::ApplicationContext& getApplicationContext () const;

private:
    Application::ApplicationContext& m_applicationContext;
};
} // namespace WallpaperEngine::Render::Drivers::Detectors