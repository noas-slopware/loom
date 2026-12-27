// The windows behind Preferences: folders of the Server, import settings, genre mappings, skipped files, backups,
// extensions, signing in, choosing a Roon Server and the first steps.
#pragma once

#include "FormRows.h"

namespace loom::macos9 {

// `entry` is the Core's only while the folders are held: whoever gets it calls releaseFolders() when it is done with it.
void chooseCoreFolder(bool dropbox, std::function<void(const std::string &entry, const std::string &path)> then);
void releaseFolders();
void storageOptions(const Json &location, const std::string &entry);   // entry: a new folder, {} for `location`
void addShare();
void importSettings();
void genreMappings();
void skippedFiles();
void backupSchedule(const Json &schedule);   // {}: a new one
void backupList(const std::string &location);
void authorizations();
void extensionSettings(const std::string &oid);
void signIn(const std::string &service);
void chooseServer();
void versionMismatch();                 // the Server and Loom can't talk; updates it from here
std::string updateText(const Json &updates);
void onboardingChanged();   // opens and closes the first steps

} // namespace loom::macos9
