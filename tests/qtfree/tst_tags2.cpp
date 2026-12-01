// tests/tst_tags.cpp against the Qt-free port (src/roon2/intern/TagCalls), same hex expectations.
#include "Harness.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/TagCalls.h"

#include "base/Strings.h"

using namespace loom::intern2;
using loom::base::fromHex;
using loom::base::toHex;

namespace {
std::string sig(const TagCall &c) { return methodSignature(c.service, c.method, c.paramTypes); }
const Bytes kProfile = fromHex("0a11111111111111111111111111111111");
} // namespace

TEST_CASE(tagQuery)
{
    Connection conn;   // never opened: DEFTYPE goes nowhere
    Remoting remoting(conn);
    const TagCall c = tagQueryCall(remoting, kProfile, 1, 2, fromHex("0a22222222222222222222222222222222"), true, " 夜 ");
    CHECK_EQ(sig(c), "Sooloos.Broker.Api.Library::TagQuery(System.Sooid, Sooloos.Broker.Api.TagQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.Tag>>)");
    // sooid(profile), then TagQueryCriteria (type 2) {UiLanguage "en", Ordering (type 1)
    // {CreatedTime, Descending}, TextFilter "夜", RequireProfiles [sooid], IncludeTagsWithNoProfile true}.
    CHECK_EQ(toHex(c.args), "110a1111111111111111111111111111111101022a0102656e0201010501010202000303e5a49c041301110a22222222222222222222222222222222050100");
}

TEST_CASE(getTag)
{
    const TagCall c = getTagCall(98, fromHex("0b33333333333333333333333333333333"));
    CHECK_EQ(sig(c), "Sooloos.Broker.Api.Library::GetTag(Sooloos.Broker.Api.Profile, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.Tag>)");
    CHECK_EQ(toHex(c.args), "62110b33333333333333333333333333333333");
}

TEST_CASE(tagItems)
{
    Connection conn;
    Remoting remoting(conn);
    const TagCall c = tagItemsCall(remoting, {"ja", "ko"}, {});
    CHECK_EQ(sig(c), "Sooloos.Broker.Api.ExplicitTag::GetItems(Sooloos.Broker.Api.TagItemQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.TagItem>>)");
    CHECK_EQ(toHex(c.args), "0102170102656e020702026a61026b6f03010105010002010000");
}

TEST_CASE(createTag)
{
    Connection conn;
    Remoting remoting(conn);
    const TagCall c = createTagCall(remoting, 98, "ドライブ");
    CHECK_EQ(sig(c), "Sooloos.Broker.Api.Library::CreateTag(Sooloos.Broker.Api.CreateTagParameters, Base.ResultCallback<Sooloos.Broker.Api.CreateTagResult>)");
    // {Name (field 1), Profile (field 4) = ref 98}: deep-roon's working tags.ts encoding.
    CHECK_EQ(toHex(c.args), "010111010ce38389e383a9e382a4e38396046200");
    const auto *m = structSchema("Sooloos.Broker.Api.CreateTagParameters");
    REQUIRE(m);
    CHECK_EQ(m->size(), size_t(7));   // catalog: Name, Description, Image, Profile, AllowDuplicateName, Criteria, TagId
    CHECK_EQ(m->at(0).shortName, "Name");
    CHECK_EQ(m->at(3).shortName, "Profile");
    CHECK_EQ(m->at(3).propType, 23);
}

TEST_CASE(playTag)
{
    Bytes broker(16, '\0');
    for (int i = 0; i < 16; ++i)
        broker[size_t(i)] = char(i);
    {
        Connection conn;
        Remoting remoting(conn);
        const TagCall c = playTagCall(remoting, 777, kProfile, broker, 25924, "radio", false);
        CHECK_EQ(sig(c), "Sooloos.Broker.Api.Transport::PlaySwim(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.SwimParameters, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
        // Radio: LimitToSeed false, LimitToLibrary false.
        CHECK_EQ(toHex(c.args), "8609110a1111111111111111111111111111111101012001000102030405060708090a0b0c0d0e0f09040181ca440f0010001101190000");
    }
    {
        Connection conn;
        Remoting remoting(conn);
        const TagCall c = playTagCall(remoting, 777, kProfile, broker, 25924, "shuffle", true);
        CHECK_EQ(toHex(c.args), "8609110a1111111111111111111111111111111101012001000102030405060708090a0b0c0d0e0f09040181ca440f0110011101190100");
    }
}

TEST_CASE(editAndDeleteTag)
{
    Connection conn;
    Remoting rem(conn);
    const TagCall rn = renameTagCall(rem, 42, "Chill");
    CHECK_EQ(sig(rn), "Sooloos.Broker.Api.Library::EditTag(Sooloos.Broker.Api.TagBase, Sooloos.Broker.Api.EditTagParameters, Base.ResultCallback<Sooloos.Broker.Api.EditTagResult>)");
    CHECK(rn.args.starts_with(Args().ref(42).data()));

    const TagCall sh = setTagOwnerCall(rem, 42, 0);
    CHECK_EQ(sig(sh), "Sooloos.Broker.Api.Library::EditTag(Sooloos.Broker.Api.TagBase, Sooloos.Broker.Api.EditTagParameters, Base.ResultCallback<Sooloos.Broker.Api.EditTagResult>)");

    const TagCall del = deleteTagCall(42);
    CHECK_EQ(sig(del), "Sooloos.Broker.Api.Library::DeleteTag(Sooloos.Broker.Api.TagBase, Base.ResultCallback)");
    CHECK_EQ(del.args, Args().ref(42).data());
}

HARNESS_MAIN()
