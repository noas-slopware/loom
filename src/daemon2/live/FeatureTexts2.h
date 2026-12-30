// The words and small rules of the features the Core gained up to 2.76 (docs/ipc-protocol.md "Newer Core features"): Continue
// Listening, copying an album's edits, Library maintenance's lists, storage problems. Pure functions, no session.
#pragma once

#include "base/Json.h"

#include "roon2/intern/Value.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace loom::daemon2::features {

// ---- Continue Listening: the session document Transport::GetContinueListening answers ----
// The line under the title: [{text, strong}], names strong. "With A, B, and more" / "A Radio".
loom::base::Json continueLine(const loom::base::Json &session);
std::string plainLine(const loom::base::Json &parts);
std::string continueCount(const loom::base::Json &session);     // "12 tracks left", "1 track left", "Miles Davis Radio"
double continueProgress(const loom::base::Json &session);       // 0 to 1: what has played of it
bool continueIsRadio(const loom::base::Json &session);
// The number in Roon's short ids ("50:9:1234" -> 1234).
std::optional<uint64_t> tinyId(const std::string &text);
// .NET's round-trip time ("2026-12-29T21:04:05.1234567Z") as DateTime.ToBinary() of a UTC time, to the tick: the Core
// compares it with the session's own start.
std::optional<uint64_t> dotnetBinaryOf(const std::string &iso);

// ---- Copy edits to another version ----
std::string copiedEditsText(const std::vector<std::string> &members);   // the member names Library::CopyAlbumEdits answers

// ---- Library maintenance ----
// {rows: [{key, count, label, detail, split}], albums: [{key, title, text, tracks, more}], note} of a LibraryMaintenanceInfo;
// `listOf` reads the inline lists in it: (blob, of structs | of strings).
using InlineList = std::function<loom::intern2::ValueList(const loom::intern2::Value &blob, bool structs)>;
loom::base::Json maintenanceLists(const loom::intern2::ValueMap &info, const InlineList &listOf);

// ---- Storage problems ----
struct StorageProblem {
    std::string key;
    int kind = 0;            // StorageIssueKind: DriveFailing 0 ... DriveUnsupportedFormat 6
    bool critical = false;
    bool internal = false;
    std::string label, vendor, model, fsType;
    int readOnlyReason = 0;  // None 0, NotSafelyRemoved 1, Unwritable 2, RepairIncomplete 3
    bool snoozed = false;
};
StorageProblem storageProblem(const loom::intern2::Value &issue);
loom::base::Json storageProblemRow(const StorageProblem &p);   // {key, kind, severity, drive, title, text, snoozed}

} // namespace loom::daemon2::features
