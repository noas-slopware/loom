// Parity round 2, agent G: the pure parts (item menu entries 9, 10, 14, 27; Roon's collaborator names; the Essentials deck's
// rules). Included by tst_daemon2.cpp after its item menu helpers (ids, labels).
#include "daemon2/live/HomeTexts2.h"
#include "daemon2/live/LiveNpEssentials2.h"

TEST_CASE(itemMenuRoundG)
{
    using loom::daemon2::MenuFacts;
    using loom::daemon2::buildItemMenu;
    MenuFacts base;
    base.hasStreamingService = true;

    // #9 Go to composer: one performer that is an interesting composer, and only with the opener's showcomposerlink.
    MenuFacts a = base;
    a.kind = "artist"; a.oid = "31"; a.performerKey = "4401"; a.context = "grid"; a.libraryObject = true;
    a.composerInteresting = true;
    CHECK(ids(buildItemMenu(a)).find("goComposer") == std::string::npos);   // no page of Roon 1728 passes the flag
    a.showComposerLink = true;
    Json m = buildItemMenu(a);
    CHECK_EQ(ids(m), std::string("addTag goComposer export edit ban"));
    for (const Json &e : jget(m, "entries"))
        if (jstr(e, "id") == "goComposer") {
            CHECK_EQ(jstr(e, "label"), std::string("Go to composer"));
            CHECK_EQ(jstr(jget(e, "open"), "page"), std::string("artist"));
            CHECK_EQ(jstr(jget(e, "open"), "oid"), std::string("31"));
            CHECK_EQ(jstr(jget(e, "open"), "key"), std::string("4401"));
        }
    a.composerInteresting = false;
    CHECK(ids(buildItemMenu(a)).find("goComposer") == std::string::npos);

    // #10 Go to performer: one composer that is an interesting performer (or producer), with showperformerlink.
    MenuFacts c = base;
    c.kind = "composer"; c.oid = "32"; c.context = "grid"; c.libraryObject = true; c.performerInteresting = true; c.showPerformerLink = true;
    CHECK_EQ(labels(buildItemMenu(c)), std::string("Add to tag | Go to performer | Export... | Edit... | Ban this composer"));

    // #14 Contribute Essentials (Roon's Drops contribution) is Roon identity: never in the artist page's menu.
    MenuFacts ar = base;
    ar.kind = "artist"; ar.oid = "5"; ar.context = "artistPage"; ar.libraryObject = ar.identified = true; ar.essentialsAvailable = true;
    m = buildItemMenu(ar);
    CHECK_EQ(ids(m), std::string("addTag share export viewTracks viewAlbums edit ban"));

    // #27 Save a local copy: a read-only playlist on a Core without playlist parameters; it calls clonePlaylistToLocal.
    MenuFacts p = base;
    p.kind = "playlist"; p.oid = "77"; p.playlistType = "Tidal"; p.readOnly = true; p.playlistParameters = false;
    m = buildItemMenu(p);
    CHECK_EQ(ids(m), std::string("export saveLocal"));
    for (const Json &e : jget(m, "entries"))
        if (jstr(e, "id") == "saveLocal")
            CHECK_EQ(dumpJsonQtCompact(jget(e, "call")), std::string("{\"args\":{\"oid\":\"77\"},\"method\":\"clonePlaylistToLocal\"}"));
}

// A frontend whose rows have no heart and no links (hint.plainRows) keeps in the menu what Roon leaves to the row.
TEST_CASE(itemMenuPlainRows)
{
    using loom::daemon2::MenuFacts;
    using loom::daemon2::buildItemMenu;
    MenuFacts t;
    t.kind = "track"; t.oid = "901"; t.context = "tracks"; t.libraryObject = true; t.albumKey = "7001"; t.artists = {{"11", "John Coltrane"}};
    Json m = buildItemMenu(t);
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string());
    CHECK_EQ(ids(m).find("goAlbum"), std::string::npos);
    t.plainRows = true;
    m = buildItemMenu(t);
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string("favorite"));
    CHECK(labels(m).find("Go to album | Go to John Coltrane") != std::string::npos);
    // On the album's own page there is nowhere to go.
    t.context = "albumTrack";
    m = buildItemMenu(t);
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string("favorite"));
    CHECK_EQ(ids(m).find("goAlbum"), std::string::npos);
}

TEST_CASE(roundGTexts)
{
    using loom::daemon2::moreFromNames;
    using loom::daemon2::NpEssentialsImpl;
    // translate_more_from_x (ui.broo:332-360), four names as Roon's bytes read them.
    CHECK_EQ(moreFromNames({}), std::string());
    CHECK_EQ(moreFromNames({"Ana"}), std::string("Ana"));
    CHECK_EQ(moreFromNames({"Ana", "Ben"}), std::string("Ana and Ben"));
    CHECK_EQ(moreFromNames({"Ana", "Ben", "Cy"}), std::string("Ana, Ben, and Cy"));
    CHECK_EQ(moreFromNames({"Ana", "Ben", "Cy", "Di"}), std::string("Ana, Ben, Cy, and Di"));
    CHECK_EQ(moreFromNames({"Ana", "Ben", "Cy", "Di", "Ed"}), std::string("Ana, Ben, Cy, Di, Ed"));

    // DropsDeckRules.Subtitle.
    CHECK_EQ(NpEssentialsImpl::deckSubtitle("Blue", 1959), std::string("Blue · 1959"));
    CHECK_EQ(NpEssentialsImpl::deckSubtitle("Blue", std::nullopt), std::string("Blue"));
    CHECK_EQ(NpEssentialsImpl::deckSubtitle("", 1959), std::string("1959"));
    CHECK_EQ(NpEssentialsImpl::deckSubtitle("", std::nullopt), std::string());

    // DropsCardLinks.NextToResolve: the focus, then outwards, the later card first.
    CHECK_EQ(NpEssentialsImpl::nextToResolve(0, {}), -1);
    CHECK_EQ(NpEssentialsImpl::nextToResolve(2, {false, false, false, false, false}), 2);
    CHECK_EQ(NpEssentialsImpl::nextToResolve(2, {false, false, true, false, false}), 3);
    CHECK_EQ(NpEssentialsImpl::nextToResolve(2, {false, false, true, true, false}), 1);
    CHECK_EQ(NpEssentialsImpl::nextToResolve(9, {false, true}), 0);
    CHECK_EQ(NpEssentialsImpl::nextToResolve(0, {true, true}), -1);
}
