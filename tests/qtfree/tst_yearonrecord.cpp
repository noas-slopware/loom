// The Year On Record pages (YearOnRecord2) from an invented recap: order, wording, counts, and what happens to odd documents.
#include "Harness.h"

#include "daemon2/live/YearOnRecord2.h"

#include <fstream>
#include <iterator>

using loom::base::Json;
using namespace loom::daemon2;

namespace {
Json recap()
{
    std::ifstream f(LOOM_QTFREE_TEST_DATA "/year-on-record.json");
    return Json::parse(std::string((std::istreambuf_iterator<char>(f)), {}));
}
std::string kinds(const Json &pages)
{
    std::string out;
    for (const Json &p : pages)
        out += p["kind"].get<std::string>() + " ";
    return out;
}
Json page(const Json &r, const std::string &kind)
{
    for (const Json &p : yor::pages(r))
        if (p["kind"] == kind)
            return p;
    return Json();
}
std::string plain(const Json &v)
{
    if (v.is_string())
        return v.get<std::string>();
    std::string out;
    for (const Json &run : v)
        out += run["t"].get<std::string>();
    return out;
}
} // namespace

TEST_CASE(everyPageInOrder)
{
    CHECK_EQ(kinds(yor::pages(recap())), "opening timeWellSpent topArtist soundedLike yourComposer creditedPerformer genres shelf startToFinish "
                                         "biggestMonth soundOfYourYear topAlbums topTracks forNext endCredits ");
    CHECK_EQ(yor::year(recap()), 2026);
    CHECK_EQ(yor::playlistName(2026), "Year On Record 2026");
    CHECK_EQ(yor::playlistTrackIds(recap()).size(), size_t(23));
    CHECK(!yor::nextAlbumId(recap()).empty());
}

TEST_CASE(sentences)
{
    const Json r = recap();
    CHECK_EQ(plain(page(r, "opening")["began"]), "It began on January 3 with Paper Tides at Low Noon.");
    CHECK_EQ(plain(page(r, "topArtist")["discography"]), "You played 3 of the 5 albums in the discography.");
    CHECK_EQ(plain(page(r, "soundedLike")["headline"]), "Your 2026 sounded like the mid-nineties");
    CHECK_EQ(plain(page(r, "yourComposer")["line"]), "36 hours this year, across three albums by two performers.");
    CHECK_EQ(plain(page(r, "genres")["headline"]), "Dream pop at heart, with room for orchestral music and indie folk.");
    CHECK_EQ(plain(page(r, "startToFinish")["headline"]), "You played 23 albums all the way through, led by Lantern Weather, 36 times.");
    CHECK_EQ(plain(page(r, "biggestMonth")["line"]), "2,688 minutes, more than three times a typical month.");
    CHECK_EQ(plain(page(r, "topTracks")["line"]), "46 plays on 42 different days.");
}

TEST_CASE(numbersTurnToDigitsAboveTwelve)
{
    Json r = recap();
    r["yourComposer"]["performerCount"] = 14;
    CHECK_EQ(plain(page(r, "yourComposer")["line"]), "36 hours this year, across three albums by 14 performers.");
    r["yourComposer"]["performerCount"] = 1;
    CHECK_EQ(plain(page(r, "yourComposer")["line"]), "36 hours this year, across three albums by one performer.");
}

TEST_CASE(rotationIsSaidOnceOnly)
{
    const Json p = page(recap(), "topAlbums");
    CHECK_EQ(plain(p["albums"][0]["note"]), "In rotation eleven months of the year");
    for (size_t i = 1; i < p["albums"].size(); ++i)
        CHECK_EQ(plain(p["albums"][i]["note"]), "");
}

TEST_CASE(sourcesAreSplitOnlyWhenTheCoreSaysSo)
{
    Json r = recap();
    CHECK_EQ(page(r, "soundOfYourYear")["bars"][2]["parts"].size(), size_t(2));
    r["soundOfYourYear"]["split"] = false;
    const Json bar = page(r, "soundOfYourYear")["bars"][2];
    REQUIRE(bar["parts"].size() == 1);
    CHECK_EQ(plain(bar["parts"][0]["label"]), "Your files");
    CHECK(bar["parts"][0]["share"] == bar["share"]);
}

TEST_CASE(genreNames)
{
    CHECK_EQ(yor::genreInSentence("Pop/Rock"), "pop/rock");
    CHECK_EQ(yor::genreInSentence("Celtic"), "Celtic music");
    CHECK_EQ(yor::genreInSentence("West Coast Jazz"), "West Coast jazz");
    CHECK_EQ(yor::genreInSentence("Tin Pan Alley Pop"), "Tin Pan Alley pop");
    CHECK_EQ(yor::genreInSentence("R&B"), "R&B");
}

TEST_CASE(tooLittleListening)
{
    Json r = recap();
    CHECK(yor::enoughListening(r));
    r["timeWellSpent"]["seconds"] = 15 * 3600 - 1;
    CHECK(!yor::enoughListening(r));
    r = recap();
    r["topArtist"] = nullptr;
    CHECK(yor::enoughListening(r));   // five albums that count
    r["topFiveAlbums"]["albums"] = Json::array();
    CHECK(!yor::enoughListening(r));
}

// One section the Core left out, or that makes no sense, never costs the others; no input may crash.
TEST_CASE(oddDocuments)
{
    const Json whole = recap();
    const size_t all = yor::pages(whole).size();
    for (const auto &[key, value] : whole.items()) {
        if (!value.is_object() || key == "yearTracks")
            continue;
        Json r = whole;
        r[key] = nullptr;
        CHECK_EQ(yor::pages(r).size(), all - 1);
        for (const Json &odd : {Json("text"), Json(3), Json::array(), Json::object()}) {
            r[key] = odd;
            const size_t n = yor::pages(r).size();
            CHECK(n == all - 1 || n == all);   // the opening needs no field
        }
        for (const auto &[field, old] : value.items())
            for (const Json &odd : {Json(), Json("x"), Json(-1), Json::array({nullptr, 1, "x"}), Json::object({{"a", 1}})}) {
                r[key] = value;
                r[key][field] = odd;
                CHECK(yor::pages(r).size() >= all - 1);
            }
    }
    CHECK(yor::pages(Json()).empty());
    CHECK(yor::pages(Json::array()).empty());
    CHECK(yor::pages(Json::object()).empty());
}

HARNESS_MAIN()
