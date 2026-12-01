// Test runs (--screenshot, --dry-run, a mock loomd socket) never leave the sandbox: no browser, no portal file
// chooser, no other app. main.cpp sets LOOM_GTK_SANDBOX for them; whatever would launch something logs instead.
#pragma once

#include <glib.h>

#include <string>

namespace loom::gtk {

inline bool sandboxed() { return g_getenv("LOOM_GTK_SANDBOX") != nullptr; }
// Logs what a sandboxed run did not open; true when the caller must stop there.
inline bool sandboxBlocks(const std::string &what)
{
    if (!sandboxed())
        return false;
    g_printerr("sandbox: not opening %s\n", what.c_str());
    return true;
}

} // namespace loom::gtk
