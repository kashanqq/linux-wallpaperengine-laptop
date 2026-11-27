#include "KDEWaylandFullScreenDetector.h"

#include "WallpaperEngine/Logging/Log.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <string>

namespace WallpaperEngine::Render::Drivers::Detectors {

KDEWaylandFullScreenDetector::KDEWaylandFullScreenDetector (Application::ApplicationContext& appContext) :
    FullScreenDetector (appContext) {
    if (!initializeDBus ()) {
	sLog.out (
	    "KDE Wayland maximize detector could not initialize DBus. Falling back to the Wayland fullscreen detector"
	);
    }
}

KDEWaylandFullScreenDetector::~KDEWaylandFullScreenDetector () { stopDBus (); }

bool KDEWaylandFullScreenDetector::isRunningUnderKDE () {
    const char* desktopSession = std::getenv ("DESKTOP_SESSION");
    if (desktopSession != nullptr) {
	std::string_view session (desktopSession);
	if (session.find ("kde") != std::string_view::npos || session.find ("plasma") != std::string_view::npos) {
	    return true;
	}
    }

    const char* xdgDesktop = std::getenv ("XDG_SESSION_DESKTOP");
    if (xdgDesktop != nullptr && std::string_view (xdgDesktop) == "KDE") {
	return true;
    }

    const char* kdeSession = std::getenv ("KDE_FULL_SESSION");
    if (kdeSession != nullptr && std::string (kdeSession) == "true") {
	return true;
    }

    return false;
}

bool KDEWaylandFullScreenDetector::initializeDBus () {
    DBusError error;
    dbus_error_init (&error);

    m_connection = dbus_bus_get (DBUS_BUS_SESSION, &error);
    if (dbus_error_is_set (&error)) {
	sLog.error ("Failed to connect to the session DBus: ", error.message);
	dbus_error_free (&error);
	return false;
    }

    if (m_connection == nullptr) {
	sLog.error ("Failed to connect to the session DBus: unknown error");
	return false;
    }

    dbus_connection_set_exit_on_disconnect (m_connection, false);

    dbus_error_init (&error);
    const auto requestResult = dbus_bus_request_name (m_connection, kServiceName, DBUS_NAME_FLAG_DO_NOT_QUEUE, &error);

    if (dbus_error_is_set (&error)) {
	sLog.error ("Failed to request DBus service ", kServiceName, ": ", error.message);
	dbus_error_free (&error);
	dbus_connection_unref (m_connection);
	m_connection = nullptr;
	return false;
    }

    if (requestResult != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER
	&& requestResult != DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER) {
	sLog.error ("DBus service ", kServiceName, " is already owned by another process");
	dbus_connection_unref (m_connection);
	m_connection = nullptr;
	return false;
    }

    static constexpr DBusObjectPathVTable objectVTable = {
	.unregister_function = nullptr,
	.message_function = &KDEWaylandFullScreenDetector::handleMessage,
    };

    if (!dbus_connection_register_object_path (m_connection, kObjectPath, &objectVTable, this)) {
	sLog.error ("Failed to register DBus object path for KDE Wayland maximize detector");
	dbus_connection_unref (m_connection);
	m_connection = nullptr;
	return false;
    }

    // not fatal if these fail: the wallpaper then just stays paused while the desktop is shown
    dbus_bus_add_match (m_connection, "type='signal',interface='org.kde.KWin',member='showingDesktopChanged'", nullptr);
    dbus_connection_add_filter (m_connection, &KDEWaylandFullScreenDetector::handleSignal, this, nullptr);

    return true;
}

DBusHandlerResult
KDEWaylandFullScreenDetector::handleSignal (DBusConnection* connection, DBusMessage* message, void* userData) {
    dbus_bool_t showing = false;

    if (dbus_message_is_signal (message, "org.kde.KWin", "showingDesktopChanged")
	&& dbus_message_get_args (message, nullptr, DBUS_TYPE_BOOLEAN, &showing, DBUS_TYPE_INVALID)) {
	static_cast<KDEWaylandFullScreenDetector*> (userData)->m_showingDesktop = showing != false;
    }

    // other users of the shared connection may want it too
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void KDEWaylandFullScreenDetector::stopDBus () {
    if (m_connection != nullptr) {
	dbus_connection_remove_filter (m_connection, &KDEWaylandFullScreenDetector::handleSignal, this);
	dbus_connection_unregister_object_path (m_connection, kObjectPath);
	dbus_connection_unref (m_connection);
	m_connection = nullptr;
    }
}

DBusHandlerResult
KDEWaylandFullScreenDetector::handleMessage (DBusConnection* connection, DBusMessage* message, void* userData) {
    const auto detector = static_cast<KDEWaylandFullScreenDetector*> (userData);
    return detector->handleMessage (message);
}

DBusHandlerResult KDEWaylandFullScreenDetector::handleMessage (DBusMessage* message) {
    if (message == nullptr) {
	return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    if (dbus_message_get_type (message) != DBUS_MESSAGE_TYPE_METHOD_CALL) {
	return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    if (const auto* currentInterface = dbus_message_get_interface (message);
	currentInterface == nullptr || std::strcmp (currentInterface, kServiceName) != 0) {
	return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    return handleMethodCall (message) ? DBUS_HANDLER_RESULT_HANDLED : DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

bool KDEWaylandFullScreenDetector::handleMethodCall (DBusMessage* message) {
    const auto* member = dbus_message_get_member (message);
    if (member == nullptr) {
	return false;
    }

    if (std::strcmp (member, kMethodName) != 0) {
	return false;
    }

    DBusError error;
    dbus_error_init (&error);

    const char* windowKey = nullptr;
    const char* windowName = nullptr;
    const char* appId = nullptr;
    dbus_int32_t pid = 0;
    dbus_bool_t horizontal = false;
    dbus_bool_t vertical = false;
    dbus_bool_t fully = false;

    if (!dbus_message_get_args (
	    message, &error, DBUS_TYPE_STRING, &windowKey, DBUS_TYPE_STRING, &windowName, DBUS_TYPE_INT32, &pid,
	    DBUS_TYPE_STRING, &appId, DBUS_TYPE_BOOLEAN, &horizontal, DBUS_TYPE_BOOLEAN, &vertical, DBUS_TYPE_BOOLEAN,
	    &fully, DBUS_TYPE_INVALID
	)) {
	sLog.error ("Invalid KDE Wayland maximize DBus call: ", error.message);
	dbus_error_free (&error);
	return false;
    }

    m_windows.update (
	windowKey,
	{ .horizontal = horizontal != false,
	  .vertical = vertical != false,
	  .fullscreen = fully != false,
	  .appId = appId,
	  .pid = pid }
    );

    if (m_connection != nullptr) {
	DBusMessage* reply = dbus_message_new_method_return (message);
	if (reply != nullptr) {
	    dbus_connection_send (m_connection, reply, nullptr);
	    dbus_message_unref (reply);
	}
    }

    return true;
}

void KDEWaylandFullScreenDetector::dispatch () const {
    if (m_connection != nullptr) {
	const bool connected = dbus_connection_read_write (m_connection, 0);

	while (dbus_connection_dispatch (m_connection) == DBUS_DISPATCH_DATA_REMAINS) { }

	if (!connected) {
	    sLog.error ("DBus connection dropped unexpectedly");
	    m_windows.clear ();
	    dbus_connection_remove_filter (
		m_connection, &KDEWaylandFullScreenDetector::handleSignal,
		const_cast<KDEWaylandFullScreenDetector*> (this)
	    );
	    dbus_connection_unregister_object_path (m_connection, kObjectPath);
	    dbus_connection_unref (m_connection);
	    m_connection = nullptr;
	}
    }
}

bool KDEWaylandFullScreenDetector::anythingFullscreen () const {
    this->dispatch ();
    return this->anyWindowCovers (true);
}

bool KDEWaylandFullScreenDetector::coveredByFullscreen () const {
    this->dispatch ();
    return this->anyWindowCovers (false);
}

std::string KDEWaylandFullScreenDetector::saveState () const { return m_windows.serialize (); }

void KDEWaylandFullScreenDetector::restoreState (const std::string& saved) {
    m_windows.restore (saved);
    this->pruneDeadWindows ();
}

void KDEWaylandFullScreenDetector::pruneDeadWindows () {
    m_windows.prune ([] (int pid) { return kill (pid, 0) == 0 || errno != ESRCH; });
}

bool KDEWaylandFullScreenDetector::anyWindowCovers (const bool countMaximized) const {
    const auto& settings = getApplicationContext ().settings.render;

    if (m_showingDesktop) {
	return false;
    }

    return m_windows.covers (
	{ .fullscreen = settings.pauseOnFullscreen,
	  .maximized = countMaximized && settings.pauseOnMaximized,
	  .onlyActive = settings.pauseOnFullscreenOnlyWhenActive,
	  .ignoredAppIds = settings.fullscreenPauseIgnoreAppIds }
    );
}

bool KDEWaylandFullScreenDetector::isInitialized () const { return m_connection != nullptr; }

void KDEWaylandFullScreenDetector::reset () { m_windows.clear (); }

} // namespace WallpaperEngine::Render::Drivers::Detectors