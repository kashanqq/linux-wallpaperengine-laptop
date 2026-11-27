#pragma once

#ifdef ENABLE_WAYLAND
#ifdef ENABLE_KDE_EXPERIMENTAL_FEATURES

#include <dbus/dbus.h>
#include <string>

#include "FullScreenDetector.h"
#include "WindowStates.h"

namespace WallpaperEngine::Render::Drivers::Detectors {

/**
 * @brief KDE Plasma/KWin fullscreen and maximize detector using D-Bus.
 *
 * Registers itself as a D-Bus service on the session bus so that a companion
 * KWin script can call @c OnWindowChanged whenever a window's maximize or
 * fullscreen state changes. Incoming notifications are stored per-window and
 * queried by @c anythingFullscreen() to decide whether the wallpaper engine
 * should pause rendering.
 *
 * If D-Bus initialization fails, @c m_connection is left as @c nullptr and
 * the caller is expected to fall back to @c WaylandFullScreenDetector instead.
 *
 * @note Only compiled when @c ENABLE_WAYLAND and @c ENABLE_KDE_EXPERIMENTAL_FEATURES are defined.
 */
class KDEWaylandFullScreenDetector final : public FullScreenDetector {
public:
    explicit KDEWaylandFullScreenDetector (Application::ApplicationContext& appContext);

    /**
     * @brief Destructor. Releases the session-bus connection.
     */
    ~KDEWaylandFullScreenDetector () override;

    /**
     * @brief Returns @c true if any relevant window is currently fullscreen or
     *        fully maximized.
     *
     * Queries the window-state map populated by @c OnWindowChanged calls from
     * the KWin script. If no notifications have arrived (e.g. no window is
     * fullscreen, or no state has changed since startup), returns @c false.
     *
     * When @c pauseOnFullscreenOnlyWhenActive is set in the render settings,
     * only the most-recently-activated window is examined; otherwise all
     * tracked windows are checked.
     *
     * App IDs listed in @c fullscreenPauseIgnoreAppIds are excluded from
     * consideration (substring match).
     *
     * @return @c true if at least one non-ignored fully-maximized or
     *         fullscreen window exists under the current pause policy.
     */
    [[nodiscard]] bool anythingFullscreen () const override;

    [[nodiscard]] bool isInitialized () const;

    [[nodiscard]] bool coveredByFullscreen () const override;
    [[nodiscard]] std::string saveState () const override;
    /** Restores saved windows, leaving out those whose process is gone. */
    void restoreState (const std::string& state) override;
    /** Forgets windows whose process exited without a report. */
    void pruneDeadWindows ();

    /** @return @c true if the environment looks like a KDE Plasma session. */
    [[nodiscard]] static bool isRunningUnderKDE ();

    /**
     * @brief Clears all cached window states.
     *
     * After this call @c anythingFullscreen() will return @c false until the
     * next @c OnWindowChanged notification arrives.
     */
    void reset () override;

private:
    /**
     * @brief Static C-linkage trampoline required by the libdbus object-path vtable.
     *
     * Casts @p userData back to a @c KDEWaylandFullScreenDetector pointer and
     * delegates to the non-static overload.
     *
     * @param connection  The D-Bus connection that received the message.
     * @param message     The incoming D-Bus message.
     * @param userData    Pointer to the owning @c KDEWaylandFullScreenDetector instance.
     * @return @c DBUS_HANDLER_RESULT_HANDLED if the message was consumed,
     *         @c DBUS_HANDLER_RESULT_NOT_YET_HANDLED otherwise.
     */
    static DBusHandlerResult handleMessage (DBusConnection* connection, DBusMessage* message, void* userData);

    /**
     * @brief Instance-level message handler. Filters by message type and
     *        interface name before forwarding to @c handleMethodCall().
     *
     * @param message  The incoming D-Bus message.
     * @return @c DBUS_HANDLER_RESULT_HANDLED if the message was consumed,
     *         @c DBUS_HANDLER_RESULT_NOT_YET_HANDLED otherwise.
     */
    DBusHandlerResult handleMessage (DBusMessage* message);

    /**
     * @brief Connects to the session D-Bus, requests the service name, and
     *        registers the object path.
     *
     * @return @c true on success; @c false if any D-Bus operation fails, in
     *         which case the connection is released and @c m_connection is left
     *         as @c nullptr.
     */
    bool initializeDBus ();

    /**
     * @brief Releases the D-Bus connection.
     */
    void stopDBus ();

    /**
     * @brief Parses and handles an @c OnWindowChanged method-call message.
     *
     * Expected arguments:
     *   - @c STRING  windowKey
     *   - @c STRING  windowName
     *   - @c INT32   pid
     *   - @c STRING  appId
     *   - @c BOOLEAN horizontal
     *   - @c BOOLEAN vertical
     *   - @c BOOLEAN fully
     *
     * @param message  A D-Bus method-call message.
     * @return @c true if the message was successfully parsed and handled.
     */
    bool handleMethodCall (DBusMessage* message);

    /** @brief Processes everything queued on the D-Bus connection. */
    void dispatch () const;

    /** @brief Whether any window covers the wallpaper, optionally counting maximized ones. */
    [[nodiscard]] bool anyWindowCovers (bool countMaximized) const;

    /** @brief Tracks KWin's showingDesktopChanged signal. */
    static DBusHandlerResult handleSignal (DBusConnection* connection, DBusMessage* message, void* userData);

    /** @brief While KWin shows the desktop no window covers the wallpaper, whatever its state. */
    mutable bool m_showingDesktop = false;

    /** @brief Session D-Bus connection handle; @c nullptr if initialization failed. */
    mutable DBusConnection* m_connection = nullptr;

    /** @brief What the KWin script has reported. */
    mutable WindowStates m_windows;

    static constexpr const char* kServiceName = "org.linuxwallpaperengine.WaylandDetector";
    static constexpr const char* kObjectPath = "/org/linuxwallpaperengine/WaylandDetector";
    static constexpr const char* kMethodName = "OnWindowChanged";
};

} // namespace WallpaperEngine::Render::Drivers::Detectors
#endif /* ENABLE_KDE_EXPERIMENTAL_FEATURES */
#endif /* ENABLE_WAYLAND */