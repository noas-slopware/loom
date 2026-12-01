#include "CatalogCalls.h"

#include "Remoting.h"
#include "Wire.h"

#include "base/Strings.h"

namespace loom::intern2::calls {

namespace {

const std::string kRes = "ResultCallback";
const std::string kApi = "Sooloos.Broker.Api.";

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args, bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

// IList<T> struct member: integer(bodyLen) + flexInt(count) + the inline structs / values.
Bytes memberList(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

Bytes memberStrings(const std::vector<std::string> &xs)
{
    std::vector<Bytes> els;
    for (const std::string &s : xs)
        els.push_back(BinaryWriter().string(s).data());
    return memberList(els);
}

Bytes memberRefs(const std::vector<uint64_t> &oids)
{
    std::vector<Bytes> els;
    for (uint64_t o : oids)
        els.push_back(BinaryWriter().flexLong(o).data());
    return memberList(els);
}

// SharingCredit{Performer, Role} / SharingRelatedArtist{Performer, Relationship}.
Bytes creditList(Remoting &rem, const std::string &type, const std::string &roleMember, const std::vector<ShareCredit> &credits)
{
    std::vector<Bytes> els;
    for (const ShareCredit &c : credits)
        els.push_back(buildStruct(rem, kApi + type, {{"Performer", Value(c.performer)}, {roleMember, Value(c.role)}}));
    return memberList(els);
}

// The client's Quote: null for a blank quote, else {Quote = quote.Trim(), Author}.
void addQuote(Remoting &rem, Fields &f, const ShareQuote &q)
{
    const std::string text = loom::base::trimmed(q.quote);
    if (text.empty())
        return;
    Fields qf{{"Quote", Value(text)}};
    if (!q.author.empty())
        qf.push_back({"Author", Value(q.author)});
    f.push_back({"Quote", Value(buildStruct(rem, kApi + "SharingQuote", qf))});
}

void addString(Fields &f, const char *member, const std::string &v)
{
    if (!v.empty())
        f.push_back({member, Value(v)});
}

} // namespace

// ---- nugs ------------------------------------------------------------------------------------------------------------

Call nugsAllPerformanceYears()
{
    return mk("Nugs", "GetAllPerformanceYears", {"ResultCallback<IList<NugsDecade>>"}, {});
}

Call nugsArtistsByYear(int year)
{
    return mk("Nugs", "GetArtistsByYear", {"int", "ResultCallback<PartialList<NugsArtist>>"}, Args().integer(year).data());
}

Call nugsSongReleases(const std::string &song, int offset, int count)
{
    return mk("Nugs", "GetSongReleases", {"string", "int", "int", "ResultCallback<PartialList<AlbumLite>>"},
              Args().str(song).integer(offset).integer(count).data());
}

Call nugsReleasesByVenues(const std::vector<int> &venueIds, int offset, int count)
{
    std::vector<Bytes> els;
    for (int id : venueIds)
        els.push_back(BinaryWriter().integer(id).data());
    return mk("Nugs", "GetReleasesByVenues", {"IList<int>", "int", "int", "ResultCallback<PartialList<AlbumLite>>"},
              Args().collection(els).integer(offset).integer(count).data());
}

// ---- Live Radio ------------------------------------------------------------------------------------------------------

Call radioGetCategory(const Bytes &categoryId)
{
    return mk("Radio", "GetCategory", {"Sooid", "ResultCallback<RadioCategory>"}, Args().sooid(categoryId).data());
}

Call radioGetChannel(const Bytes &channelId)
{
    return mk("Radio", "GetChannel", {"Sooid", "ResultCallback<Channel>"}, Args().sooid(channelId).data());
}

Call radioBrowseCategories(Remoting &rem, const Bytes &profile, const Bytes &parentCategoryId)
{
    Fields f;
    if (!parentCategoryId.empty())
        f.push_back({"Category", Value(buildStruct(rem, kApi + "RadioCategory", {{"CategoryId", Value(parentCategoryId)}}))});
    return mk("Radio", "BrowseCategories", {"Sooid", "RadioBrowseCriteria", "ResultCallback<DataList<RadioCategory>>"},
              Args().sooid(profile).data() + buildStruct(rem, kApi + "RadioBrowseCriteria", f));
}

Call radioMakeStreamDefault(uint64_t channel, uint64_t stream)
{
    return mk("Radio", "MakeStreamDefault", {"Channel", "ChannelStream", kRes}, Args().ref(channel).ref(stream).data());
}

Call playChannelStream(uint64_t zone, const Bytes &profile, uint64_t channel, uint64_t stream)
{
    return mk("Transport", "PlayChannel", {"Zone", "Sooid", "Channel", "ChannelStream", "ResultCallback<PlayFeedback>"},
              Args().ref(zone).sooid(profile).ref(channel).ref(stream).data());
}

Call imagesAddImage(const Bytes &imageBytes)
{
    return mk("Images", "AddImage", {"byte[]", "ResultCallback<Image>"}, Args().bytes(imageBytes).data());
}

// ---- shell -----------------------------------------------------------------------------------------------------------

Call clientDataPut(const std::string &key, const std::string &value)
{
    return mk("ClientData", "Put", {"string", "string"}, Args().str(key).str(value).data(), false);
}

Call clientDataDelete(const std::string &key)
{
    return mk("ClientData", "Delete", {"string"}, Args().str(key).data(), false);
}

Call messageNotifySeen() { return mk("Message", "NotifySeen", {}, {}, false); }
Call messageNotifyEngaged() { return mk("Message", "NotifyEngaged", {}, {}, false); }
Call messageDismiss() { return mk("Message", "Dismiss", {}, {}, false); }
Call messagingGetMessages() { return mk("Messaging", "GetMessages", {kRes}, {}); }

Call translateShareLink(const Bytes &profile, const std::string &path, const std::string &query)
{
    return mk("Sharing", "TranslateShareLink", {"Sooid", "string", "string", "ResultCallback<TranslateShareLinkResponse>"},
              Args().sooid(profile).str(path).str(query).data());
}

Call setImportLocation(uint64_t location)
{
    return mk("Locations", "SetImportLocation", {"Location"}, Args().ref(location).data(), false);
}

// ---- export and share ------------------------------------------------------------------------------------------------

Call newImageShare(Remoting &rem)
{
    return mk("Sharing", "NewImageShare", {"ImageShareParameters", "ResultCallback<ImageShare>"},
              buildStruct(rem, kApi + "ImageShareParameters", {}));
}

Call generateAlbumImage(Remoting &rem, const AlbumShare &p)
{
    Fields f{{"Album", Value(p.album)}};
    addString(f, "ArtistName", p.artistName);
    addString(f, "AlbumTitle", p.albumTitle);
    if (p.rating)
        f.push_back({"Rating", Value(*p.rating)});
    addString(f, "Date", p.date);
    addQuote(rem, f, p.quote);
    f.push_back({"Credits", Value(creditList(rem, "SharingCredit", "Role", p.credits))});
    f.push_back({"Genres", Value(memberStrings(p.genres))});
    addString(f, "ReviewText", p.reviewText);
    addString(f, "Location", p.location);
    f.push_back({"LanguagePreferences", Value(memberStrings(p.languages))});
    return mk("ImageShare", "GenerateAlbumImage", {"GenerateAlbumImageParameters", kRes},
              buildStruct(rem, kApi + "GenerateAlbumImageParameters", f));
}

Call generateTrackImage(Remoting &rem, const TrackShare &p)
{
    Fields f{{"Track", Value(p.track)}};
    addString(f, "ArtistName", p.artistName);
    addString(f, "AlbumTitle", p.albumTitle);
    addString(f, "TrackTitle", p.trackTitle);
    addString(f, "Date", p.date);
    addString(f, "Location", p.location);
    addQuote(rem, f, p.quote);
    f.push_back({"Credits", Value(creditList(rem, "SharingCredit", "Role", p.credits))});
    if (!p.lyrics.empty())
        f.push_back({"Lyrics", Value(memberStrings(p.lyrics))});
    f.push_back({"LanguagePreferences", Value(memberStrings(p.languages))});
    return mk("ImageShare", "GenerateTrackImage", {"GenerateTrackImageParameters", kRes},
              buildStruct(rem, kApi + "GenerateTrackImageParameters", f));
}

Call generateArtistImage(Remoting &rem, const ArtistShare &p)
{
    Fields f{{"Artist", Value(p.artist)}};
    addString(f, "ArtistName", p.artistName);
    addQuote(rem, f, p.quote);
    f.push_back({"Albums", Value(memberRefs(p.albums))});
    f.push_back({"Similar", Value(creditList(rem, "SharingRelatedArtist", "Relationship", p.similar))});
    f.push_back({"Genres", Value(memberStrings(p.genres))});
    std::vector<Bytes> contents;
    for (const ShareContent &c : p.contents)
        contents.push_back(buildStruct(rem, kApi + "SharingArtistContent", {{"Header", Value(c.header)}, {"Content", Value(c.content)}}));
    f.push_back({"Contents", Value(memberList(contents))});
    f.push_back({"LanguagePreferences", Value(memberStrings(p.languages))});
    return mk("ImageShare", "GenerateArtistImage", {"GenerateArtistImageParameters", kRes},
              buildStruct(rem, kApi + "GenerateArtistImageParameters", f));
}

Call imageShareNotifyShared(uint64_t profileObject)
{
    return mk("ImageShare", "NotifyShared", {"Profile"}, Args().ref(profileObject).data(), false);
}

Call imageShareDestroy() { return mk("ImageShare", "Destroy", {}, {}, false); }

Call dumpToExcel(Remoting &rem, const std::string &member, const std::vector<uint64_t> &items, bool byLastName, bool preserveOrder,
                 const std::vector<std::string> &languages)
{
    Fields f{{member, Value(memberRefs(items))},
             {"OrderByLastFirstName", Value(byLastName)},
             {"OrderComposersByLastFirstName", Value(byLastName)},
             {"LanguagePreferences", Value(memberStrings(languages))},
             {"PreserveOrder", Value(preserveOrder)}};
    return mk("Library", "DumpToExcel2", {"DumpToExcelSpec", "ResultCallback<DumpToExcelResult>"},
              buildStruct(rem, kApi + "DumpToExcelSpec", f));
}

Call dumpSoundiiz(const std::string &baseType, const std::vector<uint64_t> &items)
{
    const std::string method = baseType == "AlbumBase" ? "DumpAlbumsSoundiiz" : baseType == "PerformerBase" ? "DumpPerformersSoundiiz"
                                                                                                             : "DumpTracksSoundiiz";
    return mk("Library", method, {"IList<" + baseType + ">", "ResultCallback<DumpToExcelResult>"}, Args().refCollection(items).data());
}

Call dumpPlaylistSoundiiz(uint64_t playlist)
{
    return mk("Library", "DumpPlaylistSoundiiz", {"Playlist", "ResultCallback<DumpToExcelResult>"}, Args().ref(playlist).data());
}

Call playlistItemsForPlayback()
{
    return mk("Playlist", "GetItemsForPlayback", {"PlaylistItem", "ResultCallback<IList<PlaylistItem>>"}, Args().ref(0).data());
}

} // namespace loom::intern2::calls
