#include "X11FullScreenDetector.h"
#include "WallpaperEngine/Logging/Log.h"

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xrandr.h>

#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>

#include <cstdlib>
#include <string_view>

#include "WallpaperEngine/Render/Drivers/GLFWOpenGLDriver.h"
#include "WallpaperEngine/Render/Drivers/VideoFactories.h"

namespace WallpaperEngine::Render::Drivers::Detectors {
void CustomXIOErrorExitHandler (Display* dsp, void* userdata) {
    const auto context = static_cast<X11FullScreenDetector*> (userdata);

    sLog.debugerror ("Critical XServer error detected. Attempting to recover...");

    // refetch all the resources
    context->reset ();
}

int CustomXErrorHandler (Display* dpy, XErrorEvent* event) {
    sLog.debugerror ("Detected X error");

    return 0;
}

int CustomXIOErrorHandler (Display* dsp) {
    sLog.debugerror ("Detected X error");

    return 0;
}

X11FullScreenDetector::X11FullScreenDetector (Application::ApplicationContext& appContext, VideoDriver& driver) :
    FullScreenDetector (appContext), m_display (nullptr), m_root (0), m_driver (driver) {
    if (dynamic_cast<GLFWOpenGLDriver*> (&this->m_driver) == nullptr) {
	sLog.debug ("X11 FullScreen Detector initialized with a non-GLFW video driver (likely Wayland).");
    }

    // do not use previous handler, it might stop the app under weird circumstances
    // these handlers might be replaced by other X11-specific functionality, they
    // should only be used to ignore X11 errors and nothing else
    // so this doesn't affect functionality
    XSetErrorHandler (CustomXErrorHandler);
    XSetIOErrorHandler (CustomXIOErrorHandler);

    this->initialize ();
}

X11FullScreenDetector::~X11FullScreenDetector () { this->stop (); }

bool X11FullScreenDetector::anythingFullscreen () const {
    const auto& ctx = this->getApplicationContext ();

    Window ourWindow = None;
    Window parentWindow = None;

    if (auto* glfwDriver = dynamic_cast<GLFWOpenGLDriver*> (&this->m_driver)) {
	// our window only has an X id if GLFW itself is running on X11
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
	if (glfwGetPlatform () == GLFW_PLATFORM_X11)
#endif
	{
	    ourWindow = glfwGetX11Window (glfwDriver->getWindow ());
	}
    }

    if (ourWindow != None) {
	Window root, *schildren = nullptr;
	unsigned int num_children;

	if (XQueryTree (this->m_display, ourWindow, &root, &parentWindow, &schildren, &num_children) && schildren) {
	    XFree (schildren);
	}
    }

    // under XWayland the X input focus says nothing about native Wayland windows
    const char* sessionType = std::getenv ("XDG_SESSION_TYPE");
    const bool waylandSession = sessionType != nullptr && std::string_view (sessionType) == "wayland";

    if (ctx.settings.render.pauseOnUnfocused && !waylandSession) {
	Window focusWindow;
	int revertTo;
	XGetInputFocus (this->m_display, &focusWindow, &revertTo);

	if (focusWindow != None && focusWindow != PointerRoot && focusWindow != ourWindow && focusWindow != parentWindow
	    && focusWindow != this->m_root) {
	    return true;
	}
    }

    if (!ctx.settings.render.pauseOnFullscreen && !ctx.settings.render.pauseOnMaximized) {
	return false;
    }

    Atom netWmState = XInternAtom(this->m_display, "_NET_WM_STATE", False);
    Atom netWmStateFullscreen = XInternAtom(this->m_display, "_NET_WM_STATE_FULLSCREEN", False);
    Atom netWmStateMaximizedVert = XInternAtom (this->m_display, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    Atom netWmStateMaximizedHorz = XInternAtom (this->m_display, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    Atom netWmStateHidden = XInternAtom (this->m_display, "_NET_WM_STATE_HIDDEN", False);

    bool isFullscreen = false;
    Window root, parent, *children;
    unsigned int nchildren;

    if (!XQueryTree (this->m_display, this->m_root, &root, &parent, &children, &nchildren)) {
	return false;
    }

    for (unsigned int i = 0; i < nchildren; i++) {
	Window window = children[i];

	if (ourWindow != None && (window == ourWindow || window == parentWindow)) {
	    continue;
	}

	XWindowAttributes attr;
	if (XGetWindowAttributes (this->m_display, window, &attr) && attr.map_state == IsViewable) {
	    Atom actualType;
	    int actualFormat;
	    unsigned long nItems, bytesAfter;
	    unsigned char* data = nullptr;

	    if (XGetWindowProperty (
		    this->m_display, window, netWmState, 0, 1024, False, XA_ATOM, &actualType, &actualFormat, &nItems,
		    &bytesAfter, &data
		)
		== Success) {
		if (data) {
		    Atom* atoms = reinterpret_cast<Atom*> (data);
		    bool fullscreen = false, vertical = false, horizontal = false, hidden = false;

		    for (unsigned long j = 0; j < nItems; j++) {
			fullscreen |= atoms[j] == netWmStateFullscreen;
			vertical |= atoms[j] == netWmStateMaximizedVert;
			horizontal |= atoms[j] == netWmStateMaximizedHorz;
			hidden |= atoms[j] == netWmStateHidden;
		    }

		    if (!hidden
			&& ((ctx.settings.render.pauseOnFullscreen && fullscreen)
			    || (ctx.settings.render.pauseOnMaximized && vertical && horizontal))) {
			isFullscreen = true;
			sLog.debug ("X11 Detector: Found fullscreen or maximized window: ", window);
		    }
		    XFree (data);
		}
	    }
	}
	if (isFullscreen)
	    break;
    }

    XFree (children);
    return isFullscreen;
}

void X11FullScreenDetector::reset () {
    this->stop ();
    this->initialize ();
}

void X11FullScreenDetector::initialize () {
    this->m_display = XOpenDisplay (nullptr);

    // set the error handling to try and recover from X disconnections
#ifdef HAVE_XSETIOERROREXITHANDLER
    XSetIOErrorExitHandler (this->m_display, CustomXIOErrorExitHandler, this);
#endif /* HAVE_XSETIOERROREXITHANDLER */

    int xrandr_result, xrandr_error;

    if (!XRRQueryExtension (this->m_display, &xrandr_result, &xrandr_error)) {
	sLog.error ("XRandr is not present, fullscreen detection might not work");
	return;
    }

    this->m_root = DefaultRootWindow (this->m_display);
    XRRScreenResources* screenResources = XRRGetScreenResources (this->m_display, this->m_root);

    if (screenResources == nullptr) {
	sLog.error ("Cannot detect screen sizes using xrandr, fullscreen detection might not work");
	return;
    }

    for (int i = 0; i < screenResources->noutput; i++) {
	const XRROutputInfo* info = XRRGetOutputInfo (this->m_display, screenResources, screenResources->outputs[i]);

	// screen not in use, ignore it
	if (info == nullptr || info->connection != RR_Connected) {
	    continue;
	}

	XRRCrtcInfo* crtc = XRRGetCrtcInfo (this->m_display, screenResources, info->crtc);

	// screen not active, ignore it
	if (crtc == nullptr) {
	    continue;
	}

	// add the screen to the list of screens
	this->m_screens.emplace (std::string (info->name), glm::ivec4 (crtc->x, crtc->y, crtc->width, crtc->height));

	XRRFreeCrtcInfo (crtc);
    }

    XRRFreeScreenResources (screenResources);
}

void X11FullScreenDetector::stop () {
    if (this->m_display == nullptr) {
	return;
    }

    XCloseDisplay (this->m_display);
    this->m_display = nullptr;
}

__attribute__ ((constructor)) void registerX11FullscreenDetector () {
    sVideoFactories.registerFullscreenDetector (
	"x11", [] (ApplicationContext& context, VideoDriver& driver) -> std::unique_ptr<FullScreenDetector> {
	    return std::make_unique<X11FullScreenDetector> (context, driver);
	}
    );
}

} // namespace WallpaperEngine::Render::Drivers::Detectors
