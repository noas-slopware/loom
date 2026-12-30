#include "FeatureTexts2.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <format>
#include <map>

namespace loom::daemon2::features {

using loom::base::jget;
using loom::base::jint;
using loom::base::Json;
using loom::base::jstr;
using loom::intern2::Value;
using loom::intern2::ValueList;
using loom::intern2::ValueMap;

namespace {

Json part(const std::string &text, bool strong) { return Json{{"text", text}, {"strong", strong}}; }

std::vector<std::string> stringsOf(const Json &list)
{
    std::vector<std::string> out;
    if (list.is_array())
        for (const Json &v : list)
            if (v.is_string() && !v.get<std::string>().empty())
                out.push_back(v.get<std::string>());
    return out;
}

std::string counted(int n, const char *one, const char *many) { return std::format("{} {}", n, n == 1 ? one : many); }

const Value &member(const ValueMap &m, const char *name)
{
    static const Value none;
    const auto it = m.find(name);
    return it == m.end() ? none : it->second;
}

} // namespace

// ---- Continue Listening --------------------------------------------------------------------------------------------------

Json continueLine(const Json &session)
{
    const Json &line = jget(session, "line");
    std::string form = jstr(line, "form");
    std::vector<std::string> names = stringsOf(jget(line, "names"));
    if (form.empty() || names.empty()) {   // a Core that leaves the wording to the client: two of the artists
        names = stringsOf(jget(session, "lineArtists"));
        form = names.size() > 2 ? "withMore" : "with";
        if (names.size() > 2)
            names.resize(2);
    }
    if (names.empty())
        return Json::array();
    if (form == "radio")
        return Json::array({part(names[0], true), part(" Radio", false)});
    const bool more = form == "withMore" || form == "andMore";
    Json out = Json::array({part("With ", false)});
    for (size_t i = 0; i < names.size(); ++i) {
        if (i)
            out.push_back(part(", ", false));
        out.push_back(part(names[i], true));
    }
    if (more)
        out.push_back(part(names.size() > 1 ? ", and more" : " and more", false));
    return out;
}

std::string plainLine(const Json &parts)
{
    std::string out;
    if (parts.is_array())
        for (const Json &p : parts)
            out += jstr(p, "text");
    return out;
}

bool continueIsRadio(const Json &session)
{
    const std::string stands = jstr(session, "standsFor");
    return stands.empty() ? jstr(session, "kind") == "radio" : stands == "radio";
}

std::string continueCount(const Json &session)
{
    // A radio an artist started keeps the count: its line says "<artist> Radio" already.
    if (jstr(session, "kind") == "radio" && jstr(jget(session, "radioSeed"), "type") != "playArtist") {
        const std::string title = jstr(session, "title");
        return title.empty() ? std::string("Roon Radio") : title + " Radio";
    }
    const Json &ids = jget(session, "trackIds");
    const int left = std::max(0, int(ids.is_array() ? ids.size() : 0) - jint(session, "playedCount"));
    return counted(left, "track left", "tracks left");
}

double continueProgress(const Json &session)
{
    const Json &ids = jget(session, "trackIds");
    if (!ids.is_array() || ids.empty())
        return 0;
    return std::clamp(double(jint(session, "playedCount")) / double(ids.size()), 0.0, 1.0);
}

std::optional<uint64_t> tinyId(const std::string &text)
{
    const std::vector<std::string> parts = loom::base::split(text, ':', false);
    if (parts.size() != 3)
        return std::nullopt;
    const auto n = loom::base::parseUInt64(parts[2]);
    return n && *n ? n : std::nullopt;
}

std::optional<uint64_t> dotnetBinaryOf(const std::string &iso)
{
    std::tm tm{};
    int read = 0;
    if (std::sscanf(iso.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d%n", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec, &read) != 6
        || read < 19)
        return std::nullopt;
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    size_t at = size_t(read);
    int64_t fraction = 0;
    if (at < iso.size() && iso[at] == '.') {
        int digits = 0;
        for (++at; at < iso.size() && iso[at] >= '0' && iso[at] <= '9'; ++at)
            if (digits < 7) {
                fraction = fraction * 10 + (iso[at] - '0');
                ++digits;
            }
        for (; digits < 7; ++digits)
            fraction *= 10;
    }
    int64_t offset = 0;
    if (const std::string zone = iso.substr(at); !zone.empty() && zone != "Z") {
        int h = 0, m = 0;
        if ((zone[0] != '+' && zone[0] != '-') || std::sscanf(zone.c_str() + 1, "%2d:%2d", &h, &m) != 2)
            return std::nullopt;
        offset = (zone[0] == '-' ? -1 : 1) * (h * 3600 + m * 60);
    }
    const int64_t ticks = (int64_t(timegm(&tm)) - offset) * 10000000LL + loom::base::kDotnetEpochTicks + fraction;
    return uint64_t(ticks) | (uint64_t(1) << 62);   // DateTimeKind.Utc
}

// ---- Copy edits to another version ---------------------------------------------------------------------------------------

std::string copiedEditsText(const std::vector<std::string> &members)
{
    static const std::map<std::string, std::string> names{
        {"PerformedBy", "artist"}, {"MainPerformers", "main performers"}, {"PerformanceGrouping", "performance grouping"},
        {"LastFirstPerformedBySortKey", "artist sort name"}, {"OriginalReleaseDate", "original release date"},
        {"RecordingStartDate", "recording start date"}, {"RecordingEndDate", "recording end date"}, {"Type", "album type"},
        {"ContainsExplicitContent", "explicit content"}, {"IsPick", "pick"}, {"IsCompilation", "compilation"}, {"IsLive", "live"},
        {"IsBootleg", "bootleg"}};
    std::vector<std::string> labels;
    for (const std::string &m : members) {
        const auto it = names.find(m);
        const std::string label = it == names.end() ? loom::base::toLowerAscii(m) : it->second;
        if (std::find(labels.begin(), labels.end(), label) == labels.end())
            labels.push_back(label);
    }
    if (labels.empty())
        return "There were no edits to copy: this version has no edits that the other version does not already have.";
    return "Edits copied: " + loom::base::join(labels, ", ");
}

// ---- Library maintenance -------------------------------------------------------------------------------------------------

Json maintenanceLists(const ValueMap &info, const InlineList &listOf)
{
    struct Kind {
        const char *key, *member, *other, *one, *many, *detail, *row;
        int category;   // LibraryMaintenanceCategory
    };
    static const std::array<Kind, 3> kinds{{
        {"deleted", "DeletedTrackCount", "DeletedOtherFileCount", "Clean up 1 deleted file", "Clean up {} deleted files",
         "These files have been deleted via Roon, from the filesystem, or removed from a streaming service.", "deleted", 1},
        {"unconfigured", "UnconfiguredStorageTrackCount", "UnconfiguredStorageOtherFileCount",
         "Clean up 1 file that is not associated with a storage location", "Clean up {} files that are not associated with a storage location",
         "These files are unavailable because the storage location that they were associated with no longer exists.",
         "not associated with a storage location", 2},
        {"disabled", "DisabledStorageTrackCount", "DisabledStorageOtherFileCount",
         "Clean up 1 file that is associated with disabled storage locations",
         "Clean up {} files that are associated with disabled storage locations",
         "These files are unavailable because the storage location or account that they were associated with is disabled.",
         "on a disabled storage location", 3},
    }};
    Json rows = Json::array();
    for (const Kind &k : kinds) {
        const int count = member(info, k.member).toInt();
        const int other = std::clamp(member(info, k.other).toInt(), 0, count);   // part of the count: images and PDFs
        const int tracks = count - other;
        std::string split;
        if (other > 0) {
            const std::string files = counted(other, "image or PDF", "images or PDFs");
            split = tracks ? counted(tracks, "track", "tracks") + ", " + files : files + ", no tracks";
        }
        rows.push_back(Json{{"key", k.key}, {"count", count}, {"detail", k.detail}, {"split", split},
                            {"label", count == 1 ? std::string(k.one) : loom::base::replaceAll(k.many, "{}", std::to_string(count))}});
    }
    Json list = Json::array();
    for (const Value &a : listOf(member(info, "Albums"), true)) {
        const Kind *kind = nullptr;
        for (const Kind &k : kinds)
            if (k.category == a.get("Category").toInt())
                kind = &k;
        if (!kind)
            continue;
        const std::string title = a.get("AlbumTitle").toString(), artist = a.get("AlbumArtist").toString();
        const int tracks = a.get("TrackCount").toInt();
        std::vector<std::string> titles;
        for (const Value &t : listOf(a.get("TrackTitles"), false))
            titles.push_back(t.toString());
        const int more = std::max(0, tracks - int(titles.size()));
        list.push_back(Json{{"key", kind->key}, {"title", title.empty() ? std::string("Unknown album") : title},
                            {"artist", artist.empty() ? std::string("Unknown artist") : artist},
                            {"text", std::string(kind->row) + (tracks > 0 ? " · " + counted(tracks, "track", "tracks") : std::string())},
                            {"tracks", titles}, {"more", more && !titles.empty() ? std::format("and {} more", more) : std::string()}});
    }
    std::string note;
    if (member(info, "AlbumsTruncated").toBool()) {
        const int limit = member(info, "AlbumsListLimit").toInt();
        note = limit > 0 ? std::format("Up to {} albums are listed for each row above.", limit) : std::string("Only part of the list is shown.");
        note += " Clean up library forgets every file in the rows you select, listed or not.";
    }
    return Json{{"rows", rows}, {"albums", list}, {"note", note}};
}

// ---- Storage problems ----------------------------------------------------------------------------------------------------

StorageProblem storageProblem(const Value &i)
{
    StorageProblem p;
    p.key = i.get("IssueKey").toString();
    p.kind = i.get("Kind").toInt();
    p.critical = i.get("Tier").toInt() == 1;
    p.internal = i.get("IsInternalDrive").toBool();
    p.label = i.get("Label").toString();
    p.vendor = i.get("Vendor").toString();
    p.model = i.get("Model").toString();
    p.fsType = i.get("FsType").toString();
    p.readOnlyReason = i.get("ReadOnlyReason").toInt();
    p.snoozed = i.get("IsSnoozed").toBool();
    return p;
}

Json storageProblemRow(const StorageProblem &p)
{
    static const std::array<const char *, 7> kinds{"driveFailing", "driveMountFailed", "driveRepairFailed", "driveRepairNeedsDecision",
                                                   "driveReadOnly", "internalStorageLow", "driveUnsupportedFormat"};
    const std::string kind = p.kind >= 0 && p.kind < int(kinds.size()) ? kinds[size_t(p.kind)] : "other";
    const bool low = kind == "internalStorageLow";
    std::string drive = !p.label.empty() ? p.label
                      : !p.vendor.empty() && !p.model.empty() ? p.vendor + " " + p.model
                      : !p.model.empty() ? p.model : p.vendor;
    if (drive.empty())
        drive = low ? "Internal storage" : p.internal ? "Internal drive" : "USB drive";
    std::string text;
    if (kind == "driveFailing") {
        text = "This drive is reporting a hardware problem. You may want to back up your data. See Roon OS Storage settings for details.";
    } else if (kind == "driveMountFailed") {
        text = "Roon OS can't access this drive. Try Check & repair in Roon OS Storage settings, or connect the drive to a computer to recover its files.";
    } else if (kind == "driveRepairFailed") {
        text = "Roon OS couldn't repair this drive. Connect the drive to a computer to recover its files. See Roon OS Storage settings for details.";
    } else if (kind == "driveRepairNeedsDecision") {
        text = "Check & repair needs your decision before it can continue. See Roon OS Storage settings.";
    } else if (kind == "driveReadOnly") {
        if (p.readOnlyReason == 3)
            text = "Check & repair couldn't fully fix this drive, so it's read-only. Music on it still plays. Copy your files off it before "
                   "trying anything else. See Roon OS Storage settings.";
        else
            text = std::string("This drive is read-only. ")
                 + (p.readOnlyReason == 1 ? "This usually happens when a drive is unplugged without ejecting it. " : "")
                 + "Music on it still plays, but files can't be added or removed, and backups to it will fail. Run Check & repair in Roon OS "
                   "Storage settings.";
    } else if (kind == "driveUnsupportedFormat") {
        static const std::map<std::string, std::string> systems{{"hfsplus", "HFS+"}, {"hfs", "HFS"}, {"apfs", "APFS"}, {"btrfs", "Btrfs"}, {"xfs", "XFS"}};
        const auto it = systems.find(p.fsType);
        const std::string fs = it == systems.end() ? p.fsType : it->second;
        text = "This drive uses a format Roon OS can't read" + (fs.empty() ? std::string() : " (" + fs + ")")
             + ". Copy its files off on a computer, then reformat it as exFAT or NTFS.";
    } else if (low) {
        text = std::string("The disk that holds the Roon database is ") + (p.critical ? "almost full" : "running low on space")
             + ". Free up space on that disk.";
    } else {
        text = "See Roon OS Storage settings for details.";
    }
    return Json{{"key", p.key}, {"kind", kind}, {"severity", p.critical ? "error" : "warning"}, {"drive", drive},
                {"title", low ? drive + " is almost out of storage space" : std::string("There's a problem with a drive")},
                {"text", text}, {"snoozed", p.snoozed}};
}

} // namespace loom::daemon2::features
