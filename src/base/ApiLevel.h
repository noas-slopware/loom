// The IPC API level loomd and every frontend are built for (header-only, no dependencies, so the Qt, GTK and Qt-free
// clients can all include it). Raise it whenever docs/ipc-protocol.md gains calls, props or fields a frontend relies on.
// loomd reports it in the hello reply (`apiLevel`); a frontend that finds an older loomd (a lower level, or none: a loomd
// from before this field counts as 1) warns that loomd needs an update.
#pragma once

namespace loom {

inline constexpr int kApiLevel = 2;

// The warning every frontend shows, in Loom's words.
inline constexpr const char *kOutdatedDaemonText = "loomd is older than this app expects. Update loomd and restart it.";

} // namespace loom
