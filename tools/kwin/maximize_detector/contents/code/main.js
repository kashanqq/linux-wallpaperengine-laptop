// Based on https://github.com/LS-FCEFyN/Maximize-Detector (GPLv2, revision c32951f).
// Changed to report maximized and fullscreen separately, so that the engine only
// pauses on maximized windows when --maximized-pause is given.
//
// OnWindowChanged(key, caption, pid, appId, maximizedH, maximizedV, fullscreen)
"use strict";

const SERVICE = "org.linuxwallpaperengine.WaylandDetector";
const PATH = "/org/linuxwallpaperengine/WaylandDetector";
const MODE_VERTICAL = 1;
const MODE_HORIZONTAL = 2;

// one sender per tracked window
const senders = new Map();

// a window on another virtual desktop or activity does not cover the wallpaper
const isElsewhere = (window) =>
    (window.desktops.length > 0 && !window.desktops.includes(workspace.currentDesktop))
    || (window.activities.length > 0 && !window.activities.includes(workspace.currentActivity));

const connectWindow = (window) => {
    if (window.specialWindow) return;

    const key = String(window.internalId);
    // maximizeMode can still be stale when maximizedAboutToChange fires
    let pendingMode = null;

    const send = (gone = false) => {
        // KWin keeps maximizeMode and fullScreen while a window is minimized
        const hidden = gone || window.minimized || isElsewhere(window);
        const mode = hidden ? 0 : (pendingMode ?? window.maximizeMode);

        callDBus(
            SERVICE, PATH, SERVICE, "OnWindowChanged",
            key, String(window.caption), window.pid,
            String(window.desktopFileName || window.resourceClass || ""),
            (mode & MODE_HORIZONTAL) !== 0, (mode & MODE_VERTICAL) !== 0,
            !hidden && window.fullScreen
        );
    };

    senders.set(key, send);

    window.maximizedAboutToChange.connect((mode) => {
        pendingMode = mode;
        send();
    });
    window.maximizedChanged.connect(() => {
        pendingMode = null;
        send();
    });
    window.fullScreenChanged.connect(() => send());
    window.minimizedChanged.connect(() => send());
    window.desktopsChanged.connect(() => send());
    window.activitiesChanged.connect(() => send());
    window.closed.connect(() => {
        send(true);
        senders.delete(key);
    });

    send();
};

workspace.windowList().forEach(connectWindow);
workspace.windowAdded.connect(connectWindow);
// resent on every activation, so an engine started later catches up
workspace.windowActivated.connect((window) => {
    if (window) senders.get(String(window.internalId))?.();
});

// switching desktops or activities changes which windows are in front of the wallpaper
const sendAll = () => {
    senders.forEach((send) => send());
    // the engine treats the last report as the active window (--fullscreen-pause-only-active)
    if (workspace.activeWindow) senders.get(String(workspace.activeWindow.internalId))?.();
};
workspace.currentDesktopChanged.connect(sendAll);
workspace.currentActivityChanged.connect(sendAll);
