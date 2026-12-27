#include "RoonMedia2.h"

#include "base/Strings.h"
#include "base/WebSocket.h"   // sha1
#ifdef LOOM_OS9
#include "base/os9/Syscalls.h"
#endif

#include <taglib/aifffile.h>
#include <taglib/attachedpictureframe.h>
#include <taglib/commentsframe.h>
#include <taglib/dsffile.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/flacproperties.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4coverart.h>
#include <taglib/mp4file.h>
#include <taglib/mp4item.h>
#include <taglib/mp4properties.h>
#include <taglib/mp4tag.h>
#include <taglib/mpegfile.h>
#include <taglib/textidentificationframe.h>
#include <taglib/unsynchronizedlyricsframe.h>
#include <taglib/vorbisfile.h>
#include <taglib/wavfile.h>
#include <taglib/wavproperties.h>
#include <taglib/aiffproperties.h>
#include <taglib/tbytevectorstream.h>
#include <taglib/xiphcomment.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace loom::daemon2::media {

using loom::base::toLowerAscii;
using loom::base::toUpperAscii;

namespace {

std::string extOf(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        return {};
    return toLowerAscii(path.substr(dot));
}

std::string baseNameNoExt(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

class Fd {
public:
    explicit Fd(const std::string &path) : m_fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC)) {}
    ~Fd()
    {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    bool ok() const { return m_fd >= 0; }
    int64_t size() const
    {
        struct stat st {};
        return ::fstat(m_fd, &st) == 0 ? int64_t(st.st_size) : -1;
    }
    bool readAt(int64_t off, size_t n, std::string &out) const
    {
        out.resize(n);
        size_t got = 0;
        while (got < n) {
            const ssize_t r = ::pread(m_fd, out.data() + got, n - got, off + int64_t(got));
            if (r <= 0)
                return false;
            got += size_t(r);
        }
        return true;
    }

private:
    int m_fd;
};

std::string le64(int64_t v)
{
    std::string s(8, '\0');
    for (int i = 0; i < 8; ++i)
        s[size_t(i)] = char((uint64_t(v) >> (8 * i)) & 0xff);
    return s;
}

Bytes sha1Bytes(std::string_view d)
{
    const auto h = loom::base::sha1(d);
    return Bytes(std::string(reinterpret_cast<const char *>(h.data()), h.size()));
}

// FileSignature.Get(Stream) over [offset, offset + length) of fd.
std::optional<Bytes> signatureOf(const Fd &fd, int64_t offset, int64_t length)
{
    constexpr int64_t c = 32768;
    std::string buf, part;
    if (length < 3 * c) {
        if (!fd.readAt(offset, size_t(length), buf))
            return std::nullopt;
    } else {
        if (!fd.readAt(offset, size_t(c), part))
            return std::nullopt;
        buf += part;
        // s.Seek((int)(length / 2)): the int cast wraps for files over 4 GiB, and a negative seek fails.
        const int32_t mid = int32_t(uint32_t(uint64_t(length / 2)));
        if (mid < 0 || !fd.readAt(offset + mid, size_t(c), part))
            return std::nullopt;
        buf += part;
        if (!fd.readAt(offset + length - c, size_t(c), part))
            return std::nullopt;
        buf += part;
    }
    buf += le64(length);
    return sha1Bytes(buf);
}

std::string hex(const Bytes &b) { return loom::base::toHex(b); }

uint32_t be32(const std::string &s, size_t p)
{
    return (uint32_t(uint8_t(s[p])) << 24) | (uint32_t(uint8_t(s[p + 1])) << 16) | (uint32_t(uint8_t(s[p + 2])) << 8) | uint32_t(uint8_t(s[p + 3]));
}
uint32_t le32(const std::string &s, size_t p)
{
    return uint32_t(uint8_t(s[p])) | (uint32_t(uint8_t(s[p + 1])) << 8) | (uint32_t(uint8_t(s[p + 2])) << 16) | (uint32_t(uint8_t(s[p + 3])) << 24);
}

// The audio region libroonmedia signs (verified on the sample files): FLAC frames after the metadata blocks;
// MP3 frames after the ID3v2 tag and the Xing / Info / VBRI frame, before an ID3v1 / APE tag; the WAV `data`
// payload; the AIFF `SSND` payload; the MP4 `mdat` payload. Nothing for Ogg (Roon gives no audio_signature).
std::optional<std::pair<int64_t, int64_t>> audioRegion(const Fd &fd, const std::string &ext)
{
    const int64_t size = fd.size();
    std::string h;
    if (size < 12)
        return std::nullopt;
    if (ext == ".flac") {
        if (!fd.readAt(0, 4, h) || h != "fLaC")
            return std::nullopt;
        int64_t p = 4;
        for (;;) {
            if (!fd.readAt(p, 4, h))
                return std::nullopt;
            const bool last = uint8_t(h[0]) & 0x80;
            p += 4 + ((int64_t(uint8_t(h[1])) << 16) | (int64_t(uint8_t(h[2])) << 8) | uint8_t(h[3]));
            if (last)
                break;
        }
        return p <= size ? std::optional(std::pair(p, size - p)) : std::nullopt;
    }
    if (ext == ".mp3") {
        int64_t p = 0;
        while (fd.readAt(p, 10, h) && h.starts_with("ID3")) {
            const int64_t sz = (int64_t(uint8_t(h[6]) & 0x7f) << 21) | (int64_t(uint8_t(h[7]) & 0x7f) << 14) | (int64_t(uint8_t(h[8]) & 0x7f) << 7)
                             | (uint8_t(h[9]) & 0x7f);
            p += 10 + sz + ((uint8_t(h[5]) & 0x10) ? 10 : 0);
        }
        int64_t end = size;
        if (end - 128 >= p && fd.readAt(end - 128, 3, h) && h == "TAG")
            end -= 128;
        if (end - 32 >= p && fd.readAt(end - 32, 32, h) && h.starts_with("APETAGEX"))
            end -= le32(h, 12) + ((uint8_t(h[23]) & 0x80) ? 32 : 0);
        // libroonmedia's region (verified on LAME files): from the first frame (a Xing / Info frame included) up to
        // the start of the last whole frame, walking the frame headers.
        static const int br1[] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
        static const int br2[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
        static const int sr[3][3] = {{11025, 12000, 8000}, {22050, 24000, 16000}, {44100, 48000, 32000}};
        int64_t q = p, lastStart = -1;
        while (q + 4 <= end && fd.readAt(q, 4, h) && uint8_t(h[0]) == 0xff && (uint8_t(h[1]) & 0xe0) == 0xe0) {
            const int version = (uint8_t(h[1]) >> 3) & 3;   // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
            const int layer = (uint8_t(h[1]) >> 1) & 3;     // 1 = layer III
            const int brIndex = uint8_t(h[2]) >> 4, srIndex = (uint8_t(h[2]) >> 2) & 3, padding = (uint8_t(h[2]) >> 1) & 1;
            if (layer != 1 || srIndex >= 3 || version == 1)
                break;
            const bool mpeg1 = version == 3;
            const int bitrate = (mpeg1 ? br1 : br2)[brIndex] * 1000;
            const int rate = sr[version == 3 ? 2 : version == 2 ? 1 : 0][srIndex];
            const int64_t len = bitrate ? int64_t((mpeg1 ? 144 : 72) * bitrate / rate + padding) : 0;
            if (len <= 0 || q + len > end)
                break;
            lastStart = q;
            q += len;
        }
        if (lastStart > p)
            end = lastStart;
        return end > p ? std::optional(std::pair(p, end - p)) : std::nullopt;
    }
    if (ext == ".wav" || ext == ".aiff" || ext == ".aif") {
        const bool riff = ext == ".wav";
        int64_t p = 12;
        while (p + 8 <= size && fd.readAt(p, 8, h)) {
            const int64_t len = riff ? le32(h, 4) : be32(h, 4);
            const std::string id = h.substr(0, 4);
            if ((riff && id == "data") || (!riff && id == "SSND"))
                return std::pair(p + 8, std::min(len, size - p - 8));
            p += 8 + len + (len & 1);
        }
        return std::nullopt;
    }
    if (ext == ".m4a" || ext == ".alac" || ext == ".mp4") {
        int64_t p = 0;
        while (p + 8 <= size && fd.readAt(p, 8, h)) {
            int64_t len = be32(h, 0);
            if (len == 1) {
                std::string l;
                if (!fd.readAt(p + 8, 8, l))
                    return std::nullopt;
                len = (int64_t(be32(l, 0)) << 32) | be32(l, 4);
            } else if (len == 0) {
                len = size - p;
            }
            if (h.substr(4, 4) == "mdat")   // the whole atom, header included (verified)
                return std::pair(p, std::min(len, size - p));
            if (len < 8)
                return std::nullopt;
            p += len;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

std::string str(const TagLib::String &s) { return s.to8Bit(true); }
std::string joined(const TagLib::StringList &l)
{
    std::string out;
    for (const auto &s : l) {
        if (!out.empty())
            out += "; ";
        out += str(s);
    }
    return out;
}

void coverFacts(TagPairs &out, const std::string &mime, const TagLib::ByteVector &data, Cover *cover)
{
    out.emplace_back("cover", "[" + mime + "]");
    out.emplace_back("cover_size", std::to_string(data.size()));
    out.emplace_back("cover_signature", hex(bufferSignature(std::string_view(data.data(), data.size()))));
    if (cover && cover->data.empty()) {
        cover->data = Bytes(std::string(data.data(), data.size()));
        cover->mime = mime;
    }
}

// ID3v2 frame id -> the lower-case name libroonmedia adds after it.
const std::map<std::string, std::string> &id3Derived()
{
    static const std::map<std::string, std::string> m{{"TCOM", "composer"}, {"TSSE", "encoder"}, {"TSID", "roonid"},
                                                      {"TTAG", "usertags"}, {"TVER", "version"}};
    return m;
}

void dumpId3(TagLib::ID3v2::Tag *tag, TagPairs &out, Cover *cover)
{
    if (!tag)
        return;
    bool coverDone = false;
    for (const auto &[id, frames] : tag->frameListMap()) {   // a map: frame ids in order
        const std::string key(id.data(), id.size());
        for (TagLib::ID3v2::Frame *f : frames) {
            std::string value;
            if (auto *t = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame *>(f)) {
                value = "[" + str(t->description()) + "] " + joined(t->fieldList());
            } else if (auto *t2 = dynamic_cast<TagLib::ID3v2::TextIdentificationFrame *>(f)) {
                value = joined(t2->fieldList());
            } else if (auto *c = dynamic_cast<TagLib::ID3v2::CommentsFrame *>(f)) {
                value = str(c->text());
            } else if (auto *u = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame *>(f)) {
                value = str(u->text());
            } else if (auto *a = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(f)) {
                value = (a->description().isEmpty() ? std::string() : str(a->description()) + " ") + "[" + str(a->mimeType()) + "]";
            } else {
                value = str(f->toString());
            }
            // TagLib folds ID3v2.3's TYER / TDAT / TIME into TDRC and leaves an empty TDAT / TIME behind, which
            // Roon's reader never lists.
            if (value.empty() && (key == "TDAT" || key == "TIME"))
                continue;
            out.emplace_back(key, value);
            if (auto *a = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(f); a && !coverDone) {
                coverFacts(out, str(a->mimeType()), a->picture(), cover);
                coverDone = true;
            }
            if (const auto d = id3Derived().find(key); d != id3Derived().end())
                out.emplace_back(d->second, value);
        }
    }
}

void dumpXiph(TagLib::Ogg::XiphComment *x, TagPairs &out)
{
    if (!x)
        return;
    for (const auto &[k, values] : x->fieldListMap()) {   // a map: names in order
        const std::string key = str(k);
        for (const auto &v : values) {
            out.emplace_back(key, str(v));
            // The lower-case names libroonmedia adds after these (verified).
            static const std::map<std::string, std::string> derived{{"ENCODER", "encoder"}, {"ROONID", "roonid"}, {"TAGS", "usertags"},
                                                                    {"VERSION", "version"}};
            if (const auto d = derived.find(key); d != derived.end())
                out.emplace_back(d->second, str(v));
        }
    }
}

// MP4 atom -> the name libroonmedia lists it under; others keep the atom name, freeform items their own name.
const std::map<std::string, std::string> &mp4Names()
{
    static const std::map<std::string, std::string> m{
        {"aART", "album_artist"}, {"covr", "cover"}, {"disk", "media"}, {"trkn", "track"}, {"cpil", "compilation"},
        {"\xc2\xa9" "ART", "artist"}, {"\xc2\xa9" "alb", "album"}, {"\xc2\xa9" "cmt", "comment"}, {"\xc2\xa9" "day", "date"},
        {"\xc2\xa9" "gen", "genre"}, {"\xc2\xa9" "nam", "title"}, {"\xc2\xa9" "too", "encoder"}, {"\xc2\xa9" "wrt", "composer"},
        {"\xc2\xa9" "lab", "label"}, {"\xc2\xa9" "mvn", "part"}, {"\xc2\xa9" "sid", "roonid"}, {"\xc2\xa9" "tag", "usertags"},
        {"\xc2\xa9" "ver", "version"}, {"\xc2\xa9" "wrk", "work"}};
    return m;
}

void dumpMp4(TagLib::MP4::Tag *tag, TagPairs &out, Cover *cover)
{
    if (!tag)
        return;
    for (const auto &[k, item] : tag->itemMap()) {
        const std::string atom = str(k);
        if (atom == "covr") {
            const auto arts = item.toCoverArtList();
            if (!arts.isEmpty()) {
                const auto &art = arts.front();
                const std::string mime = art.format() == TagLib::MP4::CoverArt::PNG ? "image/png" : "image/jpeg";
                coverFacts(out, mime, art.data(), cover);
            }
            continue;
        }
        std::string name;
        if (atom.starts_with("----:")) {
            name = atom.substr(atom.find_last_of(':') + 1);
        } else if (const auto it = mp4Names().find(atom); it != mp4Names().end()) {
            name = it->second;
        } else {
            name = atom;
        }
        std::string value;
        if (atom == "trkn" || atom == "disk") {
            const auto pr = item.toIntPair();
            value = std::to_string(pr.first) + (pr.second > 0 ? "/" + std::to_string(pr.second) : std::string());
        } else if (atom == "cpil") {
            value = item.toBool() ? "true" : "false";
        } else if (item.type() == TagLib::MP4::Item::Type::Int || item.type() == TagLib::MP4::Item::Type::UInt
                   || item.type() == TagLib::MP4::Item::Type::Byte) {
            value = std::to_string(item.toInt());
        } else {
            value = joined(item.toStringList());
        }
        out.emplace_back(name, value);
    }
}

} // namespace

// ---- types ------------------------------------------------------------------------------------------------------------

MediaFileType fileTypeForPath(const std::string &path)
{
    static const std::map<std::string, MediaFileType> table{
        {".mp3", MediaFileType::Audio_MP3},   {".dsf", MediaFileType::Audio_Dsf},   {".dff", MediaFileType::Audio_Dff},
        {".m4a", MediaFileType::Audio_MP4},   {".alac", MediaFileType::Audio_MP4},  {".flac", MediaFileType::Audio_Flac},
        {".wav", MediaFileType::Audio_Wav},   {".w64", MediaFileType::Audio_Wav},   {".ogg", MediaFileType::Audio_Ogg},
        {".aiff", MediaFileType::Audio_Aiff}, {".aif", MediaFileType::Audio_Aiff},  {".wma", MediaFileType::Audio_Wma},
        {".jpg", MediaFileType::Image_Jpeg},  {".jpeg", MediaFileType::Image_Jpeg}, {".png", MediaFileType::Image_Png},
        {".tif", MediaFileType::Image_Tiff},  {".tiff", MediaFileType::Image_Tiff}, {".bmp", MediaFileType::Image_Bmp},
        {".gif", MediaFileType::Image_Gif},   {".xspf", MediaFileType::Playlist_FileKeyList}, {".m3u", MediaFileType::Playlist_FileKeyList},
        {".m3u8", MediaFileType::Playlist_FileKeyList}, {".pls", MediaFileType::Playlist_FileKeyList}, {".pdf", MediaFileType::Document_Pdf}};
    const auto it = table.find(extOf(path));
    return it == table.end() ? MediaFileType::Unknown_File : it->second;
}

bool isAudioPath(const std::string &path)
{
    static const std::set<std::string> audio{".flac", ".aiff", ".alac", ".w64", ".wav", ".mp3", ".dsf", ".dff", ".m4a", ".ogg", ".aif"};
    return audio.contains(extOf(path));
}

bool isImagePath(const std::string &path)
{
    static const std::set<std::string> img{".jpeg", ".tiff", ".jpg", ".png", ".tif", ".bmp", ".gif"};
    return img.contains(extOf(path));
}

bool isValidImage(const std::string &path)
{
    if (!isImagePath(path))
        return false;
    Fd fd(path);
    std::string h;
    if (!fd.ok())
        return false;
    const int64_t n = fd.size();
    if (n >= 6 && fd.readAt(0, 4, h) && uint8_t(h[0]) == 0xff && uint8_t(h[1]) == 0xd8)
        return true;
    return n >= 8 && fd.readAt(0, 8, h) && h == std::string("\x89PNG\r\n\x1a\n", 8);
}

bool isFrontCoverImage(const std::string &path)
{
    const std::string n = toLowerAscii(baseNameNoExt(path));
    return n == "cover" || n == "folder" || loom::base::contains(n, "front");
}

MediaFileType mediaTypeForImport(MediaFileType t)
{
    return t == MediaFileType::Playlist_FileKeyList || (int(t) >= 18 && int(t) <= 21) || t == MediaFileType(22) || t == MediaFileType(28)
                   || t == MediaFileType(30)
               ? MediaFileType::Unknown_File
               : t;
}

std::string extensionForImageType(MediaFileType t)
{
    switch (t) {
    case MediaFileType::Image_Jpeg: return ".jpg";
    case MediaFileType::Image_Png: return ".png";
    case MediaFileType::Image_Tiff: return ".tif";
    case MediaFileType::Image_Bmp: return ".bmp";
    case MediaFileType::Image_Gif: return ".gif";
    default: return {};
    }
}

// ---- signatures -------------------------------------------------------------------------------------------------------

std::optional<Bytes> fileSignature(const std::string &path)
{
    struct stat before {}, after {};
    if (::stat(path.c_str(), &before) != 0)
        return std::nullopt;
    Fd fd(path);
    if (!fd.ok())
        return std::nullopt;
    const auto sig = signatureOf(fd, 0, fd.size());
    // FileSignature.Get: null when the file was written to while being read.
    if (::stat(path.c_str(), &after) != 0 || after.st_mtim.tv_sec != before.st_mtim.tv_sec || after.st_mtim.tv_nsec != before.st_mtim.tv_nsec)
        return std::nullopt;
    return sig;
}

std::optional<Bytes> rangeSignature(const std::string &path, int64_t offset, int64_t length)
{
    Fd fd(path);
    if (!fd.ok())
        return std::nullopt;
    return signatureOf(fd, offset, length);
}

Bytes bufferSignature(std::string_view data)
{
    constexpr size_t c = 32768;
    std::string buf;
    const size_t n = data.size();
    if (n < 3 * c) {
        buf.assign(data);
    } else {
        buf.append(data.substr(0, c));
        buf.append(data.substr(size_t(int32_t(uint32_t(n / 2))), c));
        buf.append(data.substr(n - c, c));
    }
    buf += le64(int64_t(n));
    return sha1Bytes(buf);
}

bool statTicks(const std::string &path, int64_t &creation, int64_t &lastWrite)
{
    creation = lastWrite = 0;
    constexpr int64_t epoch = 621355968000000000LL;   // DateTime(1970-01-01).Ticks
#ifdef LOOM_OS9
    std::time_t created, modified;
    if (!loom::base::os9::fileDates(path.c_str(), created, modified))
        return false;
    creation = epoch + int64_t(created) * 10000000;
    lastWrite = epoch + int64_t(modified) * 10000000;
#else
    struct statx sx {};
    if (::statx(AT_FDCWD, path.c_str(), 0, STATX_BTIME | STATX_MTIME, &sx) != 0)
        return false;
    auto ticks = [](const statx_timestamp &t) { return epoch + int64_t(t.tv_sec) * 10000000 + int64_t(t.tv_nsec) / 100; };
    lastWrite = ticks(sx.stx_mtime);
    creation = (sx.stx_mask & STATX_BTIME) ? ticks(sx.stx_btime) : lastWrite;
#endif
    return true;
}

// ---- tags -------------------------------------------------------------------------------------------------------------

namespace {

// What libroonmedia's soom_dump_tags gives for DSF, DSDIFF and Wave64, read from the files themselves: TagLib has no Wave64
// reader, and for DSF / DSDIFF Roon's numbers are its own (all verified against soom_dump_tags on hand-built files,
// tests/qtfree/data/media/roon-tags.txt).
struct RawFacts {
    int64_t rate = 0, channels = 0, bitrate = 0, lengthMs = 0, bits = 0;
    int64_t regionOffset = -1, regionLength = 0;   // the audio region audio_signature covers
    std::vector<std::pair<std::string, std::string>> tagChunks;   // Wave64: (chunk id, body) of "ID3 " / "id3 " / "LIST"
};

uint64_t le64At(const std::string &s, size_t p)
{
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i)
        v = (v << 8) | uint8_t(s[p + size_t(i)]);
    return v;
}
uint16_t le16At(const std::string &s, size_t p) { return uint16_t(uint8_t(s[p]) | (uint8_t(s[p + 1]) << 8)); }
uint64_t be64At(const std::string &s, size_t p)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v = (v << 8) | uint8_t(s[p + size_t(i)]);
    return v;
}

// DSF: "DSD " (28 bytes), "fmt " (version, format id, channel type, channel count, sampling frequency, bits per sample,
// sample count, block size per channel), "data". Roon: bitrate = frequency * bits per sample field / 1024 (the channel
// count left out), bitspersample always 1, lengthms = samples * 1000 / frequency truncated; the signed region is the whole
// data chunk, its 12-byte header included.
std::optional<RawFacts> dsfFacts(const Fd &fd)
{
    const int64_t size = fd.size();
    std::string h, f, d;
    if (!fd.readAt(0, 28, h) || h.compare(0, 4, "DSD ") != 0)
        return std::nullopt;
    int64_t p = int64_t(le64At(h, 4));
    if (!fd.readAt(p, 52, f) || f.compare(0, 4, "fmt ") != 0)
        return std::nullopt;
    RawFacts r;
    r.channels = le32(f, 24);
    r.rate = le32(f, 28);
    const int64_t bitsField = le32(f, 32);
    const uint64_t samples = le64At(f, 36);
    if (r.rate <= 0)
        return std::nullopt;
    r.bits = 1;
    r.bitrate = r.rate * bitsField / 1024;
    r.lengthMs = int64_t(samples * 1000 / uint64_t(r.rate));
    p += int64_t(le64At(f, 4));
    if (fd.readAt(p, 12, d) && d.compare(0, 4, "data") == 0) {
        r.regionOffset = p;
        r.regionLength = std::min(int64_t(le64At(d, 4)), size - p);
    }
    return r;
}

// DSDIFF: FRM8 "DSD ", then chunks (id, 64-bit big-endian size, body padded to even); PROP "SND " holds FS (frequency)
// and CHNL (channel count), "DSD " the samples. Roon: bitrate = frequency * channels / 1024, bitspersample 1,
// lengthms = samples per channel * 1000 / frequency truncated, the region the DSD chunk's payload. Roon reads no tags
// from DSDIFF (neither an "ID3 " chunk nor DIIN).
std::optional<RawFacts> dffFacts(const Fd &fd)
{
    const int64_t size = fd.size();
    std::string h;
    if (!fd.readAt(0, 16, h) || h.compare(0, 4, "FRM8") != 0 || h.compare(12, 4, "DSD ") != 0)
        return std::nullopt;
    RawFacts r;
    int64_t p = 16;
    const int64_t end = std::min(size, int64_t(12 + be64At(h, 4)));
    while (p + 12 <= end && fd.readAt(p, 12, h)) {
        const std::string id = h.substr(0, 4);
        const int64_t len = int64_t(be64At(h, 4));
        if (id == "PROP") {
            int64_t q = p + 16;   // after "SND "
            std::string c, v;
            while (q + 12 <= p + 12 + len && fd.readAt(q, 12, c)) {
                const int64_t clen = int64_t(be64At(c, 4));
                if (c.compare(0, 4, "FS  ") == 0 && fd.readAt(q + 12, 4, v))
                    r.rate = be32(v, 0);
                else if (c.compare(0, 4, "CHNL") == 0 && fd.readAt(q + 12, 2, v))
                    r.channels = (uint8_t(v[0]) << 8) | uint8_t(v[1]);
                q += 12 + clen + (clen & 1);
            }
        } else if (id == "DSD ") {
            r.regionOffset = p + 12;
            r.regionLength = std::min(len, size - p - 12);
        }
        p += 12 + len + (len & 1);
    }
    if (r.rate <= 0 || r.channels <= 0)
        return std::nullopt;
    r.bits = 1;
    r.bitrate = r.rate * r.channels / 1024;
    if (r.regionOffset >= 0)
        r.lengthMs = (r.regionLength * 8 / r.channels) * 1000 / r.rate;
    return r;
}

// Wave64: the "riff" GUID, a 64-bit size, the "wave" GUID, then chunks of a 16-byte GUID, a 64-bit little-endian size
// (header included) and the body, each 8-byte aligned. Roon goes by the GUID's first four bytes only (verified: an "id3 "
// chunk is read whatever the rest of its GUID) and treats the chunks as WAV's: "fmt ", "data", an "ID3 " / "id3 " tag and
// a "LIST" INFO list. Facts: bitrate = rate * channels * bits / 1000 rounded, lengthms = frames * 1000 / rate rounded, the region
// the data chunk's payload.
std::optional<RawFacts> w64Facts(const Fd &fd, std::string &fmtBody)
{
    const int64_t size = fd.size();
    std::string h;
    if (!fd.readAt(0, 40, h) || h.compare(0, 4, "riff") != 0 || h.compare(24, 4, "wave") != 0)
        return std::nullopt;
    RawFacts r;
    int blockAlign = 0;
    int64_t dataLen = -1;
    // libroonmedia walks the chunks by their size alone (an odd size skips a zero pad byte), not Wave64's 8-byte
    // alignment: after a chunk whose size isn't a multiple of 8 it lands in the padding and stops there ("possibly
    // corrupt", status -6), keeping the tags read so far; when that happens before the data chunk every fact is 0 and
    // there is no audio_signature (verified with soom_dump_tags on 8-byte padded, even padded and unpadded chunks).
    for (int64_t p = 40; p + 24 <= size;) {
        if (!fd.readAt(p, 24, h))
            break;
        const std::string id = h.substr(0, 4);
        const int64_t len = int64_t(le64At(h, 16));
        if (len < 24 || len > size - p)
            break;   // not a chunk: stop here
        if (id == "fmt ") {
            if (!fd.readAt(p + 24, size_t(std::min<int64_t>(len - 24, 4096)), fmtBody) || fmtBody.size() < 16)
                return std::nullopt;
            r.channels = le16At(fmtBody, 2);
            r.rate = le32(fmtBody, 4);
            blockAlign = le16At(fmtBody, 12);
            r.bits = le16At(fmtBody, 14);
        } else if (id == "data") {
            r.regionOffset = p + 24;
            r.regionLength = dataLen = len - 24;
        } else if ((id == "ID3 " || id == "id3 " || id == "LIST") && len - 24 < (64 << 20)) {
            std::string body;
            if (fd.readAt(p + 24, size_t(len - 24), body))
                r.tagChunks.emplace_back(id, body);
        }
        p += len;
        std::string pad;
        if ((len & 1) && fd.readAt(p, 1, pad) && pad[0] == '\0')
            ++p;
    }
    if (fmtBody.empty())
        return std::nullopt;
    if (dataLen < 0) {   // never reached the data: Roon's facts are all 0
        r = RawFacts{.tagChunks = std::move(r.tagChunks)};
        return r;
    }
    if (r.rate <= 0)
        return std::nullopt;
    r.bitrate = (r.rate * r.channels * r.bits + 500) / 1000;
    if (blockAlign > 0)
        r.lengthMs = int64_t(double(dataLen / blockAlign) * 1000.0 / double(r.rate) + 0.5);
    return r;
}

// The same chunks as a RIFF WAVE in memory, so TagLib's WAV reader (ID3v2 + INFO, as for .wav) reads the tags.
TagLib::ByteVector wavOf(const RawFacts &r, const std::string &fmtBody)
{
    auto le32s = [](uint32_t v) {
        std::string s(4, '\0');
        for (int i = 0; i < 4; ++i)
            s[size_t(i)] = char((v >> (8 * i)) & 0xff);
        return s;
    };
    std::string body = "WAVE";
    auto chunk = [&](const std::string &id, const std::string &b) {
        body += id + le32s(uint32_t(b.size())) + b;
        if (b.size() & 1)
            body += '\0';
    };
    chunk("fmt ", fmtBody);
    for (const auto &[id, b] : r.tagChunks)
        chunk(id, b);
    chunk("data", std::string());
    const std::string all = "RIFF" + le32s(uint32_t(body.size())) + body;
    return TagLib::ByteVector(all.data(), unsigned(all.size()));
}

} // namespace

bool readTags(const std::string &path, TagPairs &out, Cover *cover)
{
    out.clear();
    const std::string ext = extOf(path);
    std::unique_ptr<TagLib::ByteVectorStream> memory;   // a Wave64 file's tags as WAV (outlives `file`)
    std::optional<RawFacts> raw;
    if (ext == ".dsf" || ext == ".dff" || ext == ".w64") {
        Fd fd(path);
        if (!fd.ok())
            return false;
        std::string fmtBody;
        raw = ext == ".dsf" ? dsfFacts(fd) : ext == ".dff" ? dffFacts(fd) : w64Facts(fd, fmtBody);
        if (!raw)
            return false;
        if (ext == ".w64")
            memory = std::make_unique<TagLib::ByteVectorStream>(wavOf(*raw, fmtBody));
    }
    std::unique_ptr<TagLib::File> file;
    if (ext == ".flac")
        file = std::make_unique<TagLib::FLAC::File>(path.c_str());
    else if (ext == ".mp3")
        file = std::make_unique<TagLib::MPEG::File>(path.c_str());
    else if (ext == ".m4a" || ext == ".alac")
        file = std::make_unique<TagLib::MP4::File>(path.c_str());
    else if (ext == ".ogg")
        file = std::make_unique<TagLib::Ogg::Vorbis::File>(path.c_str());
    else if (ext == ".wav")
        file = std::make_unique<TagLib::RIFF::WAV::File>(path.c_str());
    else if (ext == ".aiff" || ext == ".aif")
        file = std::make_unique<TagLib::RIFF::AIFF::File>(path.c_str());
    else if (ext == ".dsf")
        file = std::make_unique<TagLib::DSF::File>(path.c_str());
    else if (ext == ".w64")
        file = std::make_unique<TagLib::RIFF::WAV::File>(memory.get(), false);   // the facts are ours (no data to read)
    if (file && !file->isValid())
        file.reset();
    if (!file && !raw)
        return false;

    // Format facts.
    if (raw) {
        out.emplace_back("bitrate", std::to_string(raw->bitrate));
        out.emplace_back("samplerate", std::to_string(raw->rate));
        out.emplace_back("channels", std::to_string(raw->channels));
        out.emplace_back("length", std::to_string(raw->lengthMs / 1000));
        out.emplace_back("lengthms", std::to_string(raw->lengthMs));
        out.emplace_back("bitspersample", std::to_string(raw->bits));
    } else if (const TagLib::AudioProperties *p = file->audioProperties()) {
        out.emplace_back("bitrate", std::to_string(p->bitrate()));
        out.emplace_back("samplerate", std::to_string(p->sampleRate()));
        out.emplace_back("channels", std::to_string(p->channels()));
        out.emplace_back("length", std::to_string(p->lengthInSeconds()));
        out.emplace_back("lengthms", std::to_string(p->lengthInMilliseconds()));
        int bits = 0;
        if (auto *f = dynamic_cast<const TagLib::FLAC::Properties *>(p))
            bits = f->bitsPerSample();
        else if (auto *m = dynamic_cast<const TagLib::MP4::Properties *>(p))
            bits = m->bitsPerSample();
        else if (auto *w = dynamic_cast<const TagLib::RIFF::WAV::Properties *>(p))
            bits = w->bitsPerSample();
        else if (auto *a = dynamic_cast<const TagLib::RIFF::AIFF::Properties *>(p))
            bits = a->bitsPerSample();
        if (bits > 0)
            out.emplace_back("bitspersample", std::to_string(bits));
    }
    // Signatures.
    {
        Fd fd(path);
        if (!fd.ok())
            return false;
        const auto region = raw ? (raw->regionOffset >= 0 ? std::optional(std::pair(raw->regionOffset, raw->regionLength)) : std::nullopt)
                                : audioRegion(fd, ext);
        std::optional<Bytes> audioSig = region ? signatureOf(fd, region->first, region->second) : std::nullopt;
        if (audioSig) {
            out.emplace_back("audio_signature", hex(*audioSig));
            out.emplace_back("signature_algorithm_version", "1");
        }
        if (const auto fs = signatureOf(fd, 0, fd.size()))
            out.emplace_back("file_signature", hex(*fs));
        if (audioSig)
            out.emplace_back("signature_region_bytes", std::to_string(region->second));
        if (auto *f = dynamic_cast<TagLib::FLAC::File *>(file.get())) {
            const TagLib::ByteVector md5 = f->audioProperties() ? f->audioProperties()->signature() : TagLib::ByteVector();
            if (md5.size() == 16 && md5 != TagLib::ByteVector(16, '\0'))
                out.emplace_back("pcm_md5", loom::base::toHex(std::string_view(md5.data(), md5.size())));
        }
    }
    if (!file)
        return true;   // DSDIFF: no tags
    // The basic fields (TagLib::Tag: what every format has).
    if (const TagLib::Tag *t = file->tag()) {
        auto add = [&](const char *k, const TagLib::String &v) {
            if (!v.isEmpty())
                out.emplace_back(k, str(v));
        };
        add("title", t->title());
        add("artist", t->artist());
        add("album", t->album());
        add("comment", t->comment());
        add("genre", t->genre());
        if (t->year() > 0)
            out.emplace_back("year", std::to_string(t->year()));
        if (t->track() > 0)
            out.emplace_back("track", std::to_string(t->track()));
    }
    // The format's own fields.
    if (auto *f = dynamic_cast<TagLib::FLAC::File *>(file.get())) {
        dumpXiph(f->xiphComment(false), out);
        const auto pics = f->pictureList();
        if (!pics.isEmpty())
            coverFacts(out, str(pics.front()->mimeType()), pics.front()->data(), cover);
    } else if (auto *v = dynamic_cast<TagLib::Ogg::Vorbis::File *>(file.get())) {
        dumpXiph(v->tag(), out);
    } else if (auto *m = dynamic_cast<TagLib::MPEG::File *>(file.get())) {
        dumpId3(m->ID3v2Tag(false), out, cover);
    } else if (auto *w = dynamic_cast<TagLib::RIFF::WAV::File *>(file.get())) {
        dumpId3(w->hasID3v2Tag() ? w->ID3v2Tag() : nullptr, out, cover);
    } else if (auto *a = dynamic_cast<TagLib::RIFF::AIFF::File *>(file.get())) {
        dumpId3(a->hasID3v2Tag() ? a->tag() : nullptr, out, cover);
    } else if (auto *d = dynamic_cast<TagLib::DSF::File *>(file.get())) {
        dumpId3(d->tag(), out, cover);
    } else if (auto *m4 = dynamic_cast<TagLib::MP4::File *>(file.get())) {
        dumpMp4(m4->tag(), out, cover);
    }
    return true;
}

// ---- MediaFile ----------------------------------------------------------------------------------------------------------

namespace {
void wInt(Bytes &o, int32_t v)
{
    for (int i = 0; i < 4; ++i)
        o += char((uint32_t(v) >> (8 * i)) & 0xff);
}
void wLong(Bytes &o, int64_t v) { o += le64(v); }
void wBytes(Bytes &o, const std::optional<Bytes> &b)
{
    if (!b) {
        wInt(o, -1);
        return;
    }
    wInt(o, int32_t(b->size()));
    o += *b;
}
void wString(Bytes &o, const std::string &s)
{
    wInt(o, int32_t(s.size()));
    o += s;
}

struct R {
    const Bytes &b;
    size_t p = 0;
    bool ok = true;
    int32_t i32()
    {
        if (p + 4 > b.size()) {
            ok = false;
            return 0;
        }
        const int32_t v = int32_t(le32(b, p));
        p += 4;
        return v;
    }
    int64_t i64()
    {
        if (p + 8 > b.size()) {
            ok = false;
            return 0;
        }
        uint64_t v = 0;
        for (int i = 7; i >= 0; --i)
            v = (v << 8) | uint8_t(b[p + size_t(i)]);
        p += 8;
        return int64_t(v);
    }
    std::optional<Bytes> bytes()
    {
        const int32_t n = i32();
        if (!ok || n < 0)
            return std::nullopt;
        if (p + size_t(n) > b.size()) {
            ok = false;
            return std::nullopt;
        }
        Bytes out = b.mid(p, size_t(n));
        p += size_t(n);
        return out;
    }
};

// MultiDictionary iteration: each key once, at its first place, with all its values.
std::vector<std::pair<std::string, std::vector<std::string>>> grouped(const TagPairs &tags)
{
    std::vector<std::pair<std::string, std::vector<std::string>>> g;
    std::map<std::string, size_t> at;
    for (const auto &[k, v] : tags) {
        const auto it = at.find(k);
        if (it == at.end()) {
            at[k] = g.size();
            g.push_back({k, {v}});
        } else {
            g[it->second].second.push_back(v);
        }
    }
    return g;
}
} // namespace

Bytes serializeMediaFile(const MediaFile &m)
{
    Bytes o;
    o += char(3);                       // Version
    wBytes(o, m.key);                   // WriteSooid: int length + Sooid.ToArray()
    wLong(o, m.size);
    wString(o, m.userVisiblePath);      // WriteOptionalString (never null here)
    wString(o, m.clumpingPath);
    wString(o, m.targetPath);
    wLong(o, m.modificationTime);       // mtime before ctime, as ToByteArray writes them
    wLong(o, m.creationTime);
    wBytes(o, m.signature);             // WriteByteArray: -1 for null
    wInt(o, int32_t(m.type));
    wInt(o, int32_t(m.tags.size()));    // Tags.ValueCount
    for (const auto &[k, values] : grouped(m.tags))
        for (const std::string &v : values) {
            wString(o, k);
            wString(o, v);
        }
    return o;
}

std::optional<MediaFile> parseMediaFile(const Bytes &b)
{
    if (b.empty() || b[0] != 3)
        return std::nullopt;
    R r{b, 1};
    MediaFile m;
    m.key = r.bytes().value_or(Bytes());
    m.size = r.i64();
    m.userVisiblePath = r.bytes().value_or(Bytes());
    m.clumpingPath = r.bytes().value_or(Bytes());
    m.targetPath = r.bytes().value_or(Bytes());
    m.modificationTime = r.i64();
    m.creationTime = r.i64();
    m.signature = r.bytes();
    m.type = MediaFileType(r.i32());
    const int32_t n = r.i32();
    for (int32_t i = 0; i < n && r.ok; ++i) {
        const auto k = r.bytes(), v = r.bytes();
        m.tags.emplace_back(k.value_or(Bytes()), v.value_or(Bytes()));
    }
    if (!r.ok)
        return std::nullopt;
    return m;
}

void replaceTag(TagPairs &tags, const std::string &key, const std::string &value)
{
    const auto first = std::find_if(tags.begin(), tags.end(), [&](const auto &kv) { return kv.first == key; });
    if (first == tags.end()) {
        tags.emplace_back(key, value);
        return;
    }
    const size_t at = size_t(first - tags.begin());
    std::erase_if(tags, [&](const auto &kv) { return kv.first == key; });
    tags.insert(tags.begin() + std::ptrdiff_t(std::min(at, tags.size())), {key, value});
}

std::optional<std::string> firstTag(const TagPairs &tags, const std::string &key)
{
    for (const auto &[k, v] : tags)
        if (k == key)
            return v;
    return std::nullopt;
}

// ---- images -------------------------------------------------------------------------------------------------------------

ImageFacts probeImage(const std::string &path)
{
    ImageFacts f;
    Fd fd(path);
    if (!fd.ok())
        return f;
    std::string d;
    const int64_t n = std::min<int64_t>(fd.size(), 65536);
    if (n < 0 || !fd.readAt(0, size_t(n), d))
        return f;
    d.resize(65536, '\0');   // Import zero-fills a 64 KiB buffer and detects over all of it
    auto u = [&](size_t i) { return uint8_t(d[i]); };
    if (u(0) == 137 && d.compare(1, 7, "PNG\r\n\x1a\n") == 0) {
        f.format = "Png";
        f.width = u(19) + (u(18) << 8);
        f.height = u(23) + (u(22) << 8);
        switch (u(25)) {
        case 0: f.bpp = u(24); break;
        case 2: f.bpp = u(24) * 3; break;
        case 3: f.bpp = 8; break;
        case 4: f.bpp = u(24) * 2; break;
        case 6: f.bpp = u(24) * 4; break;
        default: f.bpp = -1;
        }
        return f;
    }
    if (d.compare(0, 4, "GIF8") == 0 && (u(4) == '7' || u(4) == '9') && u(5) == 'a') {
        f.format = "Gif";
        f.width = (u(7) << 8) | u(6);
        f.height = (u(9) << 8) | u(8);
        f.bpp = ((u(10) >> 4) & 7) + 1;
        return f;
    }
    if ((u(0) == 'I' && u(1) == 'I' && u(2) == 42 && u(3) == 0) || (u(0) == 'M' && u(1) == 'M' && u(2) == 0 && u(3) == 42)) {
        // Imagoo's TiffDecoder.DecodeHeader: the first IFD's ImageWidth (256) / ImageLength (257).
        const bool le = u(0) == 'I';
        auto r16 = [&](size_t p) { return le ? (u(p) | (u(p + 1) << 8)) : ((u(p) << 8) | u(p + 1)); };
        auto r32 = [&](size_t p) {
            return le ? uint32_t(u(p) | (u(p + 1) << 8) | (u(p + 2) << 16) | (uint32_t(u(p + 3)) << 24))
                      : uint32_t((uint32_t(u(p)) << 24) | (u(p + 1) << 16) | (u(p + 2) << 8) | u(p + 3));
        };
        const uint32_t ifd = r32(4);
        if (ifd + 2 < d.size()) {
            const int count = r16(ifd);
            for (int i = 0; i < count && ifd + 2 + size_t(i) * 12 + 12 <= d.size(); ++i) {
                const size_t e = ifd + 2 + size_t(i) * 12;
                const int tag = r16(e), type = r16(e + 2);
                const int v = type == 3 ? r16(e + 8) : int(r32(e + 8));
                if (tag == 256)
                    f.width = v;
                else if (tag == 257)
                    f.height = v;
            }
        }
        f.format = "Tiff";
        f.bpp = 32;
        return f;
    }
    if (u(0) == 0xff && u(1) == 0xd8) {
        size_t i = 2;
        while (i + 1 < d.size()) {
            if (u(i) != 0xff)
                return ImageFacts{};
            while (i + 1 < d.size() && u(i + 1) == 0xff)
                ++i;
            if (i + 1 >= d.size())
                return ImageFacts{};
            const int m = u(i + 1);
            if (m == 1 || (m >= 0xd0 && m <= 0xd7)) {
                i += 2;
                continue;
            }
            if (m == 0xd8 || m == 0xd9 || m == 0xda || i + 3 >= d.size())
                return ImageFacts{};
            const int len = (u(i + 2) << 8) | u(i + 3);
            if (len < 2)
                return ImageFacts{};
            if (m == 0xc0 || m == 0xc1 || m == 0xc2 || m == 0xc9 || m == 0xca) {
                if (len < 8 || i + 9 >= d.size())
                    return ImageFacts{};
                f.format = "Jpeg";
                f.height = (u(i + 5) << 8) | u(i + 6);
                f.width = (u(i + 7) << 8) | u(i + 8);
                f.bpp = u(i + 9) * 8;
                return f;
            }
            i += 2 + size_t(len);
        }
        return ImageFacts{};
    }
    if (u(0) == 'B' && u(1) == 'M') {
        // BITMAPINFOHEADER: width / height int32 at 18 / 22, bit count at 28 (inferred: Imagoo's BMP branch
        // is past what the decompile shows of DetectFormat).
        f.format = "Bmp";
        f.width = int(le32(d, 18));
        f.height = std::abs(int(int32_t(le32(d, 22))));
        f.bpp = u(28) | (u(29) << 8);
        return f;
    }
    return f;
}

// ---- writing (export) ---------------------------------------------------------------------------------------------------

namespace {

// soom_update_tags' names, verified with libroonmedia on MP3 / WAV / AIFF (ID3v2), FLAC (Xiph) and MP4.
const std::map<std::string, std::string> &id3Frames()
{
    static const std::map<std::string, std::string> m{
        {"TITLE", "TIT2"},   {"ALBUM", "TALB"},   {"ALBUMARTIST", "TPE2"}, {"ARTIST", "TPE1"}, {"TRACKNUMBER", "TRCK"},
        {"MEDIANUMBER", "TPOS"}, {"GENRE", "TCON"}, {"COMPOSER", "TCOM"}, {"YEAR", "TDRC"},   {"RELEASEDATE", "TDRL"},
        {"LABEL", "TPUB"},   {"ROONID", "TSID"},  {"ENCODER", "TSSE"},   {"USERTAGS", "TTAG"}, {"VERSION", "TVER"}};
    return m;
}
const std::map<std::string, std::string> &mp4Atoms()
{
    static const std::map<std::string, std::string> m{
        {"TITLE", "\xc2\xa9" "nam"}, {"ALBUM", "\xc2\xa9" "alb"}, {"ALBUMARTIST", "aART"}, {"ARTIST", "\xc2\xa9" "ART"},
        {"COMMENT", "\xc2\xa9" "cmt"}, {"GENRE", "\xc2\xa9" "gen"}, {"COMPOSER", "\xc2\xa9" "wrt"}, {"YEAR", "\xc2\xa9" "day"},
        {"LABEL", "\xc2\xa9" "lab"}, {"PART", "\xc2\xa9" "mvn"}, {"ROONID", "\xc2\xa9" "sid"}, {"USERTAGS", "\xc2\xa9" "tag"},
        {"ENCODER", "\xc2\xa9" "too"}, {"VERSION", "\xc2\xa9" "ver"}, {"WORK", "\xc2\xa9" "wrk"}};
    return m;
}
const std::map<std::string, std::string> &xiphNames()
{
    static const std::map<std::string, std::string> m{{"COMMENT", "DESCRIPTION"}, {"LABEL", "ORGANIZATION"}, {"USERTAGS", "TAGS"}, {"YEAR", "DATE"}};
    return m;
}

std::pair<std::string, std::string> numCount(const std::string &v)
{
    const size_t slash = v.find('/');
    return slash == std::string::npos ? std::pair(v, std::string()) : std::pair(v.substr(0, slash), v.substr(slash + 1));
}

TagLib::String tstr(const std::string &s) { return TagLib::String(s, TagLib::String::UTF8); }

// The cover's MIME type as Roon's writer names it (by the bytes, as Imagoo's DetectFormat): "" for anything else.
std::string coverMime(const Bytes &c)
{
    auto u = [&](size_t i) { return i < c.size() ? uint8_t(c[i]) : uint8_t(0); };
    if (c.starts_with("\x89PNG\r\n\x1a\n"))
        return "image/png";
    if (u(0) == 0xff && u(1) == 0xd8)
        return "image/jpeg";
    if (c.starts_with("GIF87a") || c.starts_with("GIF89a"))
        return "image/gif";
    if (c.starts_with("BM"))
        return "image/bmp";
    if (c.starts_with(std::string_view("II*\0", 4)) || c.starts_with(std::string_view("MM\0*", 4)))
        return "image/tiff";
    return {};
}

// keepWithoutCover: Roon's writer, given no cover, removes the APICs of MP3, AIFF and DSF files but leaves a WAV file's
// (soom_update_tags with HasValue false on files that had one).
void writeId3(TagLib::ID3v2::Tag *tag, const TagPairs &tags, const Bytes *cover, bool keepWithoutCover = false)
{
    for (const auto &[key, values] : grouped(tags)) {
        const std::string up = toUpperAscii(key);
        TagLib::StringList list;
        for (const std::string &v : values)
            list.append(tstr(v));
        if (up == "COMMENT") {
            tag->removeFrames("COMM");
            auto *c = new TagLib::ID3v2::CommentsFrame(TagLib::String::UTF8);
            c->setText(list.toString("; "));
            tag->addFrame(c);
        } else if (const auto it = id3Frames().find(up); it != id3Frames().end()) {
            const TagLib::ByteVector id(it->second.c_str(), 4);
            tag->removeFrames(id);
            auto *f = new TagLib::ID3v2::TextIdentificationFrame(id, TagLib::String::UTF8);
            f->setText(list);
            tag->addFrame(f);
        } else {
            if (auto *old = TagLib::ID3v2::UserTextIdentificationFrame::find(tag, tstr(up)))
                tag->removeFrame(old);
            auto *f = new TagLib::ID3v2::UserTextIdentificationFrame(tstr(up), list, TagLib::String::UTF8);
            tag->addFrame(f);
        }
    }
    if (cover) {
        // soom_update_tags (verified with the writer on JPEG, PNG, GIF, BMP and TIFF covers): one APIC, front cover, no
        // description, Latin-1, the MIME type sniffed from the bytes; anything else fails the write ("image must be in
        // one of these format: png, jpeg, gif, tiff, bmp").
        tag->removeFrames("APIC");
        auto *p = new TagLib::ID3v2::AttachedPictureFrame;
        p->setTextEncoding(TagLib::String::Latin1);
        p->setMimeType(coverMime(*cover));
        p->setType(TagLib::ID3v2::AttachedPictureFrame::FrontCover);
        p->setPicture(TagLib::ByteVector(cover->data(), unsigned(cover->size())));
        tag->addFrame(p);
    } else if (!keepWithoutCover) {
        tag->removeFrames("APIC");
    }
}

void writeXiph(TagLib::Ogg::XiphComment *x, const TagPairs &tags)
{
    for (const auto &[key, values] : grouped(tags)) {
        const std::string up = toUpperAscii(key);
        if ((up == "TRACKNUMBER" || up == "MEDIANUMBER") && values.size() == 1) {
            const auto [n, c] = numCount(values.front());
            const std::string numKey = up == "TRACKNUMBER" ? "TRACKNUMBER" : "DISCNUMBER";
            const std::string totKey = up == "TRACKNUMBER" ? "TRACKTOTAL" : "DISCTOTAL";
            x->addField(tstr(numKey), tstr(n), true);
            if (!c.empty())
                x->addField(tstr(totKey), tstr(c), true);
            continue;
        }
        const auto it = xiphNames().find(up);
        const TagLib::String name = tstr(it == xiphNames().end() ? up : it->second);
        x->removeFields(name);
        for (const std::string &v : values)
            x->addField(name, tstr(v), false);
    }
}

void writeMp4(TagLib::MP4::Tag *tag, const TagPairs &tags, const Bytes *cover)
{
    for (const auto &[key, values] : grouped(tags)) {
        const std::string up = toUpperAscii(key);
        TagLib::StringList list;
        for (const std::string &v : values)
            list.append(tstr(v));
        if (up == "TRACKNUMBER" || up == "MEDIANUMBER") {
            const auto [n, c] = numCount(values.front());
            tag->setItem(up == "TRACKNUMBER" ? "trkn" : "disk",
                         TagLib::MP4::Item(int(loom::base::parseInt32(n).value_or(0)), int(loom::base::parseInt32(c).value_or(0))));
        } else if (const auto it = mp4Atoms().find(up); it != mp4Atoms().end()) {
            tag->setItem(tstr(it->second), TagLib::MP4::Item(list));
        } else {
            tag->setItem(tstr("----:com.apple.iTunes:" + up), TagLib::MP4::Item(list));
        }
    }
    if (cover) {
        TagLib::MP4::CoverArtList arts;
        arts.append(TagLib::MP4::CoverArt(cover->starts_with("\x89PNG") ? TagLib::MP4::CoverArt::PNG : TagLib::MP4::CoverArt::JPEG,
                                          TagLib::ByteVector(cover->data(), unsigned(cover->size()))));
        tag->setItem("covr", TagLib::MP4::Item(arts));
    } else {
        tag->removeItem("covr");   // no cover: Roon's writer drops the file's own
    }
}

// Roon's writer leaves the PICTURE block right before the Vorbis comment (after STREAMINFO and a SEEKTABLE, wherever the
// old picture was: verified on files with the picture before and after the comment); TagLib appends pictures after the
// comment. The metadata keeps its size, so the blocks are put in that order in place, the rest as they were (the
// last-block flag moved to the new last one).
bool flacPicturesBeforeComment(const std::string &path)
{
    std::FILE *f = std::fopen(path.c_str(), "r+b");
    if (!f)
        return false;
    std::string head(4, '\0');
    struct Block {
        int type;
        std::string body;
    };
    std::vector<Block> blocks;
    bool ok = std::fread(head.data(), 1, 4, f) == 4 && head == "fLaC";
    size_t total = 0;
    for (bool last = false; ok && !last;) {
        unsigned char h[4];
        if (std::fread(h, 1, 4, f) != 4) {
            ok = false;
            break;
        }
        last = h[0] & 0x80;
        const size_t len = (size_t(h[1]) << 16) | (size_t(h[2]) << 8) | h[3];
        Block b{h[0] & 0x7f, std::string(len, '\0')};
        if (len && std::fread(b.body.data(), 1, len, f) != len) {
            ok = false;
            break;
        }
        total += 4 + len;
        blocks.push_back(std::move(b));
    }
    if (ok && blocks.size() > 2) {
        std::vector<Block> ordered, pictures;
        for (const Block &b : blocks)
            if (b.type == 6)
                pictures.push_back(b);
        bool placed = pictures.empty();
        for (const Block &b : blocks) {
            if (b.type == 6)
                continue;
            if (!placed && (b.type == 4 || b.type == 1)) {   // before the comment (or, without one, the padding)
                ordered.insert(ordered.end(), pictures.begin(), pictures.end());
                placed = true;
            }
            ordered.push_back(b);
        }
        if (!placed)
            ordered.insert(ordered.end(), pictures.begin(), pictures.end());
        bool same = true;
        for (size_t i = 0; i < blocks.size(); ++i)
            same = same && blocks[i].type == ordered[i].type && blocks[i].body == ordered[i].body;
        if (!same) {
            std::string out;
            out.reserve(total);
            for (size_t i = 0; i < ordered.size(); ++i) {
                const size_t len = ordered[i].body.size();
                out += char((i + 1 == ordered.size() ? 0x80 : 0) | ordered[i].type);
                out += char((len >> 16) & 0xff);
                out += char((len >> 8) & 0xff);
                out += char(len & 0xff);
                out += ordered[i].body;
            }
            ok = std::fseek(f, 4, SEEK_SET) == 0 && std::fwrite(out.data(), 1, out.size(), f) == out.size();
        }
    }
    return std::fclose(f) == 0 && ok;
}

} // namespace

bool writeTags(const std::string &path, const TagPairs &tags, const Bytes *cover)
{
    const std::string ext = extOf(path);
    if (ext == ".flac") {
        {
            TagLib::FLAC::File f(path.c_str());
            if (!f.isValid())
                return false;
            writeXiph(f.xiphComment(true), tags);
            if (cover || !f.pictureList().isEmpty()) {
                // soom_update_tags' PICTURE block (verified with metaflac on what Roon's writer wrote, for JPEG, PNG, GIF and
                // other bytes alike): picture type 0 (Other), no MIME type, no description, width / height / depth / colours 0,
                // the bytes as given; the old pictures go. Without a cover a file that had pictures gets one such block with
                // no data; one that had none stays without.
                f.removePictures();
                auto *p = new TagLib::FLAC::Picture;
                p->setType(TagLib::FLAC::Picture::Other);
                p->setMimeType(TagLib::String());
                p->setDescription(TagLib::String());
                p->setWidth(0);
                p->setHeight(0);
                p->setColorDepth(0);
                p->setNumColors(0);
                p->setData(cover ? TagLib::ByteVector(cover->data(), unsigned(cover->size())) : TagLib::ByteVector());
                f.addPicture(p);
            }
            if (!f.save())
                return false;
        }   // closed: Mac OS 9 has one writer to a file at a time
        return flacPicturesBeforeComment(path);
    }
    if (ext == ".mp3") {
        TagLib::MPEG::File f(path.c_str());
        if (!f.isValid())
            return false;
        if (cover && coverMime(*cover).empty())
            return false;
        writeId3(f.ID3v2Tag(true), tags, cover);
        return f.save(TagLib::MPEG::File::ID3v2, TagLib::File::StripNone);
    }
    if (ext == ".wav") {
        TagLib::RIFF::WAV::File f(path.c_str());
        if (!f.isValid())
            return false;
        if (cover && coverMime(*cover).empty())
            return false;
        writeId3(f.ID3v2Tag(), tags, cover, true);
        return f.save();
    }
    if (ext == ".aiff" || ext == ".aif") {
        TagLib::RIFF::AIFF::File f(path.c_str());
        if (!f.isValid())
            return false;
        if (cover && coverMime(*cover).empty())
            return false;
        writeId3(f.tag(), tags, cover);
        return f.save();
    }
    if (ext == ".dsf") {
        TagLib::DSF::File f(path.c_str());
        if (!f.isValid())
            return false;
        if (cover && coverMime(*cover).empty())
            return false;
        writeId3(f.tag(), tags, cover);
        return f.save();
    }
    if (ext == ".m4a" || ext == ".alac" || ext == ".mp4") {
        TagLib::MP4::File f(path.c_str());
        if (!f.isValid())
            return false;
        writeMp4(f.tag(), tags, cover);
        return f.save();
    }
    return false;   // Roon's own writer: unsupported formats fail the track
}

} // namespace loom::daemon2::media
