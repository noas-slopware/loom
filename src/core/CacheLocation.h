#pragma once
// Loom's own cache folder (covers and portraits: <here>/art-v2). Normally QStandardPaths::CacheLocation (~/.cache/Loom);
// a test run (base/TestIsolation.h) points it at its throwaway tree through LOOM_TEST_CACHE_DIR, so screenshots and mocks
// never fill or empty the user's cache. Only Loom's own folder moves: fonts, themes and the shell's colours stay where the
// user has them.
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>

namespace loom {
inline QString cacheLocation()
{
    const QString test = qEnvironmentVariable("LOOM_TEST_CACHE_DIR");
    return test.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) : test;
}
} // namespace loom
