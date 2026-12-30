#include "Lyrics.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

using namespace loom;

class TestLyrics : public QObject {
    Q_OBJECT
private slots:
    void parsesTimestampsTagsAndRepeats()
    {
        const auto lines = parseLrc(QStringLiteral(
            "[ar:Someone]\n[ti:Song]\n\n[00:11.28]first\n[00:14.75]second line \n[01:02.5][00:05.00]chorus\n[00:20]\nno stamp\n"));
        QCOMPARE(lines.size(), 5);
        QCOMPARE(lines[0].ms, 5000);
        QCOMPARE(lines[0].text, QStringLiteral("chorus"));
        QCOMPARE(lines[1].ms, 11280);
        QCOMPARE(lines[2].text, QStringLiteral("second line"));
        QCOMPARE(lines[3].ms, 20000);
        QCOMPARE(lines[3].text, QString());   // instrumental gap
        QCOMPARE(lines[4].ms, 62500);
    }

    void currentLineFollowsPosition()
    {
        Lyrics l;
        l.set(QStringLiteral("[00:00.00]a\n[00:00.10]b\n[00:00.20]c\n"), QString(), QStringLiteral("Roon"));
        QVERIFY(l.synced());
        l.setPosition(150, false);
        QCOMPARE(l.current(), 1);
        // Playing: the single-shot timer moves to the next line on time.
        QSignalSpy spy(&l, &Lyrics::currentChanged);
        l.setPosition(150, true);
        QTRY_COMPARE_WITH_TIMEOUT(l.current(), 2, 500);
        QVERIFY(spy.count() >= 1);
    }

    void dmsWordSync()
    {
        // Shape of a DMS lyrics.get result (times in seconds).
        const QJsonObject r = QJsonDocument::fromJson(R"json({"found":true,"synced":[
            {"t":1.0,"e":2.0,"x":"ab cd","voice":"v1","w":[{"t":1.0,"e":1.4,"x":"ab "},{"t":1.5,"e":2.0,"x":"cd"}]},
            {"t":1.2,"x":"(ooh)","background":true},
            {"t":3.0,"x":"ef","voice":"v2","w":[{"t":3.0,"x":"e"},{"t":3.2,"x":"X"}]}],
            "attribution":{"name":"Apple Music"}})json").object();
        Lyrics l;
        l.setDms(r);
        QVERIFY(l.wordSynced());
        QCOMPARE(l.source(), QStringLiteral("Apple Music"));
        const QVariantList lines = l.lines();
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines[0].toMap().value("words").toList().size(), 2);
        QCOMPARE(lines[1].toMap().value("background").toBool(), true);
        QCOMPARE(lines[2].toMap().value("voice").toInt(), 1);
        QCOMPARE(lines[2].toMap().value("words").toList().size(), 0);   // words don't spell the line: dropped
        l.setPosition(1600, false);
        QCOMPARE(l.current(), 0);   // background line doesn't take over the lead
        QCOMPARE(l.currentWord(), 2);
        l.setPosition(1200, false);
        QCOMPARE(l.currentWord(), 1);
    }

    void plainOnly()
    {
        Lyrics l;
        l.set(QString(), QStringLiteral("words"), QStringLiteral("Roon"));
        QVERIFY(l.available());
        QVERIFY(!l.synced());
        QCOMPARE(l.current(), -1);
    }

    // A track without lyrics still plays: the progress bars read this clock.
    void clockRunsWithoutLyrics()
    {
        Lyrics l;
        l.setPosition(81000, true);
        l.clear();
        QTRY_VERIFY_WITH_TIMEOUT(l.nowMs() > 81000, 1000);
        l.setPosition(90000, false);
        const qint64 at = l.nowMs();
        QTest::qWait(20);
        QCOMPARE(l.nowMs(), at);
    }

    void exactTickReanchorsAndMidSecondIgnored()
    {
        const QJsonObject r = QJsonDocument::fromJson(R"json({"found":true,"synced":[
            {"t":150.0,"e":152.8,"x":"prev line","w":[{"t":150.0,"e":151.0,"x":"prev "},{"t":151.0,"e":152.8,"x":"line"}]},
            {"t":153.15,"e":153.9,"x":"clicked line","w":[{"t":153.15,"e":153.6,"x":"clicked "},{"t":153.6,"e":153.9,"x":"line"}]},
            {"t":154.1,"e":155.0,"x":"next line","w":[{"t":154.1,"e":155.0,"x":"next line"}]}],
            "attribution":{"name":"Apple Music"}})json").object();
        Lyrics l;
        l.setDms(r);
        // Exact tick anchors directly.
        l.setPosition(154000, true, true);
        QCOMPARE(l.current(), 1);
        QCOMPARE(l.currentWord(), 2);
        // Mid-second structural update within 1.5s is ignored (does not pull clock back).
        QTest::qWait(150);
        QCOMPARE(l.current(), 2);
        l.setPosition(154000, true, false);
        QCOMPARE(l.current(), 2);
        // Explicit seek ignores stale pre-seek ticks and holds monotonically when Roon's
        // integer tick trails the sub-second seek target.
        l.seekTo(153150, 153150);
        QCOMPARE(l.current(), 1);
        l.setPosition(156000, true, true);   // stale pre-seek tick (> target + 2500)
        QCOMPARE(l.current(), 1);
        l.setPosition(153000, true, true);   // integer second floor below 153150: holds on line 1
        QCOMPARE(l.current(), 1);
        QVERIFY(l.nowMs() >= 153150);
    }
};

QTEST_GUILESS_MAIN(TestLyrics)
#include "tst_lyrics.moc"
