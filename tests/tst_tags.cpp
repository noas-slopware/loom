// Tag calls (src/roon/intern/TagCalls): what LiveSource sends for the Tags page, a tag's page,
// "Create tag" and the tag page's Play. CreateTag and PlaySwim are never sent to her Core while
// testing, so they are checked here byte for byte. Signatures are the catalog's
// (scratchpad ref-repo/catalog.json) verbatim; the argument bytes come from an independent
// python encoder (scratchpad tagenc/enc.py), not from this code.
#include "intern/Args.h"
#include "intern/Connection.h"
#include "intern/Remoting.h"
#include "intern/TagCalls.h"

#include <QTest>

using namespace loom::intern;

class TstTags : public QObject {
    Q_OBJECT
    static QString sig(const TagCall &c) { return methodSignature(c.service, c.method, c.paramTypes); }
    const QByteArray profile = QByteArray::fromHex("0a11111111111111111111111111111111");

private slots:
    void tagQuery()
    {
        Connection conn;   // never opened: DEFTYPE goes nowhere
        Remoting remoting(&conn);
        const TagCall c = tagQueryCall(remoting, profile, 1, 2, QByteArray::fromHex("0a22222222222222222222222222222222"), true, QStringLiteral(" 夜 "));
        QCOMPARE(sig(c), QStringLiteral("Sooloos.Broker.Api.Library::TagQuery(System.Sooid, Sooloos.Broker.Api.TagQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.Tag>>)"));
        // sooid(profile), then TagQueryCriteria (type 2) {UiLanguage "en", Ordering (type 1)
        // {CreatedTime, Descending}, TextFilter "夜", RequireProfiles [sooid], IncludeTagsWithNoProfile true}.
        QCOMPARE(c.args.toHex(), QByteArray("110a1111111111111111111111111111111101022a0102656e0201010501010202000303e5a49c041301110a22222222222222222222222222222222050100"));
    }

    void getTag()
    {
        const TagCall c = getTagCall(98, QByteArray::fromHex("0b33333333333333333333333333333333"));
        QCOMPARE(sig(c), QStringLiteral("Sooloos.Broker.Api.Library::GetTag(Sooloos.Broker.Api.Profile, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.Tag>)"));
        QCOMPARE(c.args.toHex(), QByteArray("62110b33333333333333333333333333333333"));
    }

    void tagItems()
    {
        Connection conn;
        Remoting remoting(&conn);
        const TagCall c = tagItemsCall(remoting, {QStringLiteral("ja"), QStringLiteral("ko")}, {});
        QCOMPARE(sig(c), QStringLiteral("Sooloos.Broker.Api.ExplicitTag::GetItems(Sooloos.Broker.Api.TagItemQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.TagItem>>)"));
        QCOMPARE(c.args.toHex(), QByteArray("0102170102656e020702026a61026b6f03010105010002010000"));
    }

    void createTag()
    {
        Connection conn;
        Remoting remoting(&conn);
        const TagCall c = createTagCall(remoting, 98, QStringLiteral("ドライブ"));
        QCOMPARE(sig(c), QStringLiteral("Sooloos.Broker.Api.Library::CreateTag(Sooloos.Broker.Api.CreateTagParameters, Base.ResultCallback<Sooloos.Broker.Api.CreateTagResult>)"));
        // {Name (field 1), Profile (field 4) = ref 98}: deep-roon's working tags.ts encoding.
        QCOMPARE(c.args.toHex(), QByteArray("010111010ce38389e383a9e382a4e38396046200"));
        const auto *m = structSchema(QStringLiteral("Sooloos.Broker.Api.CreateTagParameters"));
        QVERIFY(m);
        QCOMPARE(m->size(), 7);   // catalog: Name, Description, Image, Profile, AllowDuplicateName, Criteria, TagId
        QCOMPARE(m->at(0).shortName, QStringLiteral("Name"));
        QCOMPARE(m->at(3).shortName, QStringLiteral("Profile"));
        QCOMPARE(m->at(3).propType, 23);
    }

    void playTag()
    {
        QByteArray broker(16, 0);
        for (int i = 0; i < 16; ++i)
            broker[i] = char(i);
        {
            Connection conn;
            Remoting remoting(&conn);
            const TagCall c = playTagCall(remoting, 777, profile, broker, 25924, QStringLiteral("radio"), false);
            QCOMPARE(sig(c), QStringLiteral("Sooloos.Broker.Api.Transport::PlaySwim(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.SwimParameters, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
            // Radio: LimitToSeed false, LimitToLibrary false.
            QCOMPARE(c.args.toHex(), QByteArray("8609110a1111111111111111111111111111111101012001000102030405060708090a0b0c0d0e0f09040181ca440f0010001101190000"));
        }
        {
            Connection conn;
            Remoting remoting(&conn);
            const TagCall c = playTagCall(remoting, 777, profile, broker, 25924, QStringLiteral("shuffle"), true);
            QCOMPARE(c.args.toHex(), QByteArray("8609110a1111111111111111111111111111111101012001000102030405060708090a0b0c0d0e0f09040181ca440f0110011101190100"));
        }
    }

    void editAndDeleteTag()
    {
        Connection conn;
        Remoting rem(&conn);
        const TagCall rn = renameTagCall(rem, 42, QStringLiteral("Chill"));
        QCOMPARE(sig(rn), QStringLiteral("Sooloos.Broker.Api.Library::EditTag(Sooloos.Broker.Api.TagBase, Sooloos.Broker.Api.EditTagParameters, Base.ResultCallback<Sooloos.Broker.Api.EditTagResult>)"));
        QVERIFY(rn.args.startsWith(Args().ref(42).data()));

        const TagCall sh = setTagOwnerCall(rem, 42, 0);
        QCOMPARE(sig(sh), QStringLiteral("Sooloos.Broker.Api.Library::EditTag(Sooloos.Broker.Api.TagBase, Sooloos.Broker.Api.EditTagParameters, Base.ResultCallback<Sooloos.Broker.Api.EditTagResult>)"));

        const TagCall del = deleteTagCall(42);
        QCOMPARE(sig(del), QStringLiteral("Sooloos.Broker.Api.Library::DeleteTag(Sooloos.Broker.Api.TagBase, Base.ResultCallback)"));
        QCOMPARE(del.args, Args().ref(42).data());
    }
};

QTEST_GUILESS_MAIN(TstTags)
#include "tst_tags.moc"
