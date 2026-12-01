// Port of Roon's MusicTags (client RoonApp/Roon/MusicTags.cs, plus MusicTagsSettings, MusicTagsUtils, the MusicTagDelimiters,
// the Extensions.GetValues/AddNoDups helpers, Base.MultiDictionary<string,string>, Roon.NullDateValue and the bits of
// System.Sooid / System.DateTime it needs). It turns the raw tag list Roon's tag extractor returns for a file into the clean
// tag set (ToCleanTags) that the rest of Roon reads, with the same parsing rules, key names and order of operations.
//
// Everything here is text-in/text-out, pure standard C++20, UTF-8 in std::string. Where the C# is culture dependent it is
// ported with the invariant culture (see the comments in the .cpp for each place that differs for non-ASCII input).
//
// Errors: the C# lets a few exceptions escape the MusicTags constructor (Convert.ToInt32 on ITUNESPLAYCOUNT, Utils.ParseLong
// on the TIDAL/QOBUZ/KKBOX import dates, DateTime.FromBinary out of range, a blank ROONRADIOBAN value). Those are thrown here
// as ParseError from fromRawTags. Everything the C# swallows (try/catch) is swallowed here too.
#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom::daemon2::media {

// An ordered multi-map of tag name -> value, in the order the extractor produced it.
using TagList = std::vector<std::pair<std::string, std::string>>;

// A C# exception that escapes MusicTags' constructor (FormatException, OverflowException, ArgumentException,
// NullReferenceException).
struct ParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Base.MultiDictionary<string,string>: a Dictionary<string, CheapSet<string>> with the default (ordinal, case-sensitive) key
// comparer. A key holds its values in insertion order and does not de-duplicate them. Enumeration follows .NET's
// Dictionary<,> entry order: keys come in first-insertion order, and after a Remove the next new key reuses the freed slot
// (most recently freed first), exactly like the BCL dictionary does.
class MultiDict {
public:
    struct Group {
        std::string key;
        std::vector<std::string> values;
    };

    MultiDict() = default;
    explicit MultiDict(const TagList &tags);   // Add() each pair in order

    void add(const std::string &key, const std::string &value);       // Add
    void replace(const std::string &key, const std::string &value);   // Replace: Remove(key) then Add
    bool remove(const std::string &key);                               // Remove(K): drops the whole key
    void remove(const std::string &key, const std::string &value);     // Remove(K, V): first equal value; empty key goes away
    void clear();

    bool contains(const std::string &key) const;      // Contains: the key is present
    bool containsKey(const std::string &key) const;   // ContainsKey: TryGetValue succeeds (key present, first value non-null)
    const std::string &first(const std::string &key) const;                   // First: throws std::out_of_range when absent
    const std::string *tryGetValue(const std::string &key) const;            // TryGetValue: first value or nullptr
    const std::vector<std::string> &getValues(const std::string &key) const;  // GetValues(K): all values, empty when absent

    int count() const;       // Count: number of keys
    int valueCount() const;  // ValueCount: total number of values
    std::vector<std::string> keys() const;
    std::vector<Group> groups() const;  // the enumeration: one group per key, in Dictionary order
    TagList toTagList() const;          // flattened enumeration (key, value) in group order

private:
    struct Slot {
        std::string key;
        std::vector<std::string> values;
        bool live = false;
    };
    std::vector<Slot> slots_;
    std::vector<size_t> freeList_;  // freed slot indexes, most recent last (reused first)
    std::unordered_map<std::string, size_t> index_;  // key -> slot

    const Slot *find(const std::string &key) const;
    Slot *find(const std::string &key);
};

// System.DateTime as far as MusicTags touches it: 100ns ticks since 0001-01-01 plus the Kind.
struct DateTimeValue {
    enum class Kind { Unspecified, Utc, Local };
    int64_t ticks = 0;
    Kind kind = Kind::Unspecified;

    int year() const;
    int month() const;
    int day() const;
    int64_t toBinary() const;                       // DateTime.ToBinary()
    static DateTimeValue fromBinary(int64_t bin);    // DateTime.FromBinary(); throws ParseError when out of range
    std::string toRoundTripString() const;           // DateTime.ToString("o")
};

// Roon.NullDateValue: a date where month and day may be missing (0). HasValue is "year != 0".
struct NullDate {
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;

    NullDate() = default;
    explicit NullDate(int year);                          // NullDateValue(int year)
    NullDate(int year, int month);                        // NullDateValue(int year, int month)
    NullDate(int year, int month, int day);               // NullDateValue(int year, int month, int day)
    explicit NullDate(const DateTimeValue &d);            // NullDateValue(DateTime)

    bool hasValue() const { return year != 0; }
    int yearValue() const { return year; }                // NullDateValue.Year

    // NullDateValue.FromBinary(ulong): day | month<<8 | year<<16. Note this is NullDateValue's own binary form
    // (see ToBinary), not DateTime.ToBinary(); MusicTags uses DateTime.FromBinary for the import dates (DateTimeValue).
    static NullDate fromBinary(uint64_t bin);
    uint64_t toBinary() const;                            // NullDateValue.ToBinary: bit 63 | year<<16 | month<<8 | day
    std::string toTagString() const;                      // NullDateValue.ToTagString ("May 4 2021", "May 2021", "2021", "")
    // NullDateValue.ToDateTime() (start of the period). Throws std::invalid_argument (C# ArgumentException) when the
    // month/day/year is not a real date.
    DateTimeValue toDateTime() const;
    // What ToCleanTags writes for RELEASEDATE / ORIGINALRELEASEDATE: ToDateTime().ToShortDateString(). The C# result depends
    // on the current culture; this is the invariant-culture short date pattern, "MM/dd/yyyy". Throws like toDateTime().
    std::string toShortDateString() const;

    // MusicTags._TryParseDate: an empty NullDate (year 0) when it cannot parse. nullptr = C# null.
    static NullDate tryParseDate(const std::string *s);
    static NullDate tryParseDate(const std::optional<std::string> &s);
};

// System.Sooid: a type byte, a data type byte (0 string, 1 guid, 2 binary) and the payload.
struct Sooid {
    uint8_t type = 0;
    uint8_t dataType = 0;
    std::string payload;

    Sooid() = default;
    Sooid(uint8_t type, const std::string &s) : type(type), dataType(0), payload(s) {}   // Sooid(byte type, string s)
    std::string stringData() const { return payload; }                                  // StringData (string sooids)
    std::string encode() const;                                                         // Encode(): lower-case hex of type, datatype, payload
    // Sooid.Decode, minus the exception: nullopt where the C# throws.
    static std::optional<Sooid> tryDecode(const std::string &hex);
};

// MusicTagDelimiters.
inline const std::vector<std::string> &semiLineDelimiters() {
    static const std::vector<std::string> v{";", "\n"};
    return v;
}
inline const std::vector<std::string> &semiCommaLineDelimiters() {
    static const std::vector<std::string> v{";", ",", "\n"};
    return v;
}

// MusicTagsSettings (MusicTagsSettings.Default).
struct MusicTagsSettings {
    std::vector<std::string> artistDelimiters = semiLineDelimiters();
    std::vector<std::string> genreDelimiters = semiCommaLineDelimiters();
    static const MusicTagsSettings &defaults() {
        static const MusicTagsSettings d;
        return d;
    }
};

class MusicTags {
public:
    bool isMusic = true;
    bool isPodcast = false;
    bool isAudioBook = false;
    bool isRadioBan = false;
    std::optional<std::string> title;
    std::optional<std::string> album;
    std::optional<std::string> originalPath;
    NullDate releaseDate;
    std::optional<int> trackNumber;
    std::optional<int> trackCount;
    std::optional<int> trackNumberFromFilename;
    std::optional<int> mediaNumberFromFilename;
    std::optional<int> mediaNumber;
    std::optional<int> mediaCount;
    std::optional<int> length;
    std::optional<int> lengthMs;
    std::optional<std::string> albumArtist;
    std::optional<std::string> artist;
    std::optional<DateTimeValue> tidalImportDate;
    std::optional<DateTimeValue> qobuzImportDate;
    std::optional<DateTimeValue> kkboxImportDate;
    std::optional<DateTimeValue> itunesImportDate;
    std::optional<int> itunesPlayCount;
    std::optional<std::string> albumUid;
    std::optional<int> cdSectorLength;
    std::optional<int> cdTrackNumber;
    std::optional<int> cdTrackCount;
    std::optional<Sooid> tidalAlbumId;
    std::optional<Sooid> tidalTrackId;
    std::optional<Sooid> qobuzAlbumId;
    std::optional<Sooid> qobuzTrackId;
    std::optional<Sooid> kkboxAlbumId;
    std::optional<Sooid> kkboxTrackId;
    std::optional<std::string> trackRights;
    std::vector<std::string> userTags;
    std::optional<bool> isSingle;
    std::optional<bool> isLive;
    std::optional<bool> isBootleg;
    std::optional<bool> isCompilation;
    std::optional<bool> isExtendedPlay;
    std::optional<bool> isSoundtrack;
    std::vector<Sooid> imageFileKeys;
    std::vector<std::string> imageUrls;
    std::optional<int> formatDetectVersion;
    std::optional<std::string> format;
    std::optional<int> sampleRate;
    std::optional<int> mqaSampleRate;
    std::optional<int> bitsPerSample;
    std::optional<int> channels;
    std::optional<std::string> channelLayout;
    std::optional<int> bitRate;
    std::optional<int64_t> frameCount;
    std::optional<double> replayGainTrackGainDb;
    std::optional<double> replayGainTrackPeakLinear;
    std::optional<double> replayGainAlbumGainDb;
    std::optional<double> replayGainAlbumPeakLinear;
    std::optional<double> replayGainReferenceLoudnessLUFS;
    std::optional<std::string> comment;
    std::optional<std::string> version;
    std::optional<DateTimeValue> importDate;
    std::optional<std::string> work;
    std::optional<std::string> part;
    std::optional<std::string> section;
    std::optional<std::string> workId;
    std::optional<std::string> discSubtitle;
    std::optional<std::string> performanceLocation;
    NullDate performanceDate;
    NullDate performanceStartDate;
    NullDate performanceEndDate;
    std::optional<bool> isPrimaryVersion;
    std::vector<std::string> albumPerformers;
    std::vector<std::string> performers;
    std::vector<std::string> soloists;
    std::vector<std::string> conductors;
    std::vector<std::string> producers;
    std::vector<std::string> lyricists;
    std::vector<std::string> librettists;
    std::vector<std::string> vocalists;
    std::vector<std::string> remixedBy;
    std::vector<std::string> featuring;
    std::vector<std::string> djMixers;
    std::vector<std::string> mixers;
    std::vector<std::string> engineers;
    std::vector<std::string> arrangers;
    std::vector<std::string> composers;
    std::vector<std::string> ensembles;
    std::vector<std::string> orchestras;
    std::vector<std::string> authors;
    std::vector<std::string> writers;
    std::vector<std::pair<std::string, std::string>> personnel;
    std::vector<std::string> roonTrackTags;
    std::vector<std::string> roonAlbumTags;
    std::vector<std::string> genres;
    std::optional<std::string> productCode;
    std::optional<std::string> country;
    std::optional<std::string> isrc;
    std::vector<std::string> labels;
    std::optional<std::string> catalogNumber;
    NullDate originalReleaseDate;
    std::optional<std::string> lyrics;
    std::optional<std::string> syncedLyrics;
    std::optional<std::vector<int>> toc;
    std::optional<int> tocIndex;

    MusicTags() = default;  // MusicTags(MusicTagsSettings settings = null) with the default settings

    // The C# ctor MusicTags(MultiDictionary tags, string originalpath, settings), which passes normalizekeys: true: every
    // key is upper-cased, TXXX "[KEY]..." values are expanded into extra tags, then _ParseRawTags, _ParseCleanTags,
    // _FixMissingMediaTrackNumbers and the post-fixups run. An empty originalPath means C# null. (The IEnumerable<Tuple/
    // KeyValuePair> ctors pass normalizekeys: false but upper-case the keys themselves and skip TXXX; not ported here.)
    static MusicTags fromRawTags(const TagList &tags, const std::string &originalPath = {},
                                 const MusicTagsSettings &settings = MusicTagsSettings::defaults());

    // ToCleanTags(), key for key in the C# order, flattened (key, value) in the MultiDictionary enumeration order.
    TagList toCleanTags() const;
    MultiDict toCleanTagsDict() const;

    int bestEffortLengthMs() const;  // BestEffortLengthMs

private:
    MusicTagsSettings settings_;

    void parseRawTags(const MultiDict &rawtags);                                  // _ParseRawTags
    void parseCleanTags(const MultiDict &tags);                                   // _ParseCleanTags
    void fixMissingMediaTrackNumbers(const std::optional<std::string> &originalpath);  // _FixMissingMediaTrackNumbers
};

}  // namespace loom::daemon2::media
