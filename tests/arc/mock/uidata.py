"""UI mode for mockarc.py (`--ui`): enough Core data to drive every screen of a frontend.

Everything is built from the objects in the two captured fixtures (page-home.json, page-album.json), in the shapes of
docs/arc-protocol.md 5.6: album pages for any album, artist, playlist, mix, search, instant search and library browser
pages, /metadata, /tracks, the */tracks routes, /sync with playlists, recents and markers, a Continue Listening session,
real JPEG images, a second Core and a second profile. Off by default: the arcd tests see the plain mock.
"""
import hashlib, json, math, os, re, struct, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(HERE, "..", "fixtures")
EXTERNAL = re.compile(r"^https?://\S+\.(?:jpg|jpeg|png)$", re.I)

SECOND_CORE = {"coreId": "7a2b3c4d-5e6f-4a1b-9c2d-3e4f5a6b7c8d", "name": "Studio Core", "displayVersion": "2.76 (build 1732) production",
               "endpoints": [], "localEndpoints": [], "publicEndpoints": [],
               "clientData": {"accessStatus": "ok", "accountStatus": "loggedIn", "machineStatus": "licensed", "loadStatus": "ready",
                              "updateStatus": "upToDate", "currentSyncApiVersion": 8, "minSyncApiVersion": 4}}
SECOND_PROFILE = {"profileId": "66666666-7777-4888-9999-aaaaaaaaaaaa", "name": "Guest", "imageUrl": None}


def _h(s):
    return int(hashlib.sha1(s.encode()).hexdigest(), 16)


def _localize(v):
    """External image URLs (TIDAL, Google storage) become Core image keys, so they load from the mock offline."""
    if isinstance(v, dict):
        return {k: _localize(x) for k, x in v.items()}
    if isinstance(v, list):
        return [_localize(x) for x in v]
    if isinstance(v, str) and EXTERNAL.match(v):
        key = "".join(chr(97 + (b % 26)) for b in hashlib.sha1(v.encode()).digest()[:8])
        return f"api:image/{key}.__ROON_IMAGE_SIZE__.jpg"
    return v


def _png(w, h, c1, c2):
    rows = []
    cx, cy, r, t = w / 2, h / 2, min(w, h) * 0.2, max(1.0, min(w, h) / 60)
    for y in range(h):
        k = y / max(1, h - 1)
        px = bytes(int(c1[i] * (1 - k) + c2[i] * k) for i in range(3))
        row = bytearray(px * w)
        dy = y - cy
        if abs(dy) <= r + t / 2:   # the ring: the x ranges between the inner and the outer circle on this row
            outer = math.sqrt(max(0.0, (r + t / 2) ** 2 - dy * dy))
            inner = math.sqrt(max(0.0, (r - t / 2) ** 2 - dy * dy)) if abs(dy) < r - t / 2 else 0.0
            for x0, x1 in ((cx - outer, cx - inner), (cx + inner, cx + outer)):
                a, b = max(0, int(x0)), min(w, int(math.ceil(x1)))
                if b > a:
                    row[a * 3:b * 3] = b"\xff" * ((b - a) * 3)
        rows.append(b"\x00" + bytes(row))
    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xffffffff)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b""))



def with_links(album):
    """The album artist line as the Core links it (albumArtistWithLinks): each main artist's name a [[id|name]] token,
    the rest as written ("[[94:9:130343|Vera]] / [[94:9:188964|Ruth Birch]]" on a real Core)."""
    text = album.get("albumArtist") or ""
    for m in album.get("mainArtists") or []:
        name, aid = m.get("name"), m.get("artistId")
        if name and aid and name in text:
            text = text.replace(name, "[[%s|%s]]" % (aid, name), 1)
    return text

def localized(v, browse):
    """An answer as the Core gives it for these browse settings: artist names, and the biography of each text source asked
    for. Everybody here is a Japanese artist with an English name: Japanese is their native name, which wins wherever it is
    in the list; an album's artist line (albumArtist) stays the English text, as the Core's does while English is on."""
    langs = browse.get("localizationLanguages") or ["en"]
    lang = "ja" if "ja" in langs else langs[0]
    if isinstance(v, list) and v and isinstance(v[0], dict) and "type" in v[0]:
        bio = [f for f in v if f["type"] == "page.artist.biographyv2.tivo:en"]
        for src in browse.get("localizationContentSources") or []:
            if bio and not src.endswith(":en"):
                v = v + [{"type": "page.artist.biographyv2." + src, "id": None,
                          "value": dict(bio[0]["value"], text="From " + src, language=src.split(":")[1], sourceTitle=src)}]
    if lang == "en":
        return v
    def names(x):
        if isinstance(x, list):
            return [names(y) for y in x]
        if not isinstance(x, dict):
            return x
        out = {k: names(y) for k, y in x.items()}
        if isinstance(out.get("name"), str) and "artistId" in out:
            out["name"] += " [" + lang + "]"
        return out
    return names(v)


class UI:
    def __init__(self, track_ids):
        self.home = [_localize(f) for f in json.load(open(os.path.join(FIX, "page-home.json")))]
        self.album_fix = [_localize(f) for f in json.load(open(os.path.join(FIX, "page-album.json")))]
        self.albums, self.artists, self.tracks = {}, {}, {}
        for f in self.home + self.album_fix:
            t, v = f["type"], f.get("value")
            if t == "object.album": self.albums[f["id"]] = v
            elif t == "object.artist": self.artists[f["id"]] = v
            elif t == "object.track": self.tracks[f["id"]] = v
        self.album_fix_id = next(f["id"] for f in self.album_fix if f["type"] == "object.album")
        self.albums[self.album_fix_id]["imageUri"] = "api:image/fixalbum.__ROON_IMAGE_SIZE__.jpg"   # the recorded one has no cover
        frag = {f["type"]: f.get("value") for f in self.home}
        self.playlists = {}
        for k in ("page.home.roon_editorial_playlists", "page.home.tidal_playlists"):
            for p in (frag.get(k) or {}).get("playlists", []):
                self.playlists[p["playlistId"]] = p
        self.mixes = {m["mixId"]: m for m in (frag.get("page.home.your_daily_mixes") or {}).get("mixes", [])}
        # The user's own playlists (sync).
        covers = [a["imageUri"] for a in list(self.albums.values())[:12] if a.get("imageUri")]
        self.user_playlists = [
            {"playlistId": "130:0:mock-playlist-1", "name": "Songs for walking", "type": "roon", "curatedBy": None,
             "imageUris": covers[0:4], "coverImageUri": None, "isDownloadSupported": True, "lengthSeconds": 3121, "itemCount": 14},
            {"playlistId": "130:0:mock-playlist-2", "name": "夜の作業用", "type": "roon", "curatedBy": None,
             "imageUris": covers[4:8], "coverImageUri": None, "isDownloadSupported": True, "lengthSeconds": 2484, "itemCount": 11},
        ]
        # MobileSyncPlaylist fields the Core adds in /sync (owner, rights, folder).
        self.user_playlists.append({"playlistId": "130:0:mock-playlist-3", "name": "Late night", "type": "roon", "curatedBy": None,
                                    "imageUris": covers[8:12], "coverImageUri": None, "isDownloadSupported": True, "lengthSeconds": 512, "itemCount": 2,
                                    "parentId": "131:0:mock-folder-road"})
        for p in self.user_playlists:
            p.setdefault("parentId", "131:0:mock-folder-root")
            p.update({"canEdit": True, "canDelete": True, "modificationTime": "2026-12-01T10:00:00.0000000Z", "focusFilterBlob": None})
            self.playlists[p["playlistId"]] = p
        # Playlist folders (MobileSyncPlaylistFolder, [core] SyncPlaylistFolders): the TIDAL folder of a TIDAL login
        # (not a Roon folder: no edits) and one of the user's own folders holding "Late night".
        # The Core's folder tree hangs from a folder named "root" (no parent): ARC's Playlists page is its children
        # ([app] Playlist._getRootFolderInternal: name == "root" && parentId == null).
        root = "131:0:mock-folder-root"
        self.playlist_folders = {
            root: {"playlistFolderId": root, "name": "root", "folderType": "custom", "modificationTime": "2026-12-01T10:00:00.0000000Z", "parentId": None,
                   "childrenIds": ["131:0:mock-folder-tidal", "131:0:mock-folder-road", "130:0:mock-playlist-1", "130:0:mock-playlist-2"],
                   "canEdit": True, "canDelete": False, "allowSubFolders": True, "canAddContent": True, "isVisible": True},
            "131:0:mock-folder-tidal": {"playlistFolderId": "131:0:mock-folder-tidal", "name": "TIDAL", "folderType": "tidal",
                                        "modificationTime": "0001-01-01T00:00:00.0000000", "parentId": root, "childrenIds": [],
                                        "canEdit": False, "canDelete": False, "allowSubFolders": False, "canAddContent": True, "isVisible": True},
            "131:0:mock-folder-road": {"playlistFolderId": "131:0:mock-folder-road", "name": "Road trips", "folderType": "custom",
                                       "modificationTime": "2026-12-01T10:00:00.0000000Z", "parentId": root, "childrenIds": ["130:0:mock-playlist-3"],
                                       "canEdit": True, "canDelete": True, "allowSubFolders": True, "canAddContent": True, "isVisible": True},
        }
        self.markers = {}
        # Playlists and tags made or edited through /sync mutations (createPlaylist/editPlaylist/createTag/editTag);
        # nothing here until a client sends one, so untouched syncs answer exactly as before.
        self.created_playlists, self.playlist_items, self.tags = [], {}, {}
        self.track_ids = track_ids
        self.images = {}
        # Compositions and folders: captured from the real Core (gitignored fixtures), objects made up for the ids the
        # composition browser lists but /metadata was not captured for.
        self.comp_browser = self._fix("page-compositionbrowser.json")
        self.comp_page = self._fix("page-composition.json")
        self.compositions = {f["id"]: f["value"] for f in self._fix("page-composition-objects.json") + self.comp_page
                             if f["type"] == "object.composition"}
        filt = next((f["value"] for f in self.comp_browser if f["type"] == "page.compositionbrowser.items.filter"), {}) or {}
        for cid, keys in filt.items():
            if cid not in self.compositions:
                self.compositions[cid] = {"compositionId": cid, "source": "Local", "title": keys[0] if keys else cid, "performanceCount": 1,
                                          "imageUri": None, "composers": [{"artistId": None, "source": "Local", "name": n, "nativeName": n,
                                                                           "lastFirstName": n, "avatarUri": None, "photoUri": None,
                                                                           "composerPopularity": 0, "artistPopularity": 0, "isNameOnly": True}
                                                                          for n in keys[1:2]],
                                          "compositionStartDate": None, "compositionEndDate": None, "instrumentation": None}
        # Composers seen on the composition page (their artist pages are composer pages); not in the artist browser.
        self.composer_objs = {f["id"]: f["value"] for f in self.comp_page if f["type"] == "object.artist"
                              and any(f["id"] == (c.get("artistId")) for x in self.compositions.values() for c in x.get("composers") or [])}
        self.performer_objs = {f["id"]: f["value"] for f in self.comp_page if f["type"] == "object.artist"}
        # A real Core's "Gymnopédies (3), for piano (also orchestrated by Debussy)" (comp_page): 2 performances in the library
        # (the object's performanceCount, what ARC's header shows), 154 recordings in the list's filterInfo (streaming ones
        # too), 9:40 long (ARC: "Modern, 9 minutes").
        self.comp_info = {"174:9:3217933": {"lengthSeconds": 580, "period": "Modern", "form": "Piano piece", "compositionStartDate": "18880000",
                                            "compositionEndDate": None, "isClassical": True, "filterInfo": {"isCompleteCount": 150, "isNotCompleteCount": 4}}}
        if "174:9:3217933" in self.compositions:
            self.compositions["174:9:3217933"] = dict(self.compositions["174:9:3217933"], performanceCount=2, compositionStartDate="18880000",
                composers=[{"artistId": "122:9:mock-satie", "source": "Local", "name": "Erik Satie", "nativeName": "Erik Satie", "lastFirstName": "Satie, Erik",
                            "avatarUri": None, "photoUri": None, "composerPopularity": 0.9, "artistPopularity": 0.5, "isNameOnly": False}])
        self.folder_browser = self._fix("page-folderbrowser.json")
        self.folder_root = self._fix("page-folderdetails-root.json")
        self.folder_leaf = self._fix("page-folderdetails-leaf.json")
        # Listen Later and search history live in /sync, like on the Core.
        now = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
        self.listen_later = {("album", a): {"objectId": a, "objectType": "album", "profileId": None, "timestamp": now, "status": "listenLater"}
                             for a in sorted(self.albums)[5:8]}
        self.search_recents = {}
        for i, q in enumerate(["ka", "Vera"]):
            rid = f"5:2:search{i}"
            self.search_recents[rid] = {"profileId": None, "recentId": rid, "time": now, "count": 1, "type": "search", "text": q}
        self.cl_dismissed = False
        self.radio = {}   # sessionId -> {zoneId, type, objectId, served}

    @staticmethod
    def _fix(name):
        path = os.path.join(FIX, name)
        return [_localize(f) for f in json.load(open(path))] if os.path.exists(path) else []

    # ---- helpers --------------------------------------------------------------------------------

    def obj(self, oid):
        for kind, table in (("album", self.albums), ("artist", self.artists), ("track", self.tracks), ("composition", self.compositions),
                            ("artist", self.performer_objs)):
            if oid in table:
                return kind, table[oid]
        return None, None


    def album_tracks(self, aid):
        if aid == self.album_fix_id:
            order = [t["trackId"] for t in next(f["value"] for f in self.album_fix if f["type"] == "page.album.tracks")["tracks"]]
            return [self.tracks[t] for t in order if t in self.tracks]
        own = [t for t in self.tracks.values() if (t.get("album") or {}).get("albumId") == aid]
        if own:
            return sorted(own, key=lambda t: (t.get("mediaNumber") or 1, t.get("trackNumber") or 0))
        a = self.albums.get(aid)
        if not a:
            return []
        n = 1 if a.get("albumType") == "Single" else 4 + _h(aid) % 8
        out = []
        for i in range(n):
            tid = f"{aid.split(':')[0]}t:9:{_h(aid) % 100000}{i + 1:02}"
            t = {"trackId": tid, "source": a.get("source"), "contentSource": a.get("contentSource"),
                 "title": a["title"] if n == 1 else f"{a['title']} ({i + 1})",
                 "album": {k: a.get(k) for k in ("albumId", "title", "albumArtist", "mainArtists", "imageUri", "releaseDate",
                                                  "originalReleaseDate", "isClassical", "isComposerRelevant")},
                 "composition": None, "lengthSeconds": 150 + _h(tid) % 200,
                 "credits": [{"artist": {k: m.get(k) for k in ("artistId", "name", "avatarUri", "photoUri")}, "role": "Primary Artist",
                              "localizedRole": {"name": "Primary Artist"}, "type": "MainPerformer"} for m in a.get("mainArtists", [])],
                 "hasLyrics": i == 0, "hasLRC": False, "isPick": False, "isLive": False, "containsExplicitContent": False,
                 "isDownloadSupported": False, "playbackTrackId": tid, "isAvailableForPlayback": True, "trackNumber": i + 1,
                 "mediaNumber": 1, "discImageUri": None, "partName": None}
            self.tracks[tid] = t
            out.append(t)
        return out

    def some_tracks(self, seed, n):
        pool = sorted(self.tracks)
        start = _h(seed) % max(1, len(pool))
        ids = [pool[(start + i * 7) % len(pool)] for i in range(min(n, len(pool)))]
        return [self.tracks[i] for i in dict.fromkeys(ids)]

    def some_albums(self, seed, n):
        pool = sorted(self.albums)
        start = _h(seed) % len(pool)
        return [{"albumId": pool[(start + i * 13) % len(pool)]} for i in range(n)]

    def objects_for(self, ids):
        out = []
        for oid in ids:
            kind, v = self.obj(oid)
            if kind:
                out.append({"type": "object." + kind, "id": oid, "value": v})
        return out

    # ---- pages ----------------------------------------------------------------------------------

    def page(self, name, req):
        if name == "home":
            return self.home
        if name == "genrebrowser":   # addition (doc 5.6 page.genrebrowser.items): the mock's genres with album counts
            items = [{"genre": {"name": g, "localizedName": g, "imageUri": None, "parentGenre": None},
                      "sortKeys": {"name": g.lower(), "albumCount": sum(1 for a in self.albums if self.album_genre(a) == g)}, "textFilterKeys": [g.lower()]}
                     for g in self.GENRES]
            return [{"type": "page.genrebrowser.items", "id": None, "value": {"items": items}}]
        if name == "album":
            aid = req.get("albumId")
            if aid == self.album_fix_id:
                return self.album_fix
            a = self.albums.get(aid)
            if not a:
                return [{"type": "page.not_found", "id": aid, "value": None}]
            tracks = self.album_tracks(aid)
            rec = self.some_albums(aid, 8)
            frags = [{"type": "object.album", "id": aid, "value": a}] + [{"type": "object.track", "id": t["trackId"], "value": t} for t in tracks]
            frags += self.objects_for([r["albumId"] for r in rec])
            frags += [{"type": "page.album.info", "id": None, "value": {
                          "albumId": aid, "mainArtistsIds": a.get("mainArtistsIds", []), "rating": None, "tags": [], "genres": [],
                          "localizedGenres": [{"name": "Pop/Rock"}], "recordingStartDate": None, "recordingEndDate": None,
                          "releaseCatalogNumber": None, "releaseProductCode": None, "labels": ["Mock Records"], "isIdentified": True,
                          "albumArtistWithLinks": with_links(a), "addedDate": None}},
                      {"type": "page.album.tracks", "id": None, "value": {"tracks": [
                          {"trackId": t["trackId"], "isTrackHidden": False, "isCompositionInteresting": False, "sectionName": None,
                           "partName": None, "credits": t["credits"]} for t in tracks]}},
                      {"type": "page.album.review", "id": None, "value": None},
                      {"type": "page.album.reviewv2.tivo:en", "id": None, "value": {
                          "text": f"{a.get('title')} was taped in one night.", "author": "Ben Mock", "language": "en", "sourceTitle": "TiVo", "sourceUrl": None}},
                      {"type": "page.album.recommended_for_you", "id": None, "value": {"albums": rec}}]
            # A real Core (Quiet Window): similar_artists with touchstones and credits.creditedOn, artists not carried (docs/arc-ux.md 43).
            sim = [x for x in sorted(self.artists) if x not in (a.get("mainArtistsIds") or [])][_h(aid) % 30:][:6]
            names = [v.get("name") for v in self.artists.values()]
            credited = [x for x in (a.get("mainArtistsIds") or []) if x in self.artists] + sim[-1:]
            frags += [{"type": "page.album.similar_artists", "id": None, "value": {"artists": [
                          {"artistId": x, "touchstones": names[i:i + 2]} for i, x in enumerate(sim)]}},
                      {"type": "page.album.credits", "id": None, "value": {"creditedOn": [
                          {"artistId": x, "types": ["MainPerformer"], "roles": ["Primary Artist" if i == 0 else "Vocals"],
                           "localizedRoles": [{"name": "Primary Artist" if i == 0 else "Vocals"}], "trackIds": []} for i, x in enumerate(credited)],
                          "alsoPerformsOn": [], "composers": [], "production": []}}]
            if a.get("albumType") == "Single":   # addition: a single's discography block (doc 5.6 one-boxes)
                disc = self.some_albums(aid + "s", 6)
                mine = [{"albumId": x} for x in sorted(self.albums) if x.startswith("47:")][:4]
                frags += self.objects_for([x["albumId"] for x in disc + mine])
                frags += [{"type": "page.album.selected_discography", "id": None, "value": {"albums": disc, "isFallback": False}},
                          {"type": "page.album.selected_discography_in_library", "id": None, "value": {"albums": mine}}]
            return frags
        if name == "artist" and req.get("artistId") in self.composer_objs:
            return self.composer_page(req.get("artistId"))
        if name == "artist":
            aid = req.get("artistId")
            ar = self.artists.get(aid)
            if not ar:
                return [{"type": "page.not_found", "id": aid, "value": None}]
            own = [x for x, a in self.albums.items() if aid in (a.get("mainArtistsIds") or [])] or [x["albumId"] for x in self.some_albums(aid, 5)]
            own = list(dict.fromkeys(own + [x["albumId"] for x in self.some_albums(aid + "lib", 9)]))
            tracks = [t for t in self.tracks.values() if any((c.get("artist") or {}).get("artistId") == aid for c in t.get("credits", []))] or self.some_tracks(aid, 5)
            tracks = list({t["trackId"]: t for t in tracks + self.some_tracks(aid + "p", 18)}.values())[:18]
            rec = [x["albumId"] for x in self.some_albums(aid + "r", 8)]
            fans = [x["albumId"] for x in self.some_albums(aid + "f", 30)]
            similar = [a for a in sorted(self.artists) if a != aid][_h(aid) % 20:][:8]
            member_of = [a for a in sorted(self.artists) if a not in similar and a != aid][:2]
            name = ar.get("name") or ""
            # A real Core (Mina): library_albums in groups mainAlbums / otherAlbums / appearanceAlbums, sort keys as strings led
            # by the key ("5816\nchoko\t..."); the page carries neither those albums nor the similar artists or the groups
            # of Member of (ARC reads them with /metadata, docs/arc-ux.md 41); similar artists with their touchstones.
            def keys(x, i):
                a = self.albums[x]
                return {"popularity": f"{(_h(x) % 9000) + 100}\n{name}\t{a.get('title')}", "date": f"{(a.get('releaseDate') or '00000000')[:10].replace('-', '')}\n{name}\t{a.get('title')}",
                        "albumTitle": f"{a.get('title')}\n{name}\t{i}"}
            groups = [("mainAlbums", own[:-3]), ("otherAlbums", own[-3:-1]), ("appearanceAlbums", own[-1:])]
            groups = [(t, sorted(ids, key=lambda x: -(_h(x) % 9000))) for t, ids in groups]   # ArtistPage.cs: Popularity, descending
            names = [self.artists[a].get("name") for a in sorted(self.artists) if a != aid]
            frags = [{"type": "object.artist", "id": aid, "value": ar}]
            frags += self.objects_for(rec + fans) + [{"type": "object.track", "id": t["trackId"], "value": t} for t in tracks]
            frags += [{"type": "page.artist.info", "id": None, "value": {"artistId": aid, "birthDate": None, "deathDate": None, "birthPlace": None,
                                                                         "genres": [], "localizedGenres": [], "isInLibrary": True, "type": "Group", "tags": []}},
                      {"type": "page.artist.popular_tracks", "id": None, "value": {"tracks": [{"trackId": t["trackId"]} for t in tracks]}},
                      {"type": "page.artist.library_albums", "id": None, "value": {"groups": [
                          {"type": t, "collaboratorName": None, "items": [{"albumId": x, "sortKeys": keys(x, i)} for i, x in enumerate(ids)]}
                          for t, ids in groups if ids]}},
                      {"type": "page.artist.recommended_albums", "id": None, "value": {"isComposer": False, "appearsOnAlbumIds": [],
                                                                                       "latestAlbumIds": rec[:4], "recommendedAlbumIds": rec[4:]}},
                      {"type": "page.artist.similar_artists", "id": None, "value": {"artists": [
                          {"artistId": a, "touchstones": names[(i * 3) % len(names):][:3]} for i, a in enumerate(similar)]}},
                      {"type": "page.artist.around_the_web", "id": None, "value": {"refs": [
                          {"type": "Twitter", "url": "https://twitter.com/mock"}, {"type": "YouTube", "url": "https://youtube.com/mock"},
                          {"type": "Discogs", "url": "https://discogs.com/mock"}, {"type": "OfficialWebsite", "url": "https://example.com/mock"}]}},
                      {"type": "page.artist.member_of", "id": None, "value": {"artists": [{"artistId": a} for a in member_of]}},
                      {"type": "page.artist.new_releases_for_fans_of", "id": None, "value": {"albums": [{"albumId": x} for x in fans]}}]
            if _h(aid) % 4:   # three in four have a biography (invented)
                frags.append({"type": "page.artist.biographyv2.tivo:en", "id": None, "value": {
                    "text": f"{name} started out in a harbor town.", "author": "Ada Mock", "language": "en", "sourceTitle": "TiVo", "sourceUrl": None}})
            if aid == self.nugs_artist():
                shows = self.shows_of(aid)
                frags += self.objects_for([x["albumId"] for x in shows[:15]])
                frags += [{"type": "page.artist.latest_live_shows", "id": None, "value": {"shows": [{"albumId": x["albumId"]} for x in shows[:15]]}},
                          {"type": "page.artist.popular_live_shows", "id": None, "value": {"shows": [{"albumId": x["albumId"]} for x in shows[3:8]]}}]
            return frags
        if name == "playlist":
            p = self.playlists.get(req.get("playlistId"))
            if not p:
                return [{"type": "page.not_found", "id": req.get("playlistId"), "value": None}]
            tracks = self.playlist_tracks(p["playlistId"])
            items = self.playlist_items.get(p["playlistId"]) or [{"playlistItemId": i, "trackId": t["trackId"]} for i, t in enumerate(tracks)]
            return ([{"type": "object.track", "id": t["trackId"], "value": t} for t in tracks]
                    + [{"type": "page.playlist.info", "id": None, "value": {"playlist": p, "externalLink": None, "description": None, "genres": []}},
                       {"type": "page.playlist.items", "id": None, "value": {"items": items}}])
        if name == "mix":
            m = self.mixes.get(req.get("mixId"))
            if not m:
                return [{"type": "page.not_found", "id": req.get("mixId"), "value": None}]
            tracks = self.some_tracks(m["mixId"], 12)
            # MixItem: one per entry of the mix; a work in parts is one entry with several tracks.
            items = [{"tracks": [{"trackId": t["trackId"]} for t in part]} for part in [tracks[:2]] + [[t] for t in tracks[2:]]]
            return ([{"type": "object.track", "id": t["trackId"], "value": t} for t in tracks]
                    + [{"type": "page.mix.info", "id": None, "value": {"mix": m}},
                       {"type": "page.mix.items", "id": None, "value": {"items": items}}])
        if name == "search":
            return self.search(req.get("q", ""), full=True)
        if name == "instantsearch":
            return self.search(req.get("q", ""), full=False)
        if name == "searchlanding":
            return [{"type": "page.searchlanding.services", "id": None, "value": {"services": ["tidal"]}}]
        m = re.fullmatch(r"(album|artist|track|composer)browser", name)
        if m:
            return self.browser(m.group(1), req)
        if name == "compositionbrowser":
            keep = self.criteria_keep("composition", req)
            if not self.comp_browser:
                return [{"type": "page.not_found", "id": None, "value": None}]
            focus = set(self.focus_keep("composition", (req or {}).get("focusCriteria") or {}))
            if len(focus) < len(self.compositions):   # Focus (addition, doc 5.5)
                keep = focus if keep is None else keep & focus
            return self._keep_frags(self.comp_browser, keep) if keep is not None else self.comp_browser
        if name == "composition":
            cid = req.get("compositionId")
            if self.comp_page and any(f["type"] == "object.composition" and f["id"] == cid for f in self.comp_page):
                return self.comp_page
            c = self.compositions.get(cid)
            if not c:
                return [{"type": "page.not_found", "id": cid, "value": None}]
            tracks = self.some_tracks(cid, 4)
            return ([{"type": "object.composition", "id": cid, "value": c}] + [{"type": "object.track", "id": t["trackId"], "value": t} for t in tracks]
                    + [{"type": "page.composition.info", "id": None, "value": dict({"compositionId": cid, "period": None, "form": None, "genres": []},
                                                                                      **{k: v for k, v in self.comp_info.get(cid, {}).items() if k != "filterInfo"})},
                       {"type": "page.composition.parts", "id": None, "value": {"parts": []}}])
        if name == "genre":   # addition (doc 20.3)
            return self.genre_page(req)
        if name in ("liveradio", "station", "stationbrowser"):
            return self.radio_page(name, req)
        if name == "folderbrowser":
            return self.folder_browser
        if name == "folderdetails":
            return self.folder_details(req.get("contentLocation") or {})
        return [{"type": "page.not_found", "id": None, "value": None}]

    def playlist_tracks(self, pid):
        if pid in self.playlist_items:
            return [self.tracks[i["trackId"]] for i in self.playlist_items[pid] if i["trackId"] in self.tracks]
        if pid in self.track_ids:
            return []
        n = self.playlists[pid].get("itemCount") or 10
        # Never the fixture album's own tracks: the tests add one of them to a playlist and expect no duplicate.
        own = {f["id"] for f in self.album_fix if f["type"] == "object.track"}
        return [t for t in self.some_tracks(pid, min(n, 20) + len(own)) if t["trackId"] not in own][:min(n, 20)]

    def search(self, q, full):
        ql = q.lower().strip()
        hit = lambda *s: ql and any(ql in (x or "").lower() for x in s)
        artists = [a for a, v in self.artists.items() if hit(v.get("name"), v.get("nativeName"))][:20]
        albums = [a for a, v in self.albums.items() if hit(v.get("title"), v.get("albumArtist"))][:20]
        tracks = [t for t, v in self.tracks.items() if hit(v.get("title"), (v.get("album") or {}).get("title"))][:20]
        if not full:
            items = [{"artist": {"artistId": a}} for a in artists[:3]] + [{"album": {"albumId": a}} for a in albums[:4]] + [{"track": {"trackId": t}} for t in tracks[:3]]
            return self.objects_for(artists[:3] + albums[:4] + tracks[:3]) + [{"type": "page.instantsearch.results", "id": None, "value": {"items": items[:10]}}]
        top = {k: None for k in ("album", "track", "artist", "composer", "composition", "libraryAlbum", "libraryTrack", "libraryArtist", "libraryComposer", "libraryComposition")}
        if artists: top["artist"] = {"artistId": artists[0]}
        elif albums: top["album"] = {"albumId": albums[0]}
        elif tracks: top["track"] = {"trackId": tracks[0]}
        # A real Core ("Mina"): each section's main list in the Core's order (library items ranked in it), the library list
        # apart and in its own order; composers under artists / libraryArtists; Compositions and Genres after them.
        composers = [a for a, v in list(self.performer_objs.items()) + list(self.artists.items()) if hit(v.get("name"))][:6][::-1]
        comps = [c for c, v in self.compositions.items() if hit(v.get("title"))][:20]
        genres = [g for g in self.GENRES if hit(g)]
        lib = lambda ids: sorted(ids)[:3]
        return (self.objects_for(list(dict.fromkeys(artists + albums + tracks + composers + comps)))
                + [{"type": "page.search.top_result", "id": None, "value": top},
                   {"type": "page.search.artists", "id": None, "value": {"artists": [{"artistId": a} for a in artists], "libraryArtists": [{"artistId": a} for a in lib(artists)]}},
                   {"type": "page.search.albums", "id": None, "value": {"albums": [{"albumId": a} for a in albums], "libraryAlbums": [{"albumId": a} for a in lib(albums)]}},
                   {"type": "page.search.tracks", "id": None, "value": {"tracks": [{"trackId": t} for t in tracks], "libraryTracks": [{"trackId": t} for t in lib(tracks)]}},
                   {"type": "page.search.composers", "id": None, "value": {"artists": [{"artistId": a} for a in composers], "libraryArtists": [{"artistId": a} for a in lib(composers)]}},
                   {"type": "page.search.compositions", "id": None, "value": {"compositions": [{"compositionId": c} for c in comps], "libraryCompositions": []}},
                   {"type": "page.search.genres", "id": None, "value": {"genres": [{"name": g, "localizedName": g, "imageUri": None} for g in genres]}}])

    def favorites(self, object_type, profile):
        return {k[1] for k, m in self.markers.items() if k[2] == "favorite" and k[0] == object_type and m.get("profileId") in (None, profile)}

    def criteria_keep(self, kind, req):
        """The ids a browser's focusCriteria keep (None = all): requireFavorite (the heart), requireTagIds (the tag filter,
        [core] *QueryCriteriaHelpers), requireDownloadedIds (the album browser's download filter)."""
        fc = (req or {}).get("focusCriteria") or {}
        keep = None
        if fc.get("requireFavorite"):
            keep = self.favorites("artist" if kind == "composer" else kind, (req or {}).get("profileId"))
        if fc.get("requireTagIds"):
            obj = "artist" if kind == "composer" else kind
            ids = {i["objectId"] for t in fc["requireTagIds"] for i in (self.tags.get(t) or {}).get("items", []) if i.get("objectType") == obj}
            keep = ids if keep is None else keep & ids
        # An empty list is no filter: ARC sends requireDownloadedIds [] with every default focusCriteria (doc 5.1, [cap] L7).
        if kind == "album" and fc.get("requireDownloadedIds"):
            ids = set(fc.get("requireDownloadedIds") or [])
            keep = ids if keep is None else keep & ids
        return keep

    @staticmethod
    def _keep_frags(frags, keep):
        out = []
        for f in frags:
            v = f.get("value")
            if ".items.sorted." in f["type"]:
                v = dict(v, primarySort=[x for x in v.get("primarySort", []) if x in keep], fallbackSort=[x for x in v.get("fallbackSort", []) if x in keep])
                v.pop("ascendingIndex", None); v.pop("descendingIndex", None)
            elif f["type"].endswith(".items.filter"):
                v = {k: x for k, x in v.items() if k in keep}
            elif f["type"].endswith(".items.is_classical"):
                v = {k: [x for x in ids if x in keep] for k, ids in v.items()}
            elif f["type"].endswith(".focus_query_info"):
                v = dict(v, totalCount=len(keep))
            out.append(dict(f, value=v))
        return out

    def browser(self, kind, req=None):
        def idx(ids, key):
            out, last = [], None
            for i, x in enumerate(ids):
                c = (key(x) or "#")[:1].upper()
                c = c if c.isalpha() and c.isascii() else "#"
                if c != last:
                    out.append({"offset": i, "text": c}); last = c
            return out
        if kind == "album":
            table = self.albums
            title = lambda x: table[x].get("title") or ""
            sub = lambda x: (table[x].get("albumArtist") or "") + "|" + " ".join(m.get("nativeName") or "" for m in table[x].get("mainArtists", []))
            sorts = {"album_title": sorted(table, key=lambda x: title(x).lower()), "album_artist": sorted(table, key=lambda x: sub(x).lower()),
                     "date_added": sorted(table, key=lambda x: -_h(x) % 997), "date": sorted(table, key=lambda x: table[x].get("releaseDate") or "", reverse=True),
                     "most_played": sorted(table, key=lambda x: _h(x + "p")), "most_played_ascending": sorted(table, key=lambda x: -_h(x + "p"))}
            first = {"album_title": title, "album_artist": sub}
        elif kind in ("artist", "composer"):
            table = self.artists if kind == "artist" else {a: v for a, v in self.artists.items() if a.startswith("122:")} or self.artists
            title = lambda x: table[x].get("name") or ""
            sub = lambda x: ""
            count = "album_count" if kind == "artist" else "composition_count"
            sorts = {"name": sorted(table, key=lambda x: title(x).lower()), "most_played": sorted(table, key=lambda x: _h(x)),
                     "most_played_ascending": sorted(table, key=lambda x: -_h(x)),
                     count: sorted(table, key=lambda x: -(_h(x + "c") % 40)), count + "_ascending": sorted(table, key=lambda x: _h(x + "c") % 40)}
            first = {"name": title}
        else:
            table = self.tracks
            title = lambda x: table[x].get("title") or ""
            sub = lambda x: ((table[x].get("album") or {}).get("albumArtist") or "")
            sorts = {"track_title": sorted(table, key=lambda x: title(x).lower()), "album_artist": sorted(table, key=lambda x: sub(x).lower()),
                     "album_title": sorted(table, key=lambda x: ((table[x].get("album") or {}).get("title") or "").lower()),
                     "most_played": sorted(table, key=lambda x: _h(x))}
            first = {"track_title": title, "album_artist": sub}
        keep = self.criteria_keep(kind, req)   # heart, tag and download filters of ARC's browsers
        if keep is not None:
            sorts = {k: [x for x in ids if x in keep] for k, ids in sorts.items()}
            table = {x: v for x, v in table.items() if x in keep}
        fc = (req or {}).get("focusCriteria") or {}
        keep = set(self.focus_keep(kind, fc, (req or {}).get("profileId")))   # Focus (addition, doc 5.5)
        if kind != "composer" or any(self._wanted(fc, k) for k in fc if k.startswith(("require", "exclude")) and isinstance(fc[k], list)):
            sorts = {k: [x for x in ids if x in keep] for k, ids in sorts.items()}
            table = {x: v for x, v in table.items() if x in keep}
        frags = []
        for key, ids in sorts.items():
            v = {"primarySort": ids, "fallbackSort": []}
            if key in first:
                v["ascendingIndex"] = idx(ids, first[key])
                v["descendingIndex"] = idx(list(reversed(ids)), first[key])
            frags.append({"type": f"page.{kind}browser.items.sorted.{key}", "id": None, "value": v})
        # Text filter keys as the Core builds them (TextFilterKeys): albums [title, artist|native], tracks [album title,
        # album artist|native, track title], performers [name|native]. Rows are drawn from the objects (/metadata), never these.
        def keys(x):
            v = table[x]
            if kind == "album":
                return [title(x), sub(x)]
            if kind == "track":
                a = v.get("album") or {}
                return [a.get("title") or "", (a.get("albumArtist") or "") + "|", v.get("title") or ""]
            return [(v.get("name") or "") + "|" + (v.get("nativeName") or "")]
        frags.append({"type": f"page.{kind}browser.items.filter", "id": None, "value": {x: keys(x) for x in table}})
        if kind == "album":   # LibraryAlbum.IsExportSupported: library files only
            frags.append({"type": "page.albumbrowser.items.is_download_supported", "id": None,
                          "value": {"albumIds": [x for x in table if (table[x].get("source") or "Local") == "Local"]}})
        if kind == "composer":   # addition: the Core's classical composers of this list (every second one, by name)
            frags.append({"type": "page.composerbrowser.items.is_classical", "id": None,
                          "value": {"artistIds": [x for i, x in enumerate(sorts["name"]) if i % 2 == 0]}})
        frags.append({"type": f"page.{kind}browser.focus_query_info", "id": None, "value": {"totalCount": len(table)}})
        return frags

    # ---- Focus and the genre page (additions: requests no earlier client sent) --------------------------------------

    GENRES = ["Pop/Rock", "Jazz", "Electronic", "Stage & Screen", "Classical", "Rap"]
    COUNTRIES, FORMS = ["Japan", "France", "Brazil", "Norway"], ["Song", "Ballet", "Piano piece"]
    PERIODS, SCORINGS = ["Modern", "Romantic"], ["piano", "orchestra"]
    LOCATION = {"name": "Music", "id": "3c4d5e6f-7a8b-4c9d-8e0f-1a2b3c4d5e6f"}
    TIDAL = {"name": "TIDAL Library", "id": "00000000-0000-0000-0000-0000000071da"}

    # What the Core reads from a focusCriteria ([core] FocusHelpers, *QueryCriteriaHelpers). A list holds histogram items,
    # {"value", "count"}, with the value as the QueryInfo gave it; anything else in it is dropped without a word, and so is a
    # number that isn't one. minDate and maxDate are packed: year << 16 | month << 8 | day.
    @staticmethod
    def _wanted(fc, key):
        out = []
        for item in fc.get(key) or []:
            v = item.get("value") if isinstance(item, dict) else None
            if isinstance(v, dict):
                v = v.get("id") or v.get("name")
            if v is not None:
                out.append(v)
        return out

    @staticmethod
    def _int(fc, key):
        v = fc.get(key)
        return v if isinstance(v, int) and not isinstance(v, bool) else None

    def _facets_ok(self, fc, facets):
        """facets: {criteria name: the object's values}. All of the required ones (Mode 0) or any (else), none of the excluded."""
        for name, have in facets.items():
            low = name[0].lower() + name[1:]
            want, no = self._wanted(fc, "require" + name), self._wanted(fc, "exclude" + name)
            # Lists without a mode are any-of: a file has one format only.
            every = fc.get(low + "Mode", 0) == 0 and name in ("Genres", "Performers", "Composers", "Production", "Labels", "Countries", "Forms",
                                                              "Periods", "Instrumentations")
            if want and not (all if every else any)(w in have for w in want):
                return False
            if any(n in have for n in no):
                return False
        return True

    def _flags_ok(self, fc, flags):
        return not any((fc.get("require" + k) is True and not on) or (fc.get("exclude" + k) is True and on) for k, on in flags.items())

    @staticmethod
    def _hist(values, wrap=lambda v: v):
        c = {}
        for v in values:
            c[v] = c.get(v, 0) + 1
        return [{"value": wrap(v), "count": n} for v, n in sorted(c.items(), key=lambda kv: (-kv[1], str(kv[0])))]

    def _person(self, pid):
        a = self.artists.get(pid) or self.performer_objs.get(pid) or {}
        return {"name": a.get("name") or self._names.get(pid) or pid, "id": pid}

    def _genre(self, g):
        v = {"name": g, "localizedName": g, "imageUri": None}
        parent = next((p for p in self.GENRES if g in self.subgenres(p)), None)
        return dict(v, parentGenre={"name": parent, "localizedName": parent, "imageUri": None}) if parent else v

    def subgenres(self, g):
        return {"Pop/Rock": ["Alternative/Indie Rock", "Asian Pop", "Dance-Rock", "Glam Rock", "Heavy Metal"]}.get(g) or ["Modern " + g, "Early " + g]

    def album_genre(self, aid):
        return self.GENRES[_h(aid + "g") % len(self.GENRES)]

    def album_genres(self, aid):
        g = self.album_genre(aid)
        subs = self.subgenres(g)
        return [g, subs[_h(aid + "s") % len(subs)]]

    def track_rate(self, tid):
        return (44100, 48000, 96000)[_h(tid + "r") % 3]

    def _album_facets(self, aid):
        a = self.albums[aid]
        return {"Genres": self.album_genres(aid), "Performers": a.get("mainArtistsIds") or [], "Types": [a.get("albumType") or "Unknown"],
                "Labels": ["Mock Records"], "Locations": [(self.LOCATION if (a.get("source") or "Local") == "Local" else self.TIDAL)["id"]],
                "SampleRates": [self.track_rate(aid)], "Formats": ["Flac" if _h(aid + "f") % 3 else "Alac"]}

    def _album_flags(self, aid):
        a = self.albums[aid]
        return {"IsLive": bool(a.get("isLive")), "IsCompilation": bool(a.get("isCompilation")), "IsPick": bool(a.get("isPick")),
                "IsBootleg": bool(a.get("isBootleg")), "IsMqa": False}

    @staticmethod
    def _year(a):
        return int((a.get("originalReleaseDate") or a.get("releaseDate") or "0")[:4] or 0)

    def focus_albums(self, fc, profile=None):
        out = []
        lo, hi = self._int(fc, "minDate"), self._int(fc, "maxDate")
        for aid, a in self.albums.items():
            if not self._facets_ok(fc, self._album_facets(aid)) or not self._flags_ok(fc, self._album_flags(aid)):
                continue
            if lo or hi:
                packed = self._year(a) << 16
                inside = packed and (not lo or packed >= lo) and (not hi or packed <= hi)
                if bool(inside) == (fc.get("invertDateRange") is True):
                    continue
            if any((n := self._int(fc, "require" + k)) and _h(aid + salt) % mod >= n for k, salt, mod in
                   (("InTheMostPlayedN", "p", 1000), ("PlayedInLastNDays", "d", 400), ("ImportedInLastNDays", "i", 800))):
                continue
            if fc.get("requireFavorite") and aid not in self.favorites("album", profile):
                continue
            out.append(aid)
        return out

    def _track_facets(self, tid):
        t = self.tracks[tid]
        by = [(c.get("artist") or {}).get("artistId") for c in t.get("credits") or [] if c.get("type") == "MainPerformer"]
        return {"Genres": self.album_genres((t.get("album") or {}).get("albumId") or tid), "Performers": [p for p in by if p],
                "SampleRates": [self.track_rate(tid)]}

    def focus_tracks(self, fc):
        return [t for t in self.tracks if self._facets_ok(fc, self._track_facets(t))]

    def _artist_facets(self, aid):
        return {"Countries": [self.COUNTRIES[_h(aid + "n") % 4]], "Types": [("Individual", "Group")[_h(aid + "t") % 2]],
                "Genres": self.album_genres(aid)}

    def _work_facets(self, cid):
        c = self.compositions[cid]
        return {"Periods": [self.PERIODS[_h(cid + "p") % 2]], "Forms": [self.FORMS[_h(cid + "f") % 3]], "Instrumentations": [self.SCORINGS[_h(cid + "i") % 2]],
                "Composers": [x["artistId"] for x in c.get("composers") or [] if x.get("artistId")]}

    def focus_keep(self, kind, fc, profile=None):
        """The ids of a browser's list the criteria keep, hearts and tags aside."""
        if kind == "album":
            return self.focus_albums(fc, profile)
        if kind == "track":
            return self.focus_tracks(fc)
        if kind == "composition":
            return [c for c in self.compositions if self._facets_ok(fc, self._work_facets(c))]
        return [a for a in self.artists if self._facets_ok(fc, self._artist_facets(a))]

    def focus(self, browser, req):
        """POST /focus/<browser>: QueryInfo with live histograms over what the criteria keep (doc 5.5, CM 2.3;
        [core] *QueryInfoExtensions)."""
        kind = browser.removesuffix("browser")
        if kind not in ("album", "track", "artist", "composer", "composition"):
            return None
        fc = req.get("focusCriteria") or {}
        ids = self.focus_keep(kind, fc, req.get("profileId"))
        self._names = {m.get("artistId"): m.get("name") for a in self.albums.values() for m in a.get("mainArtists") or []}
        self._names.update({(c.get("artist") or {}).get("artistId"): (c.get("artist") or {}).get("name") for t in self.tracks.values() for c in t.get("credits") or []})
        self._names.update({x.get("artistId"): x.get("name") for c in self.compositions.values() for x in c.get("composers") or []})
        facets = {"album": self._album_facets, "track": self._track_facets, "composition": self._work_facets}.get(kind, self._artist_facets)
        of = lambda name, wrap=lambda v: v: self._hist((v for x in ids for v in facets(x).get(name, [])), wrap)
        place = lambda v: self.LOCATION if v == self.LOCATION["id"] else self.TIDAL
        info = {"totalCount": len(ids)}
        if kind == "album":
            al = [self.albums[a] for a in ids]
            info.update({"genres": of("Genres", self._genre), "performers": of("Performers", self._person), "composers": [], "production": [],
                         "rating": self._hist(_h(a + "*") % 11 for a in ids), "albumType": of("Types"), "labels": of("Labels"),
                         "storageLocations": of("Locations", place), "format": of("Formats"), "sampleRate": of("SampleRates"), "lossyBitRate": [],
                         "bitDepth": [{"value": 16, "count": len(ids)}], "channelLayout": [{"value": "Stereo", "count": len(ids)}],
                         "mainImageSizes": [{"value": "large", "count": len(ids)}], "trackCount": self._hist(1 + _h(a + "#") % 20 for a in ids),
                         "mediaCount": [{"value": 1, "count": len(ids)}], "years": self._hist(y for a in al if (y := self._year(a)))})
            for key, flag in (("isPick", "isPick"), ("isMqa", None), ("isLive", "isLive"), ("isBootleg", "isBootleg"), ("isCompilation", "isCompilation"),
                              ("hasBackCover", None), ("hasAdditionalImages", None), ("hasLinerNotes", None), ("hasPdf", None)):
                info[key + "Count"] = sum(1 for a in al if flag and a.get(flag))
        elif kind == "track":
            info.update({"performers": of("Performers", self._person), "composers": [], "production": [], "allGenres": of("Genres", self._genre),
                         "years": [], "locations": [], "fileFormat": [], "sampleRate": of("SampleRates"), "lossyBitRate": [], "bitsPerSample": [],
                         "channelLayout": [], "isMqaCount": 0, "isPickCount": 0, "isLiveCount": 0, "hasLyricsCount": 0})
        elif kind == "composition":
            info.update({"instrumentations": of("Instrumentations"), "forms": of("Forms"), "periods": of("Periods"),
                         "composers": of("Composers", self._person), "locations": [], "performanceCount": self._hist([1, 4])})
        else:
            every = of("Genres", self._genre)
            info.update({"countries": of("Countries"), "allGenres": every, "toplevelGenres": [g for g in every if "parentGenre" not in g["value"]],
                         "locations": []})
            info.update({"types": of("Types"), "albumCount": self._hist([1, 7])} if kind == "artist"
                        else {"periods": [], "birthPlaces": [{"value": "Oslo", "count": 1}], "deathPlaces": []})
        return info

    def focus_list(self, path, req):
        """POST /focus/<browser>/<list>: a bare histogram array for textFilter."""
        browser, name = path.split("/")
        key = {"artists": req.get("category") or "performers", "birthplaces": "birthPlaces", "deathplaces": "deathPlaces"}.get(name, name)
        q = (req.get("textFilter") or "").lower()
        text = lambda v: (v.get("name") if isinstance(v, dict) else v) or ""
        return [x for x in (self.focus(browser, req) or {}).get(key, []) if q in text(x["value"]).lower()]

    def genre_page(self, req):
        """POST /pages/genre (doc 20.3): fragments in the Core's order; unknown genre = page.not_found."""
        g = req.get("genre")
        if g not in self.GENRES:
            return [{"type": "page.not_found", "id": None, "value": None}]
        mine = [a for a in sorted(self.albums) if self.album_genre(a) == g]
        artists = []
        for a in mine:
            for x in self.albums[a].get("mainArtistsIds") or []:
                if x in self.artists and x not in artists:
                    artists.append(x)
        mine = mine[:12]
        rec = [x["albumId"] for x in self.some_albums(g, 8)]
        subs = [{"name": n, "localizedName": n, "imageUri": None} for n in self.subgenres(g)]
        frags = self.objects_for(mine + rec + artists[:8])
        frags += [{"type": "page.genre.info", "id": None, "value": {"parent": None, "localizedParent": None, "name": g, "localizedName": g,
                                                                    "description": f"{g} (mock genre).", "imageUri": None, "subGenres": subs}},
                  {"type": "page.genre.your_albums", "id": None, "value": {"albums": [{"albumId": a} for a in mine]}},
                  {"type": "page.genre.your_artists", "id": None, "value": {"artists": [{"artistId": a} for a in artists[:8]]}},
                  {"type": "page.genre.new_releases_for_fans_of", "id": None, "value": {"albums": [{"albumId": a, "review": None} for a in rec[:4]]}},
                  {"type": "page.genre.recommended_albums", "id": None, "value": {"albums": [{"albumId": a, "review": {"text": "A quiet  record.", "author": "Mock"}} for a in rec[4:]]}},
                  {"type": "page.genre.recommended_artists", "id": None, "value": {"artists": [{"artistId": a, "biography": None, "touchstones": ["Ada", "Ben", "Cy", "Di"], "albumIds": [], "trackIds": [], "workIds": []} for a in artists[:4]]}},
                  {"type": "page.genre.top_composers", "id": None, "value": None},
                  {"type": "page.genre.notable_compositions", "id": None, "value": None},
                  {"type": "page.genre.popular_stations", "id": None, "value": None},
                  {"type": "page.genre.local_stations", "id": None, "value": None}]
        return frags

    # Live Radio (ChannelToApi, RadioCategoryToApi and the station page's fields of the Core), all invented.
    CATEGORIES = {"35:0:mock-news": "News", "35:0:mock-jazz": "Jazz"}
    LANGUAGES = {"English": (1, 2), "日本語": (3,)}
    stream_base = ""   # set by the mock: where /radio/... is served

    def station(self, n):
        return {"stationId": f"34:0:mock-{n}", "name": f"Harbor FM {n}", "isExplicit": False, "hasAdvertising": n != 1, "location": "Seoul",
                "frequency": f"9{n}.1", "band": "FM", "imageUri": None}

    def station_info(self, sid):
        n = next((n for n in (1, 2, 3) if self.station(n)["stationId"] == sid), None)
        if n is None:
            return None
        streams = [{"streamId": f"36:0:{n}-gone", "format": "MP3 320", "uri": self.stream_base + "/radio/gone", "isAvailable": False, "isDefault": False},
                   {"streamId": f"36:0:{n}-live", "format": "FLAC", "uri": self.stream_base + "/radio/live", "isAvailable": True, "isDefault": True},
                   {"streamId": f"36:0:{n}-other", "format": "AAC 128", "uri": self.stream_base + "/radio/other", "isAvailable": True, "isDefault": False}]
        return {"station": self.station(n), "website": "https://example.org/", "keywords": ["harbor", "talk"], "description": "A mock station.",
                "categories": [{"categoryId": c, "name": t, "imageUri": None, "description": None} for c, t in self.CATEGORIES.items()], "streams": streams}

    def radio_page(self, name, req):
        frag = lambda t, v: {"type": t, "id": None, "value": v}
        if name == "stationbrowser":
            return [frag("page.stationbrowser.items", {"items": [{"station": self.station(2), "sortKeys": {"name": "harbor"}, "textFilterKeys": []}]})]
        if name == "station":
            info = self.station_info(req.get("stationId"))
            return [frag("page.station.info", info) if info else {"type": "page.not_found", "id": req.get("stationId"), "value": None}]
        want, cat = req.get("requireLanguages") or list(self.LANGUAGES), req.get("categoryId")
        found = [self.station(n) for l in want for n in self.LANGUAGES.get(l, ())]
        out = [frag("page.liveradio.languages", {"languages": list(self.LANGUAGES)}), frag("page.liveradio.local_stations", {"stations": found[:1]} if found else None)]
        if cat:
            if cat not in self.CATEGORIES:
                return out
            info = {"categoryId": cat, "name": self.CATEGORIES[cat], "imageUri": None, "description": "Mock category"}
            return [frag("page.liveradio.category_info", {"category": info})] + out + [frag("page.liveradio.categories", None), frag("page.liveradio.stations", {"stations": found})]
        cats = [{"categoryId": c, "name": t, "imageUri": None, "description": None} for c, t in self.CATEGORIES.items()]
        return out + [frag("page.liveradio.recently_played", {"stations": [self.station(3)]}), frag("page.liveradio.categories", {"categories": cats}),
                      frag("page.liveradio.popular_stations", {"stations": found})]

    def folder_tracks(self, loc):
        """A folder below the root holds 6 mock tracks; the root holds only folders (as on a real Core)."""
        return [] if not loc.get("relativePath") else self.some_tracks("folder:" + loc["relativePath"], 6)

    def folder_details(self, loc):
        if not loc.get("relativePath"):
            return self.folder_root
        tracks = self.folder_tracks(loc)
        ids = [t["trackId"] for t in tracks]
        extra = list((next((f["value"] for f in self.folder_leaf if f["type"] == "page.folderdetails.tracksExtraInfo"), {}) or {}).values())
        out = []
        for f in self.folder_leaf:
            t = f["type"]
            if t == "page.folderdetails.info":
                v = json.loads(json.dumps(f["value"]))
                v["currentFolder"]["pathName"] = loc["relativePath"].rsplit("/", 1)[-1]
                v["currentFolder"]["contentLocation"] = loc
                v["currentFolder"]["trackCount"] = len(ids)
                out.append({"type": t, "id": None, "value": v})
            elif t.startswith("page.folderdetails.tracks.sorted."):
                v = dict(f["value"]); v["primarySort"] = ids if not t.endswith("length") else list(reversed(ids))
                out.append({"type": t, "id": None, "value": v})
            elif t == "page.folderdetails.tracksExtraInfo":
                out.append({"type": t, "id": None, "value": {i: dict(extra[n % len(extra)]) if extra else {} for n, i in enumerate(ids)}})
            else:
                out.append(f)
        return [{"type": "object.track", "id": x["trackId"], "value": x} for x in tracks] + out

    def content_location(self, tid):
        """GET /contentlocation/track/<id>: the folder a library track's file is in (a real Core: {locationId, relativePath})."""
        t = self.tracks.get(tid)
        if not t or t.get("source") != "Local":
            return None
        root = next((f["value"]["folders"][0] for f in self.folder_browser if f["type"] == "page.folderbrowser.root_folders"
                     and f["value"]["folders"]), {"locationId": "mock-location"})
        a = t.get("album") or {}
        return {"locationId": root["locationId"], "relativePath": f"{a.get('albumArtist') or 'Unknown'}/{a.get('title') or tid}"}

    ORDERINGS = {"recordings": {"popularity", "date", "releaseDate", "originalReleaseDate", "albumTitle", "title"},
                 "albums": {"popularity", "releaseDate", "originalReleaseDate", "title"},
                 "compositions": {"popularity", "compositionDate", "title", "catalogNumber"}}

    def ordering_ok(self, kind, ordering):
        return ordering is None or ordering in self.ORDERINGS[kind]

    def composer_page(self, aid):
        """/pages/artist for a classical composer (addition, shapes as doc 5.6 page.artist.*): the composer layout's
        parts. Compositions are the ones the composition fixtures know for this composer."""
        ar = self.composer_objs[aid]
        mine = [cid for cid, c in self.compositions.items() if any(x.get("artistId") == aid for x in c.get("composers") or [])]
        own = [x["albumId"] for x in self.some_albums(aid, 3)]
        rec = [x["albumId"] for x in self.some_albums(aid + "r", 6)]
        similar = [a for a in self.performer_objs if a != aid][:4]
        conductors = [a for a in self.performer_objs if a != aid and (self.performer_objs[a].get("lastFirstName") or "").find(",") > 0][:4]
        forms = {}
        for cid in mine:
            forms.setdefault("Chamber Symphony" if "Chamber" in (self.compositions[cid].get("title") or "") else "Symphony", []).append(cid)
        frags = [{"type": "object.artist", "id": aid, "value": ar}]
        frags += self.objects_for(own + rec + mine)
        frags += [{"type": "object.artist", "id": a, "value": self.performer_objs[a]} for a in dict.fromkeys(similar + conductors)]
        frags += [{"type": "page.artist.info", "id": None, "value": {"artistId": aid, "birthDate": "19060925", "deathDate": "19750809",
                                                                     "birthPlace": "Saint Petersburg", "genres": [], "localizedGenres": [],
                                                                     "isClassicalComposerOnly": True, "isClassical": True, "isInLibrary": True,
                                                                     "type": "Person", "tags": []}},
                  {"type": "page.artist.library_albums", "id": None, "value": {"groups": [
                      {"type": "main", "collaboratorName": None, "items": [{"albumId": x, "sortKeys": {}} for x in own]}]}},
                  {"type": "page.artist.library_compositions", "id": None, "value": {"items": [{"compositionId": c} for c in mine[:6]]}},
                  {"type": "page.artist.recommended_albums", "id": None, "value": {"isComposer": True, "appearsOnAlbumIds": [],
                                                                                   "latestAlbumIds": rec[:3], "recommendedAlbumIds": rec[3:]}},
                  {"type": "page.artist.notable_compositions", "id": None, "value": {"forms": [
                      {"form": f, "localizedForm": {"name": f, "localizedNamePlural": f + "s"}, "compositions": [{"compositionId": c} for c in ids]}
                      for f, ids in forms.items()]}},
                  {"type": "page.artist.similar_composers", "id": None, "value": {"artists": [{"artistId": a} for a in similar]}},
                  {"type": "page.artist.top_conductors_of", "id": None, "value": {"artists": [{"artistId": a} for a in conductors]}}]
        return frags

    def nugs_artist(self):
        """The one artist with live shows on nugs."""
        return sorted(self.artists)[-1]

    def shows_of(self, aid):
        return self.some_albums(aid + "show", 40)

    def browse_artist(self, kind, aid, req):
        """POST /browse/artist/{albums,compositions,recordings,shows} (addition, doc 13.8 shapes)."""
        if kind == "shows":   # Module.cs API_browse_artist_shows: a group per year
            ids = [x["albumId"] for x in self.shows_of(aid)] if aid == self.nugs_artist() else []
            return {"groups": [{"year": 2026 - n, "items": [{"albumId": x, "sources": ["Nugs"], "librarySources": []} for x in ids[n * 12:n * 12 + 12]]}
                               for n in range((len(ids) + 11) // 12)]}
        if aid not in self.artists and aid not in self.composer_objs:
            return None
        if kind == "compositions":
            mine = [cid for cid, c in self.compositions.items() if any(x.get("artistId") == aid for x in c.get("composers") or [])]
            items = [{"compositionId": c, "sortKey": f"{900 - i * 7:04}", "isInLibrary": True} for i, c in enumerate(mine)]
            return {"filterInfo": {"catalogNumberingSystems": []}, "groups": [{"type": None, "items": items}]}
        if kind == "albums":   # a real Core (Mina): mainAlbums, otherAlbums, appearanceAlbums, compilations
            ids = list(dict.fromkeys(a["albumId"] for a in self.some_albums(aid + "d", 14)))
            if req and req.get("ordering") == "title":
                ids.sort(key=lambda x: self.albums[x].get("title") or "", reverse=not req.get("ascending"))
            item = lambda i, x: {"albumId": x, "sortKey": f"{900 - i * 7:04}", "sources": ["Local"], "librarySources": ["Local"], "isInLibrary": True}
            cuts = [("mainAlbums", ids[:6]), ("otherAlbums", ids[6:10]), ("appearanceAlbums", ids[10:12]), ("compilations", ids[12:])]
            return {"groups": [{"type": t, "collaboratorName": None, "items": [item(i, x) for i, x in enumerate(g)]} for t, g in cuts if g]}
        ids = [t["trackId"] for t in self.some_tracks(aid, 6)]
        return {"filterInfo": {"isCompleteCount": len(ids), "isNotCompleteCount": 0},
                "groups": [{"type": None, "items": [{"trackId": t, "sortKey": f"{900 - i * 7:04}", "sources": ["Local"],
                                                     "librarySources": ["Local"], "isInLibrary": True} for i, t in enumerate(ids)]}]}

    def browse_composition(self, kind, cid, req=None):
        """POST /browse/composition/{recordings,albums}: groups of performances (recordings: one group per performance,
        its tracks in order) or albums, shapes as captured from a real Core."""
        if cid not in self.compositions:
            return None
        def item(key, oid, i):
            return {key: oid, "sortKey": f"{900 - i * 7:04}", "sources": ["Local"], "librarySources": ["Local"], "isInLibrary": True}
        if kind == "albums":
            return {"groups": [{"type": None, "items": [item("albumId", a["albumId"], i) for i, a in enumerate(self.some_albums(cid, 4))]}]}
        groups = []
        for g in range(3):
            ids = [t["trackId"] for t in self.some_tracks(f"{cid}:{g}", 4)]
            groups.append({"type": None, "items": [item("trackId", tid, i) for i, tid in enumerate(ids)]})
        req = req or {}
        if req.get("ordering") not in (None, "popularity"):   # another order of the same performances (addition)
            groups = sorted(groups, key=lambda g: g["items"][0]["trackId"], reverse=not req.get("ascending"))
        return {"filterInfo": (self.comp_info.get(cid) or {}).get("filterInfo") or {"isCompleteCount": 3, "isNotCompleteCount": 0}, "groups": groups}

    def radio_new(self, req):
        """POST /radio/session/new. Only ARC's own zone may carry a session (a Roon zone id would drive a real zone)."""
        if not str(req.get("zoneId", "")).startswith("arc:"):
            return 400, {"error": "mock: radio needs the client's own arc:<uuid> zone"}
        if req.get("type") not in ("artistRadio", "albumRadio", "trackRadio", "genreRadio", "playArtist") or not req.get("profileId"):
            return 400, {"error": "bad radio request"}
        sid = f"mock-radio-{len(self.radio) + 1}"
        self.radio[sid] = {"zoneId": req["zoneId"], "type": req["type"], "objectId": req.get("objectId"), "served": 0}
        tracks = self.some_tracks(f"{sid}:0", 5)
        self.radio[sid]["served"] = len(tracks)
        return 200, {"sessionId": sid, "status": "startedRoonRadio", "items": [{"tracks": tracks}], "supportsFeedback": True,
                     "description": {"type": req["type"], "limitToSeed": False, "artist": None, "album": None, "track": None, "genre": None}}

    def radio_op(self, sid, op, req):
        st = self.radio.get(sid)
        if not st:
            return 404, None
        if op == "next":
            n = int(req.get("itemCount") or 3)
            tracks = self.some_tracks(f"{sid}:{st['served']}", n)
            st["served"] += len(tracks)
            return 200, {"items": [{"tracks": tracks}]}
        if op == "end":
            self.radio.pop(sid, None)
            return 200, None
        if op in ("feedback", "thumbsup", "thumbsdown", "notifypicked", "pickanother"):
            return 200, None
        return 404, None

    # ---- unary routes ---------------------------------------------------------------------------

    def tracks_for(self, route):
        m = re.fullmatch(r"/(albums|playlists|mixes)/([^/]+)/tracks", route)
        if not m:
            return None
        kind, oid = m.groups()
        if kind == "albums":
            return self.album_tracks(oid)
        if kind == "playlists":
            return self.playlist_tracks(oid) if oid in self.playlists else []
        return self.some_tracks(oid, 12) if oid in self.mixes else []

    def sync(self, req, resp, profile):
        removed, ll_added, ll_removed, rec_added, rec_removed = [], [], [], [], []
        pl_changed, tag_changed, tags_removed, pl_removed, folders_changed, folders_removed = [], [], [], [], [], []
        for mu in req.get("mutations", []):
            t = mu.get("mutationType")
            key = (mu.get("objectType"), mu.get("objectId"), mu.get("marker"))
            m = {"objectType": key[0], "objectId": key[1], "profileId": mu.get("profileId"), "marker": key[2]}
            if t == "addMarker":
                self.markers[key] = m
            elif t == "removeMarker":
                self.markers.pop(key, None)
                removed.append(m)
            elif t == "addListenLaterItem":
                item = {"objectId": mu.get("objectId"), "objectType": mu.get("objectType"), "profileId": mu.get("profileId"),
                        "timestamp": mu.get("timestamp"), "status": "listenLater"}
                self.listen_later[(item["objectType"], item["objectId"])] = item
                ll_added.append(item)
            elif t == "removeListenLaterItem":
                if self.listen_later.pop((mu.get("objectType"), mu.get("objectId")), None):
                    ll_removed.append({"objectType": mu.get("objectType"), "objectId": mu.get("objectId"), "profileId": mu.get("profileId")})
            elif t == "recent" and mu.get("type") == "search":
                # a new id each time (the count-based one repeated after a delete and overwrote another recent)
                self._search_seq = getattr(self, "_search_seq", 99) + 1
                rid = f"5:2:search{self._search_seq}"
                r = {"profileId": mu.get("profileId"), "recentId": rid, "time": mu.get("timestamp"), "count": 1, "type": "search"}
                if mu.get("objectType") == "text":
                    r["text"] = mu.get("text")
                elif mu.get("objectType"):
                    r[mu["objectType"]] = {mu["objectType"] + "Id": mu.get("objectId")}
                self.search_recents[rid] = r
                rec_added.append(r)
            elif t == "deleteRecent":
                if self.search_recents.pop(mu.get("recentId"), None):
                    rec_removed.append(mu.get("recentId"))
            elif t in ("createPlaylist", "editPlaylist", "createTag", "editTag"):
                (pl_changed if "Playlist" in t else tag_changed).append(self.collection_mutation(t, mu, profile))
            elif t == "deleteTag":
                if self.tags.pop(mu.get("tagId"), None):
                    tags_removed.append(mu["tagId"])
            elif t == "deletePlaylist":   # DeletePlaylistMutation {playlistId}
                p = self.playlists.get(mu.get("playlistId"))
                if p and p.get("type") == "roon":
                    self.playlists.pop(p["playlistId"]); self.user_playlists = [x for x in self.user_playlists if x is not p]
                    self.created_playlists = [x for x in self.created_playlists if x is not p]
                    self._unlink(p["playlistId"]); pl_removed.append(p["playlistId"])
            elif t in ("createPlaylistFolder", "editPlaylistFolder", "deletePlaylistFolder"):
                r = self.folder_mutation(t, mu)
                if r and r[0] == "removed": folders_removed.append(r[1])
                elif r: folders_changed.append(r)
        if req.get("token") is None:
            resp["playlists"] = {"added": self.user_playlists + self.created_playlists, "updated": [], "removed": []}
            resp["playlistFolders"] = {"added": list(self.playlist_folders.values()), "updated": [], "removed": []}
            ll_covers = [(self.albums.get(i["objectId"]) or {}).get("imageUri") for i in self.listen_later.values() if i["objectType"] == "album"]
            resp["profileSettings"] = [{"profileId": profile, "hasUsedListenLater": True, "listenLaterImageUris": [c for c in ll_covers if c][:4]}]
            if self.tags:
                resp["tags"] = {"added": list(self.tags.values()), "updated": [], "removed": []}
            now = time.time()
            rec, albums = [], sorted(self.albums)
            for i in range(8):
                r = {"profileId": profile, "recentId": f"5:2:mock{i}", "time": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(now - i * 3600)),
                     "count": 1, "type": "play"}
                if i == 2:
                    r["artist"] = {"artistId": sorted(self.artists)[3]}
                elif i == 4:
                    r["track"] = {"trackId": sorted(self.tracks)[1]}
                else:
                    r["album"] = {"albumId": albums[(i * 37) % len(albums)]}
                rec.append(r)
            if getattr(self, "many_plays", False):
                # A real history's shape: the same album played again and again, plays that name their track, 60 albums.
                rec = []
                albums_t = {}
                for t, tr in sorted(self.tracks.items()):
                    al = (tr.get("album") or {}).get("albumId")
                    if al in self.albums: albums_t.setdefault(al, t)
                for i in range(140):
                    al = albums[(i // 2) % len(albums)] if i < 120 else albums[0]
                    r = {"profileId": profile, "recentId": f"5:2:many{i}", "time": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(now - 600 - i * 60)),
                         "count": 0, "type": "play", "album": {"albumId": al}}
                    if i % 6 == 0 and al in albums_t: r["track"] = {"trackId": albums_t[al]}
                    rec.append(r)
            for r in self.search_recents.values():
                r["profileId"] = r["profileId"] or profile
            # Like the Core (SyncRecents): the newest imported albums as type add_to_library, recentId = the album id.
            added = [{"profileId": profile, "recentId": a, "time": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(now - 86400 * (k + 1))),
                      "count": 0, "type": "add_to_library", "album": {"albumId": a}}
                     for k, a in enumerate(sorted(self.albums, key=lambda x: -_h(x) % 997)[:12])]
            resp["recents"] = {"added": rec + list(self.search_recents.values()) + added, "removed": []}
            for i in self.listen_later.values():
                i["profileId"] = i["profileId"] or profile
            if req.get("supportsListenLater"):
                resp["listenLaterItems"] = {"added": list(self.listen_later.values()), "updated": [], "removed": []}
        else:
            resp["recents"] = {"added": rec_added, "removed": rec_removed}
            pl_changed = [x for x in pl_changed if x]
            if pl_changed or pl_removed:
                resp["playlists"] = {"added": [x[1] for x in pl_changed if x[0] == "added"], "updated": [x[1] for x in pl_changed if x[0] == "updated"], "removed": pl_removed}
            if folders_changed or folders_removed:
                resp["playlistFolders"] = {"added": [x[1] for x in folders_changed if x[0] == "added"], "updated": [x[1] for x in folders_changed if x[0] == "updated"],
                                           "removed": folders_removed}
            tag_changed = [x for x in tag_changed if x]
            if tag_changed or tags_removed:
                resp["tags"] = {"added": [x[1] for x in tag_changed if x[0] == "added"], "updated": [x[1] for x in tag_changed if x[0] == "updated"], "removed": tags_removed}
            if req.get("supportsListenLater"):
                resp["listenLaterItems"] = {"added": ll_added, "updated": [], "removed": ll_removed}
        resp["markers"] = {"added": list(self.markers.values()), "removed": removed}

    def collection_mutation(self, t, mu, profile):
        """createPlaylist/editPlaylist/createTag/editTag (MobileSyncManager.SyncMutations); answers ("added"|"updated", object)
        in the /sync element shapes of CM 2.12, or None for an unknown id."""
        ts = mu.get("timestamp")
        if t in ("editPlaylist", "editTag"):
            # The Core's EditPlaylistMutation/EditTagMutation hold these as objects ({oldName,newName}, ...): anything else
            # fails MessagePack parsing there and the whole /sync answers 500.
            for k in ("name", "profileId", "parentId", "items"):
                if mu.get(k) is not None and not isinstance(mu.get(k), dict):
                    raise ValueError(f"{t}.{k} must be an object or null")
        if t == "createPlaylist":
            pid = mu.get("playlistId") or f"40:1:mock-{len(self.created_playlists) + 1}"
            items = self._playlist_items(pid, [], mu.get("items") or [])
            p = {"playlistId": pid, "profileId": mu.get("profileId") or profile, "name": mu.get("name"), "type": "roon", "curatedBy": None,
                 "imageUris": [], "coverImageUri": None, "isDownloadSupported": True, "canEdit": True, "canDelete": True,
                 "modificationTime": ts, "parentId": mu.get("parentId") or "131:0:mock-folder-root", "focusFilterBlob": None}
            self.playlists[pid] = p; self.created_playlists.append(p); self._playlist_sums(p, items)
            self._link(pid, p.get("parentId"))
            return "added", p
        if t == "editPlaylist":
            p = self.playlists.get(mu.get("playlistId"))
            if not p or p.get("type") != "roon":
                return None
            if mu.get("name"):
                p["name"] = mu["name"].get("newName", p["name"])
            if mu.get("parentId"):   # Move playlist...: EditPlaylistMutation_Folder {oldParentId, newParentId}
                self._unlink(p["playlistId"]); p["parentId"] = mu["parentId"].get("newParentId"); self._link(p["playlistId"], p["parentId"])
            new = (mu.get("items") or {}).get("newItems")
            if new is not None:
                self._playlist_sums(p, self._playlist_items(p["playlistId"], self.playlist_items.get(p["playlistId"]) or [], new))
            p["modificationTime"] = ts
            return "updated", p
        if t == "createTag":
            tid = mu.get("tagId") or f"53:1:mock-{len(self.tags) + 1}"
            tag = {"tagId": tid, "profileId": mu.get("profileId") or profile, "name": mu.get("name"), "imageUris": [], "itemCount": 0,
                   "modificationTime": ts, "creationTime": ts, "items": [], "expansion": {}}
            self.tags[tid] = tag; self._tag_items(tag, mu.get("items") or [])
            return "added", tag
        tag = self.tags.get(mu.get("tagId"))
        if not tag:
            return None
        if mu.get("name"):
            tag["name"] = mu["name"].get("newName", tag["name"])
        new = (mu.get("items") or {}).get("newItems")
        if new is not None:
            self._tag_items(tag, new)
        tag["modificationTime"] = ts
        return "updated", tag

    def _link(self, child, parent):
        f = self.playlist_folders.get(parent or "131:0:mock-folder-root")   # no folder: the root (Core: PlaylistManager root)
        if f and child not in f["childrenIds"]:
            f["childrenIds"].append(child)

    def _unlink(self, child):
        for f in self.playlist_folders.values():
            if child in f["childrenIds"]:
                f["childrenIds"].remove(child)

    def folder_mutation(self, t, mu):
        """createPlaylistFolder {name, playlistFolderId, parentId} / editPlaylistFolder {playlistFolderId, name{oldName,newName},
        parentId{oldParentId,newParentId}} / deletePlaylistFolder {playlistFolderId} ([core] SyncCreatePlaylistFolderMutation ...).
        Only Roon folders (custom) change; deleting one moves nothing, like PlaylistManager.DeleteFolder of an empty folder."""
        ts = mu.get("timestamp")
        fid = mu.get("playlistFolderId")
        if t == "createPlaylistFolder":
            fid = fid or f"131:1:mock-{len(self.playlist_folders) + 1}"
            f = {"playlistFolderId": fid, "name": mu.get("name"), "folderType": "custom", "modificationTime": ts, "parentId": mu.get("parentId") or "131:0:mock-folder-root",
                 "childrenIds": [], "canEdit": True, "canDelete": True, "allowSubFolders": True, "canAddContent": True, "isVisible": True}
            self.playlist_folders[fid] = f; self._link(fid, f["parentId"])
            return "added", f
        f = self.playlist_folders.get(fid)
        if not f or not f.get("canEdit"):
            return None
        if t == "deletePlaylistFolder":
            self.playlist_folders.pop(fid); self._unlink(fid)
            return "removed", fid
        for k in ("name", "parentId"):
            if mu.get(k) is not None and not isinstance(mu.get(k), dict):
                raise ValueError(f"{t}.{k} must be an object or null")
        if mu.get("name"):
            f["name"] = mu["name"].get("newName", f["name"])
        if mu.get("parentId"):
            self._unlink(fid); f["parentId"] = mu["parentId"].get("newParentId"); self._link(fid, f["parentId"])
        f["modificationTime"] = ts
        return "updated", f

    def _playlist_items(self, pid, old, new):
        """New entries come without a playlistItemId (ARC strips its local ids); the Core gives them one."""
        n = len(old) + sum(1 for _ in new)
        out = [{"playlistItemId": i.get("playlistItemId") if i.get("playlistItemId") is not None else f"pi:{pid}:{n}:{k}", "trackId": i["trackId"]}
               for k, i in enumerate(new)]
        self.playlist_items[pid] = out
        return out

    def _playlist_sums(self, p, items):
        tracks = [self.tracks[i["trackId"]] for i in items if i["trackId"] in self.tracks]
        p["items"] = items; p["itemCount"] = len(items); p["lengthSeconds"] = sum(t.get("lengthSeconds") or 0 for t in tracks)
        p["imageUris"] = list(dict.fromkeys(((t.get("album") or {}).get("imageUri")) for t in tracks if (t.get("album") or {}).get("imageUri")))[:4]

    def _tag_items(self, tag, items):
        out = []
        for i in items:
            kind, v = self.obj(i.get("objectId"))
            out.append({"objectType": i.get("objectType"), "objectId": i.get("objectId"),
                        "localizedName": (v or {}).get("title") or (v or {}).get("name"), "imageUri": (v or {}).get("imageUri") or (v or {}).get("photoUri")})
        tag["items"] = out; tag["itemCount"] = len(out)
        tag["expansion"] = {k: [i["objectId"] for i in out if i["objectType"] == o] for k, o in
                            (("albumIds", "album"), ("artistIds", "artist"), ("trackIds", "track"), ("compositionIds", "composition"))}

    # ---- TIDAL landing (Android agent, addition; doc: [core] TidalLandingPage.cs) -----------------------------------
    # A real Core's captures: POST /pages/landing-page/tidal (+ /genre, /mood) and the view-all lists POST /tidal/<kind>/<category>.
    # Their album and track objects stay in their own table, so the library browsers do not change.

    def _tidal(self):
        if not hasattr(self, "_tidal_cache"):
            land = self._fix("page-landing-tidal.json")
            genre = self._fix("page-landing-tidal-genre.json")
            # The landing's and the genre page's own album and track objects (the genre page's MORE lists name them too).
            objs = {f["id"]: (f["type"][len("object."):], f["value"]) for f in land + genre if f["type"] in ("object.album", "object.track") and f.get("value")}
            lists = {}
            for kind in ("playlists-popular", "albums-topAlbums", "tracks-topTracks", "mixes-mixesForYou"):
                path = os.path.join(FIX, f"page-tidal-{kind}.json")
                if os.path.exists(path):
                    lists[kind] = json.load(open(path))
            self._tidal_cache = {"landing": land, "genre": genre, "mood": self._fix("page-landing-tidal-mood.json"),
                                 "objects": objs, "lists": lists}
        return self._tidal_cache

    def tidal_landing(self, name):
        """landing-page/tidal, landing-page/tidal/genre, landing-page/tidal/mood: the captured fragments (null sections included)."""
        t = self._tidal()
        frags = {"landing-page/tidal": t["landing"], "landing-page/tidal/genre": t["genre"], "landing-page/tidal/mood": t["mood"]}.get(name)
        return frags if frags else [{"type": "page.not_found", "id": None, "value": None}]

    # The landing sections' lists, by the Core's view-all category (API_tidal_*): what the landing fragment holds, or the capture.
    TIDAL_CATEGORIES = {("mixes", "mixesForYou"): "mixes_for_you", ("mixes", "historyMixes"): "history_mixes",
                        ("tracks", "recommendedNewTracks"): "recommended_new_tracks", ("tracks", "topTracks"): "top_tracks",
                        ("tracks", "risingTracks"): "rising_tracks", ("tracks", "staffPicksTracks"): "staff_picks_tracks",
                        ("tracks", "favoriteTracks"): "collection_favorite_tracks",
                        ("albums", "suggestedNewAlbums"): "suggested_new_albums", ("albums", "topAlbums"): "top_albums",
                        ("albums", "risingAlbums"): "rising_albums", ("albums", "staffPicksAlbums"): "staff_picks_albums",
                        ("albums", "favoriteAlbums"): "collection_favorite_albums",
                        ("playlists", "popular"): "playlists_popular", ("playlists", "new"): "playlists_new", ("playlists", "staffPicks"): "playlists_staff_picks",
                        ("playlists", "essentials"): "playlists_essential", ("playlists", "hiresHeadphone"): "hires_headphone_playlists",
                        ("playlists", "justUpdated"): "just_updated_playlists"}

    def tidal_list(self, kind, category, req):
        """POST /tidal/<kind>/<category> {profileId, offset, count, browseSettings}: one page of the list (ids for albums and
        tracks, whole objects for playlists and mixes); None for an unknown category (404)."""
        t = self._tidal()
        frag = self.TIDAL_CATEGORIES.get((kind, category))
        if frag is None:
            return None
        body = t["lists"].get(f"{kind}-{category}")
        if body is None:
            body = next((f.get("value") for f in t["landing"] if f["type"] == "page.tidallanding." + frag), None) or {kind: []}
        return {kind: (body.get(kind) or [])[:100]}

    # Qobuz and nugs (invented; the shapes of the Core's landing pages), of the library's own albums and artists.
    def service_list(self, service, kind, category, req):
        if (service, kind, category) == ("qobuz", "albums", "topAlbums"):
            return {"albums": [{"albumId": a} for a in sorted(self.albums)[:2 if req.get("filterGenreIds") else 5]]}
        return None

    def service_landing(self, service):
        frag = lambda t, v: {"type": f"page.{service}landing.{t}", "id": None, "value": v}
        if service == "qobuz":
            return [frag("genres", {"genres": [{"name": "Jazz", "id": 80}, {"name": "Rock", "id": 112}]})]
        artists = sorted(self.performer_objs)[:3]
        shows = sorted(self.albums)[:4]
        return self.objects_for(shows + artists[:1]) + [
            frag("browse_artists", {"artists": [{"artistId": a, "nugsArtistId": i, "artistName": f"Tour Act {i}", "numShows": i + 1, "numAlbums": 0} for i, a in enumerate(artists)]}),
            frag("recently_added_shows", {"shows": [{"albumId": a} for a in shows]}), frag("my_shows", None),
            frag("browse_years", {"decades": [{"decadeText": "1990s", "years": [1994, 1997]}]})]

    def tidal_objects(self, ids):
        """The landing's own album and track objects for /metadata and /tracks."""
        objs = self._tidal()["objects"]
        return {i: objs[i] for i in ids if i in objs}

    def continue_session(self):
        tracks = self.album_tracks(self.album_fix_id)
        a = self.albums[self.album_fix_id]
        return {"zoneId": "a1b2c3d4", "zoneName": "Living Room", "state": "paused", "kind": "tracks",
                "trackIds": [t["trackId"] for t in tracks], "index": 9, "seekSeconds": 40, "title": a["title"], "subtitle": a["albumArtist"],
                "imageKeys": [], "radioSeed": None, "albumId": a["albumId"], "artists": [{"name": "Milo Alder", "imageKey": None}],
                "lineArtists": ["Milo Alder", "Vera Penrose"], "radioArtist": None, "line": {"form": "with", "names": ["Milo Alder", "Vera Penrose"]},
                "playedCount": 9, "shuffle": False, "loop": "off", "standsFor": "album", "updatedAt": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                "startedAt": None, "lengthSeconds": 0}

    def image(self, name):
        """An image for /image/<key>.<scale>.jpg: a two-colour gradient with a ring, colours picked from the key, at the
        asked size. PNG bytes (stdlib only; image loaders go by content)."""
        if name in self.images:
            return self.images[name]
        key, _, rest = name.partition(".")
        scale = rest.rsplit(".", 1)[0]
        nums = [int(x) for x in re.findall(r"\d+", scale)]
        if "by" in scale and len(nums) >= 3:      # <a>by<b>_<n>[w|h|sq]
            w = min(nums[2], 1200); h = w if scale.endswith("sq") else max(1, w * nums[1] // max(1, nums[0]))
        elif nums:
            w = h = min(nums[0], 1200)
        else:
            w = h = 600
        hv = _h(key)
        c1 = ((hv >> 0) % 200 + 30, (hv >> 8) % 200 + 30, (hv >> 16) % 200 + 30)
        c2 = ((hv >> 24) % 200 + 30, (hv >> 32) % 200 + 30, (hv >> 40) % 200 + 30)
        data = _png(w, h, c1, c2)
        self.images[name] = data
        return data

    # ---- downloads, Smart Downloads, cloud presets, OPRA (doc 16, 17, 19.5, 19.6) -----------------------------------
    # Additions for --ui only; nothing above calls them, so the earlier replies are unchanged.

    @property
    def dl(self):
        """Per-client download state as the Core keeps it per sync token (DownloadsById, userRemovedDownloadIds)."""
        if not hasattr(self, "_dl"):
            self._dl = {"downloads": {}, "userRemoved": set()}
        return self._dl

    def note_download_mutation(self, mu):
        """downloadCompleted / downloadRemoved (MobileSyncManager): track only, no reply change."""
        item = mu.get("item") or {}
        oid = item.get("objectId")
        if not oid:
            return
        if mu.get("mutationType") == "downloadCompleted":
            self.dl["downloads"][oid] = {"objectId": oid, "objectType": item.get("objectType"), "timestamp": mu.get("timestamp"),
                                         "profileId": mu.get("profileId"), "downloadMode": mu.get("downloadMode"),
                                         "downloadQuality": mu.get("downloadQuality"), "downloadSizeBytes": mu.get("downloadSizeBytes") or 0}
        else:
            if mu.get("removalReason") == "manual":
                self.dl["userRemoved"].add(oid)
            self.dl["downloads"].pop(oid, None)

    @staticmethod
    def _needs_transcode(track, quality, fix_hires):
        """LibraryApi._NeedsTranscode for the mock: every local track is FLAC 44.1/16 stereo, except that the HLS test
        track stands for a hi-res file (so cd/original go through the FLAC packer)."""
        if quality == "lossy" or quality == "lossyHigh":
            return True
        return fix_hires and quality == "cd"

    def download_tracks(self, kind, oid):
        if kind == "album":
            if oid not in self.albums:
                return None
            tracks = self.album_tracks(oid)
        else:
            if oid not in self.playlists:
                return None
            tracks = self.playlist_tracks(oid)
        return [t for t in tracks if t.get("source") == "Local"]

    def estimate(self, track, quality, file_size, hires=False):
        """GetEstimatedTranscodedDownloadSizeBytes, with the file size when no transcode is needed (doc 16.1)."""
        n = int(track.get("lengthSeconds") or 0)
        if not self._needs_transcode(track, quality, hires):
            return file_size
        if quality == "lossy":
            return n * 12000 + 1024
        if quality == "lossyHigh":
            return n * 32000 + 1024
        return n * 97500 + 1024

    def download_info(self, kind, oid, quality, file_size):
        tracks = self.download_tracks(kind, oid)
        if not tracks:
            return None
        return {"tracks": [{"trackId": t["trackId"], "estimatedSizeBytes": float(self.estimate(t, quality, file_size))} for t in tracks]}

    def downloadable_albums(self):
        return [a for a in sorted(self.albums) if self.download_tracks("album", a)]

    def quick_sizes(self, album_ids, file_size):
        out = {"original": 0, "cd": 0, "lossyHigh": 0, "lossy": 0, "duration": 0}
        for a in album_ids:
            for t in self.download_tracks("album", a) or []:
                out["duration"] += int(t.get("lengthSeconds") or 0)
                for q in ("original", "cd", "lossyHigh", "lossy"):
                    out[q] += self.estimate(t, q, file_size)
        return out

    def download_smart(self, req, current_seq, file_size):
        """MobileSyncManager.DownloadSmart, simplified scoring (doc 17.2) with the real planning rules (17.3)."""
        m = re.fullmatch(r"9:mock:(\d+)", req.get("token") or "")
        if not m or int(m.group(1)) > current_seq:
            return {"status": "unknownToken", "download": None, "remove": None}
        quality = req.get("downloadQuality") if req.get("downloadQuality") in ("original", "cd", "lossyHigh", "lossy") else "original"
        removed = self.dl["userRemoved"]
        scores = {}
        ll = {i["objectId"] for i in self.listen_later.values() if i.get("objectType") == "album" and i.get("status") == "listenLater"}
        fav = {k[1] for k in self.markers if k[0] == "album" and k[2] == "favorite"}
        for a in self.downloadable_albums():
            if a in removed:
                continue
            scores[("album", a)] = 2.2 if a in ll else 1.2 if a in fav else 0.6
        for p in self.user_playlists + self.created_playlists:
            if p.get("isDownloadSupported") and p["playlistId"] not in removed and self.download_tracks("playlist", p["playlistId"]):
                scores[("playlist", p["playlistId"])] = 0.4
        size = lambda key: sum(self.estimate(t, quality, file_size) for t in self.download_tracks(*key) or [])
        have = self.dl["downloads"]
        dq = [k for k, _ in sorted(scores.items(), key=lambda kv: -kv[1]) if k[1] not in have]
        rq = sorted((k for k, v in have.items() if v.get("downloadMode") == "smart"),
                    key=lambda oid: scores.get(("album", oid), scores.get(("playlist", oid), 0.0)))
        avail = int(req.get("availableStorageBytes") or 0)
        down, rem, total = [], [], 0
        if avail < 0:
            while avail < 0 and rq:
                if avail > -52428800:
                    break
                oid = rq.pop(0)
                v = have[oid]
                s = size((v.get("objectType") or "album", oid))
                if s:
                    rem.append({"objectType": v.get("objectType") or "album", "objectId": oid})
                    avail += s
        elif avail > 0:
            while avail > 0 and dq:
                key = dq.pop(0)
                s = size(key)
                if not s:
                    continue
                if s > avail:
                    break
                total += s
                if total > 1048576000 and (down or s < 1048576000):
                    break
                down.append({"objectType": key[0], "objectId": key[1]})
                avail -= s
                if avail < s:
                    break
        return {"status": None, "download": down, "remove": rem}

    # ---- cloud /2/arc/sync (doc 19.6) --------------------------------------------------------------------------------

    @property
    def cloud(self):
        """In-memory preset store per account: {account: {seq, log[(seq, kind, id, data|None)], dsp{}, eq{}, registry{}}}."""
        if not hasattr(self, "_cloud"):
            self._cloud = {}
        return self._cloud

    def _cloud_account(self, account, profile=None):
        if account not in self.cloud:
            eq_id = "8c1d2f3e-4a5b-4c6d-8e7f-90a1b2c3d4e5"
            band = lambda t, f, g, q: {"type": t, "is_enabled": True, "frequency": f, "gain_db": g, "q": q, "slope": 6}
            eq = {"equalizerPresetId": eq_id, "name": "Warm", "profileId": profile, "version": 1,
                  "equalizerSettings": {"is_enabled": True, "gain_db": -3.0, "bands": [band("low_shelf", 100, 3.0, 0.7), band("peak_dip", 200, 0.0, 1.0),
                                                                                        band("peak_dip", 1000, 0.0, 1.0), band("peak_dip", 2000, -1.0, 1.0),
                                                                                        band("high_shelf", 6000, -2.0, 0.7)]},
                  "restorePointSettings": None}
            def preset(pid, name, icon, order, eq_ref, xfeed):
                s = {"dsd": {"dsd_to_pcm_filter": "lowpass_30KHz", "dsd_to_pcm_gain_db": 6.0, "modulator": "5th_order_clans"},
                     "sample_rate_conversion": {"mode": "for_compatibility_only", "sample_rate": 44100, "filter": "minimum_phase_precise"},
                     "balance": {"is_enabled": False, "channel_gain_db": [0.0, 0.0], "mono_mode": False},
                     "headroom_management": {"mode": "auto", "manual_gain_db": -3.0},
                     "volume_leveling": {"is_enabled": True, "mode": "auto", "default_gain_db": -5.0, "target_level_db": -14.0},
                     "crossfeed": {"is_enabled": xfeed, "feed_level_db": 6.0, "frequency": 700.0},
                     "parametric_eq": dict(eq["equalizerSettings"], is_enabled=bool(eq_ref)),
                     "headphone_eq": {"is_enabled": False, "repositoryUrl": "https://opra.roonlabs.net/", "vendor": None, "product": None, "equalizer": None}}
                return {"dspPresetId": pid, "name": name, "icon": icon, "modificationTime": "2026-12-01T10:00:00.000Z", "version": 1, "profileId": profile,
                        "dspSettings": s, "restorePointSettings": None, "order": order, "isVirtual": False, "createdForDeviceId": None,
                        "equalizerPreset": eq_ref, "restorePointEqPreset": None}
            st = {"seq": 3, "log": [], "dsp": {}, "eq": {eq_id: eq}, "registry": {"arc/settings/version": 1}}
            for p in (preset("0f1e2d3c-4b5a-4968-8778-695a4b3c2d1e", "Studio headphones", "headphones", 0, eq_id, True),
                      preset("1a2b3c4d-5e6f-4a7b-8c9d-0e1f2a3b4c5d", "Car", "car1", 1, None, False)):
                st["dsp"][p["dspPresetId"]] = p
            st["log"] = [(1, "equalizerPreset", eq_id, True)] + [(2 + i, "dspPreset", k, True) for i, k in enumerate(st["dsp"])]
            st["log"].append((3, "registry", "arc/settings/version", True))
            self.cloud[account] = st
        return self.cloud[account]

    def cloud_sync(self, req, account, profile=None):
        """POST /2/arc/sync for one account. Mutations are applied in order (last write wins); the reply lists every
        change after the client's token (all live objects for a null token). Token "arc:<seq>". [impl]"""
        st = self._cloud_account(account, profile)
        for mu in req.get("mutations") or []:
            t = mu.get("type") or ""
            kind, _, op = t.partition(".")
            if kind not in ("dspPreset", "equalizerPreset") or op not in ("update", "remove"):
                raise ValueError(f"unknown cloud mutation type {t!r}")
            pid = mu.get("dspPresetId" if kind == "dspPreset" else "equalizerPresetId")
            if not pid:
                raise ValueError("cloud mutation without a preset id")
            table = st["dsp"] if kind == "dspPreset" else st["eq"]
            st["seq"] += 1
            if op == "update":
                if not isinstance(mu.get("data"), dict):
                    raise ValueError("update without data")
                table[pid] = mu["data"]
                st["log"].append((st["seq"], kind, pid, True))
            else:
                table.pop(pid, None)
                st["log"].append((st["seq"], kind, pid, False))
        tok = req.get("token")
        m = re.fullmatch(r"arc:(\d+)", tok or "")
        since = int(m.group(1)) if m and int(m.group(1)) <= st["seq"] else None
        last = {}
        for seq, kind, oid, live in st["log"]:
            if since is None or seq > since:
                last[(kind, oid)] = live
        out = {"token": f"arc:{st['seq']}", "registry": {"updated": [], "removed": []},
               "dspPreset": {"updated": [], "removed": []}, "equalizerPreset": {"updated": [], "removed": []}}
        for (kind, oid), live in last.items():
            if kind == "registry":
                if oid in st["registry"]:
                    out["registry"]["updated"].append({"path": oid, "value": st["registry"][oid]})
                elif since is not None:
                    out["registry"]["removed"].append(oid)
                continue
            table = st["dsp"] if kind == "dspPreset" else st["eq"]
            idk = "dspPresetId" if kind == "dspPreset" else "equalizerPresetId"
            if oid in table:
                out[kind]["updated"].append({idk: oid, "data": table[oid]})
            elif since is not None:
                out[kind]["removed"].append(oid)
        return out


    # ---- car library (doc 21.1), --ui only; an addition, nothing above calls it ----------------------------------------

    CAR_SORTS = {"albums": {"album_title": "alpha", "album_artist": "alpha", "date_added": "top", "most_played": "top", "date": "top", "random": "random"},
                 "artists": {"name": "alpha", "most_played": "top", "album_count": "top", "random": "random"}}

    def car_library(self, kind, req):
        """POST /browse/carlibrary/{albums,artists}: CarLibraryBrowser + CarLibraryChunker, simplified chunking by first
        letter (non-letters "#"), small buckets packed up to the threshold, labels joined with an en dash. Returns
        (code, body)."""
        if not req.get("surface") or not req.get("sort"):
            return 400, "surface and sort are required"
        if not isinstance(req.get("browseSettings"), dict):
            return 400, "browseSettings is required"
        sort = req["sort"]
        cls = self.CAR_SORTS[kind].get(sort)
        if not cls:
            return 400, f"unknown sort '{sort}'"
        threshold = 150 if req["surface"] == "android_auto" else 499
        if kind == "albums":
            table = self.albums
            key = (lambda x: (table[x].get("albumArtist") or "").lower()) if sort == "album_artist" else (lambda x: (table[x].get("title") or "").lower())
            order = {"date_added": lambda x: -_h(x) % 997, "most_played": lambda x: _h(x + "p"), "date": lambda x: table[x].get("releaseDate") or ""}.get(sort)
        else:
            table = self.artists
            key = lambda x: (table[x].get("name") or "").lower()
            order = {"most_played": lambda x: _h(x + "p"), "album_count": lambda x: -_h(x + "c") % 50}.get(sort)
        if cls == "random":
            ids = sorted(table, key=lambda x: _h(x + "r"))[:threshold]
            return 200, {"threshold": threshold, "totalCount": len(table), "ids": ids}
        if cls == "top":
            ids = sorted(table, key=order, reverse=(sort == "date"))[:threshold]
            return 200, {"threshold": threshold, "totalCount": len(table), "ids": ids}
        ids = sorted(table, key=key)
        off, cnt = req.get("offset"), req.get("count")
        if off is not None or cnt is not None:
            o = max(0, int(off or 0)); c = max(0, int(cnt if cnt is not None else len(ids)))
            return 200, {"threshold": threshold, "totalCount": len(ids), "ids": ids[o:o + c]}
        if len(ids) <= threshold:
            return 200, {"threshold": threshold, "totalCount": len(ids), "ids": ids}
        def letter(x):
            c = (key(x) or "#")[:1].upper()
            return c if c.isalpha() else "#"
        buckets = []
        for i, x in enumerate(ids):
            l = letter(x)
            if buckets and buckets[-1][0] == l:
                buckets[-1][2] += 1
            else:
                buckets.append([l, i, 1])
        chunks, cur = [], None
        for l, i, n in buckets:
            if cur and cur["count"] + n <= threshold:
                cur["count"] += n; cur["last"] = l
            else:
                if cur: chunks.append(cur)
                cur = {"offset": i, "count": n, "first": l, "last": l}
        if cur: chunks.append(cur)
        out = [{"offset": c["offset"], "count": c["count"], "label": c["first"] if c["first"] == c["last"] else c["first"] + "\u2013" + c["last"]} for c in chunks]
        return 200, {"threshold": threshold, "totalCount": len(ids), "chunks": out}

# ---- OPRA stand-in (doc 19.5): <base>/opra/database_v1.jsonl and its images -----------------------------------------

def _opra_lines():
    v = lambda i, n, o: {"type": "vendor", "id": i, "data": {"name": n, "official_name": o, "blurb": f"{n} (mock vendor).", "logo": f"vendors/{i}/logo.png"}}
    p = lambda i, vid, n, sub: {"type": "product", "id": i, "data": {"vendor_id": vid, "name": n, "blurb": f"{n} (mock product).", "type": "headphones",
                                                                     "subtype": sub, "line_art_svg": None, "line_art_96x64_png": f"products/{i}/line_art_96x64.png"}}
    b = lambda t, f, g=None, q=None, slope=None: {k: x for k, x in (("type", t), ("frequency", f), ("gain_db", g), ("q", q), ("slope", slope)) if x is not None}
    e = lambda i, pid, author, gain, bands: {"type": "eq", "id": i, "data": {"product_id": pid, "author": author, "details": "Mock measurement, not real data.",
                                                                             "link": None, "type": "parametric_eq",
                                                                             "parameters": {"gain_db": gain, "bands": bands}}}
    return [
        v("mockaudio", "Mock Audio", "Mock Audio Corporation"),
        v("sampleacoustics", "Sample Acoustics", None),
        v("testear", "TestEar", "TestEar Ltd."),
        p("mockaudio-hp1", "mockaudio", "HP-1", "over_the_ear"),
        p("mockaudio-bud", "mockaudio", "Bud Pro", "in_ear"),
        p("sampleacoustics-s2", "sampleacoustics", "S2 Open", "on_ear"),
        p("testear-e1", "testear", "E1", "earbuds"),
        e("mockaudio-hp1-a", "mockaudio-hp1", "Mock Lab", -6.2, [b("low_shelf", 105, 5.5, 0.71), b("peak_dip", 180, -2.4, 0.9),
                                                                 b("peak_dip", 3100, -3.0, 2.5), b("peak_dip", 5600, 2.1, 4.0), b("high_shelf", 10000, -1.5, 0.71)]),
        e("mockaudio-hp1-b", "mockaudio-hp1", "Another Lab", -4.0, [b("peak_dip", 60, 4.0, 0.5), b("peak_dip", 2500, -2.0, 1.8)]),
        e("mockaudio-bud-a", "mockaudio-bud", "Mock Lab", -3.5, [b("low_shelf", 90, 3.0, 0.7), b("high_pass", 20, slope=12), b("peak_dip", 7800, -4.0, 3.0)]),
        e("sampleacoustics-s2-a", "sampleacoustics-s2", "Mock Lab", -2.0, [b("peak_dip", 1500, 1.5, 1.0), b("low_pass", 18000, slope=6), b("band_stop", 6000, q=8.0)]),
        e("testear-e1-a", "testear-e1", "Mock Lab", -1.0, [b("high_shelf", 8000, 2.0, 0.7), b("band_pass", 1000, q=0.5)]),
    ]


OPRA_LINES = _opra_lines()


def opra_file(rel):
    """(content type, bytes) for a path under <base>/opra/, or None."""
    if rel == "database_v1.jsonl":
        return "application/jsonl", "".join(json.dumps(x, ensure_ascii=False) + "\n" for x in OPRA_LINES).encode()
    m = re.fullmatch(r"(vendors|products)/([a-z0-9-]+)/(logo|line_art_96x64)\.png", rel)
    if m and any(x["id"] == m.group(2) for x in OPRA_LINES):
        hv = _h(m.group(2))
        w, h = (96, 64) if m.group(3) == "line_art_96x64" else (128, 128)
        return "image/png", _png(w, h, (hv % 200 + 40, (hv >> 8) % 200 + 40, (hv >> 16) % 200 + 40), (250, 250, 250))
    return None


# ---- ETDP containers from the fixture audio (doc 16.3) ---------------------------------------------------------------

def _crc_table(poly):
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = ((c << 1) ^ poly) & 0xFFFFFFFF if c & 0x80000000 else (c << 1) & 0xFFFFFFFF
        t.append(c)
    return t


_OGG_CRC = _crc_table(0x04C11DB7)


def ogg_crc(data):
    c = 0
    for b in data:
        c = ((c << 8) & 0xFFFFFFFF) ^ _OGG_CRC[((c >> 24) ^ b) & 0xFF]
    return c


def ogg_page(serial, seq, granule, flags, packet):
    """One Ogg page holding exactly one whole packet (< 65025 bytes)."""
    lace = [255] * (len(packet) // 255) + [len(packet) % 255]
    if len(lace) > 255:
        raise ValueError("packet too large for one page")
    hdr = b"OggS" + bytes([0, flags]) + struct.pack("<qII", granule, serial, seq) + b"\0\0\0\0" + bytes([len(lace)]) + bytes(lace)
    page = bytearray(hdr + packet)
    page[22:26] = struct.pack("<I", ogg_crc(page))
    return bytes(page)


def ogg_packets(data):
    """Packets of every logical stream in an Ogg file, in order, as (serial, packet, granule-of-the-page-that-ended-it)."""
    out, pos, part = [], 0, {}
    while pos + 27 <= len(data):
        if data[pos:pos + 4] != b"OggS":
            raise ValueError("not an Ogg page")
        granule, serial = struct.unpack_from("<qI", data, pos + 6)
        nseg = data[pos + 26]
        lace = data[pos + 27:pos + 27 + nseg]
        body = pos + 27 + nseg
        for l in lace:
            part[serial] = part.get(serial, b"") + data[body:body + l]
            body += l
            if l < 255:
                out.append((serial, part.pop(serial), granule))
        pos = body
    return out


def _opus_samples(pkt):
    toc = pkt[0]
    cfg = toc >> 3
    if cfg < 12:
        fs = (480, 960, 1920, 2880)[cfg % 4]
    elif cfg < 16:
        fs = (480, 960)[cfg % 2]
    else:
        fs = (120, 240, 480, 960)[cfg % 4]
    c = toc & 3
    n = 1 if c == 0 else 2 if c in (1, 2) else (pkt[1] & 0x3F if len(pkt) > 1 else 0)
    return fs * n


def ogg_opus_from_segments(paths, serial=0x524F4F4E):
    """One continuous Ogg Opus stream (doc 16.3 Opus packer) from the per-segment HLS fixtures: OpusHead and OpusTags of
    the first segment, then the audio packets of every segment, granules recounted. [impl] (the fixtures were encoded
    per segment, so each later segment's pre-roll is audible as a few ms; fine for a mock)."""
    head = tags = None
    audio = []
    for p in paths:
        for _, pkt, _ in ogg_packets(open(p, "rb").read()):
            if pkt.startswith(b"OpusHead"):
                head = head or pkt
            elif pkt.startswith(b"OpusTags"):
                tags = tags or pkt
            else:
                audio.append(pkt)
    pre_skip = struct.unpack_from("<H", head, 10)[0]
    out = [ogg_page(serial, 0, 0, 0x02, head), ogg_page(serial, 1, 0, 0, tags)]
    g = pre_skip
    for i, pkt in enumerate(audio):
        g += _opus_samples(pkt)
        out.append(ogg_page(serial, 2 + i, g, 0x04 if i == len(audio) - 1 else 0, pkt))
    return b"".join(out)


_CRC8 = [0] * 256
for _i in range(256):
    _c = _i
    for _ in range(8):
        _c = ((_c << 1) ^ 0x07) & 0xFF if _c & 0x80 else (_c << 1) & 0xFF
    _CRC8[_i] = _c


def _flac_frame_header(data, pos):
    """(header length, block size, coded frame/sample number) of a valid FLAC frame header at pos (sync, reserved bits
    and CRC-8 checked), else (0, 0, None)."""
    bad = (0, 0, None)
    if pos + 6 > len(data) or data[pos] != 0xFF or data[pos + 1] not in (0xF8, 0xF9):
        return bad
    bs, sr = data[pos + 2] >> 4, data[pos + 2] & 15
    if bs == 0 or sr == 15 or data[pos + 3] & 1 or (data[pos + 3] >> 4) > 10:
        return bad
    b = data[pos + 4]
    for lead, n, mask in ((0x00, 0, 0x7F), (0xC0, 1, 0x1F), (0xE0, 2, 0x0F), (0xF0, 3, 0x07), (0xF8, 4, 0x03), (0xFC, 5, 0x01), (0xFE, 6, 0x00)):
        top = (0x80 if n == 0 else (0xFF << (6 - n)) & 0xFF)
        if b & top == lead:
            break
    else:
        return bad
    num, i = b & mask, pos + 5
    for _ in range(n):
        if i >= len(data) or data[i] & 0xC0 != 0x80:
            return bad
        num = num << 6 | data[i] & 0x3F
        i += 1
    if bs == 6:
        size = data[i] + 1; i += 1
    elif bs == 7:
        size = (data[i] << 8 | data[i + 1]) + 1; i += 2
    else:
        size = 192 if bs == 1 else 576 << (bs - 2) if bs <= 5 else 256 << (bs - 8)
    i += 1 if sr == 12 else 2 if sr in (13, 14) else 0
    if i >= len(data):
        return bad
    c = 0
    for x in data[pos:i]:
        c = _CRC8[c ^ x]
    return (i + 1 - pos, size, num) if c == data[i] else bad


def ogg_flac_from_flac(path, serial=0x464C4143):
    """The ETDP FLAC packer's payload (doc 16.3): one Ogg FLAC stream (FLAC-to-Ogg mapping 1.0) made from a native FLAC
    file. Like libFLAC's Ogg encoder without a seek callback, STREAMINFO says total_samples 0 and MD5 0."""
    d = open(path, "rb").read()
    if d[:4] != b"fLaC":
        raise ValueError("not a FLAC file")
    pos, blocks = 4, []
    while True:
        hdr = d[pos]
        n = int.from_bytes(d[pos + 1:pos + 4], "big")
        blocks.append((hdr & 0x7F, bytearray(d[pos + 4:pos + 4 + n])))
        pos += 4 + n
        if hdr & 0x80:
            break
    info = blocks[0][1]
    info[13] &= 0xF0                      # total samples (36 bits from byte 13, low nibble) = 0
    info[14:18] = b"\0\0\0\0"
    info[18:34] = b"\0" * 16              # MD5 = 0
    rest = [(t, b) for t, b in blocks[1:] if t == 4]   # keep VORBIS_COMMENT only, like libFLAC's default
    meta = lambda t, b, last: bytes([(0x80 if last else 0) | t]) + len(b).to_bytes(3, "big") + bytes(b)
    first = b"\x7fFLAC\x01\x00" + len(rest).to_bytes(2, "big") + b"fLaC" + meta(0, info, not rest)
    pages = [ogg_page(serial, 0, 0, 0x02, first)]
    for k, (t, b) in enumerate(rest):
        pages.append(ogg_page(serial, len(pages), 0, 0, meta(t, b, k == len(rest) - 1)))
    starts, p, frame, sample = [], pos, 0, 0
    while p < len(d) - 1:
        hl, size, num = _flac_frame_header(d, p)
        # a real header carries the next frame number (fixed block size) or sample number (variable): skips false syncs
        if hl and num == (frame if d[p + 1] == 0xF8 else sample):
            starts.append((p, size))
            frame += 1
            sample += size
            p += hl
        else:
            p += 1
    g = 0
    for k, (s, size) in enumerate(starts):
        e = starts[k + 1][0] if k + 1 < len(starts) else len(d)
        g += size
        pages.append(ogg_page(serial, len(pages), g, 0x04 if k == len(starts) - 1 else 0, d[s:e]))
    return b"".join(pages)
