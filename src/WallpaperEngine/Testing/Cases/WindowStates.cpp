#include <catch2/catch_test_macros.hpp>

#include "WallpaperEngine/Render/Drivers/Detectors/WindowStates.h"

using WallpaperEngine::Render::Drivers::Detectors::WindowStates;

namespace {
const WindowStates::Window FULLSCREEN { .fullscreen = true, .appId = "org.example.Game", .pid = 100 };
const WindowStates::Window MAXIMIZED { .horizontal = true, .vertical = true, .appId = "editor", .pid = 200 };
const WindowStates::Window NORMAL { .appId = "terminal", .pid = 300 };
} // namespace

TEST_CASE ("Nothing covers the wallpaper without windows") {
    CHECK_FALSE (WindowStates {}.covers ({ .fullscreen = true, .maximized = true }));
}

TEST_CASE ("Fullscreen and maximized windows are told apart") {
    WindowStates states;
    states.update ("a", MAXIMIZED);

    CHECK_FALSE (states.covers ({}));
    CHECK (states.covers ({ .maximized = true }));

    states.update ("b", FULLSCREEN);

    CHECK (states.covers ({}));
    CHECK_FALSE (states.covers ({ .fullscreen = false }));
}

TEST_CASE ("A window maximized in one direction only does not cover") {
    WindowStates states;
    states.update ("a", { .horizontal = true });

    CHECK_FALSE (states.covers ({ .maximized = true }));
}

TEST_CASE ("A window stops covering once restored, minimized or closed") {
    WindowStates states;
    states.update ("a", FULLSCREEN);
    states.update ("a", NORMAL);

    CHECK_FALSE (states.covers ({}));
}

TEST_CASE ("Ignored app ids match case-insensitively by substring") {
    WindowStates states;
    states.update ("a", FULLSCREEN);

    CHECK_FALSE (states.covers ({ .ignoredAppIds = { "game" } }));
    CHECK (states.covers ({ .ignoredAppIds = { "", "browser" } }));
}

TEST_CASE ("Only the last reported window counts when asked for the active one") {
    WindowStates states;
    states.update ("a", FULLSCREEN);
    states.update ("b", NORMAL);

    CHECK (states.covers ({}));
    CHECK_FALSE (states.covers ({ .onlyActive = true }));

    states.update ("a", FULLSCREEN);

    CHECK (states.covers ({ .onlyActive = true }));
}

TEST_CASE ("Window states survive being handed to another process") {
    WindowStates original;
    original.update ("{a}", { .fullscreen = true, .appId = "name with spaces", .pid = 100 });
    original.update ("{b}", { .horizontal = true, .vertical = true, .pid = 200 });

    WindowStates restored;
    restored.restore (original.serialize ());

    CHECK (restored.covers ({}));
    CHECK (restored.covers ({ .fullscreen = false, .maximized = true }));
    CHECK_FALSE (restored.covers ({ .ignoredAppIds = { "with spaces" } }));
    // {b} was reported last and is only maximized
    CHECK_FALSE (restored.covers ({ .onlyActive = true }));

    // closing keeps working on restored windows
    restored.update ("{a}", NORMAL);
    CHECK_FALSE (restored.covers ({}));
}

TEST_CASE ("Unreadable saved state is skipped") {
    WindowStates states;

    states.restore ("");
    states.restore ("active\ngarbage\n\nkey\tx\ty\n");

    CHECK_FALSE (states.covers ({ .maximized = true }));
}

TEST_CASE ("Windows of processes that are gone are forgotten") {
    WindowStates states;
    states.update ("a", FULLSCREEN);
    states.update ("b", MAXIMIZED);
    states.update ("c", { .fullscreen = true, .appId = "unknown-pid" });

    states.prune ([] (int pid) { return pid != FULLSCREEN.pid; });

    CHECK (states.covers ({ .fullscreen = false, .maximized = true }));
    CHECK_FALSE (states.covers ({ .ignoredAppIds = { "unknown-pid" } }));
    // a window without a known pid is kept
    CHECK (states.covers ({}));
}
