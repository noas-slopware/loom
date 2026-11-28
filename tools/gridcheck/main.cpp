#include "PagedQuery.h"
#include "Sood.h"
#include "intern/Session.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QTimer>
#include <cstdio>

using namespace loom;
using namespace loom::intern;

namespace {
QString imageKeyOf(const ObjectGraph &g, const RoonObject &o)
{
    static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
    const RoonObject *im = g.object(o.ref(QStringLiteral("Image")));
    if (!im)
        return {};
    const auto m = keyRe.match(im->str(QStringLiteral("Url")));
    return m.hasMatch() ? m.captured(1) : QString();
}
QVariantMap albumRow(const ObjectGraph &g, const RoonObject &a)
{
    return {{QStringLiteral("key"), QString::number(a.field(QStringLiteral("AlbumId")).toULongLong())},
            {QStringLiteral("title"), a.str(QStringLiteral("Title"))},
            {QStringLiteral("image"), imageKeyOf(g, a)},
            {QStringLiteral("imgoid"), QString::number(a.ref(QStringLiteral("Image")))},
            {QStringLiteral("oid"), QString::number(a.oid)}};
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const int passes = argc > 1 ? atoi(argv[1]) : 3;
    Sood sood;
    Session *session = nullptr;
    PagedQuery *albums = nullptr;
    // albumId -> first (image key, image oid) seen; and every row's history.
    QHash<QString, QString> firstImage;
    int mismatches = 0, checked = 0;
    QList<int> plan;
    int step = 0;
    QTimer timeout;
    timeout.setSingleShot(true);

    std::function<void()> next;
    auto pageComplete = [&](int page) {
        const int first = page * PagedQuery::kPageSize;
        const int last = qMin(first + PagedQuery::kPageSize, albums->rowCount());
        for (int i = first; i < last; ++i)
            if (albums->get(i).value(QStringLiteral("title")).toString().isEmpty())
                return false;
        return true;
    };
    auto checkPage = [&](int page) {
        const int first = page * PagedQuery::kPageSize;
        const int last = qMin(first + PagedQuery::kPageSize, albums->rowCount());
        for (int i = first; i < last; ++i) {
            const QVariantMap r = albums->get(i);
            const QString id = r.value(QStringLiteral("key")).toString();
            const QString img = r.value(QStringLiteral("image")).toString();
            ++checked;
            auto it = firstImage.find(id);
            if (it == firstImage.end()) {
                firstImage.insert(id, img);
                std::fprintf(stderr, "ROW\t%d\t%s\t%s\t%s\n", i, qPrintable(id), qPrintable(img), qPrintable(r.value(QStringLiteral("title")).toString()));
            } else if (*it != img) {
                ++mismatches;
                std::printf("MISMATCH row %d album %s \"%s\": was %s now %s (album oid %s, image oid %s)\n", i, qPrintable(id),
                            qPrintable(r.value(QStringLiteral("title")).toString()), qPrintable(*it), qPrintable(img),
                            qPrintable(r.value(QStringLiteral("oid")).toString()), qPrintable(r.value(QStringLiteral("imgoid")).toString()));
            }
        }
    };
    int waitingPage = -1;
    next = [&] {
        if (step >= plan.size()) {
            std::printf("done: %d rows checked, %d mismatches, %d objects in graph\n", checked, mismatches,
                        int(session->graph().objectCount()));
            QCoreApplication::exit(mismatches ? 1 : 0);
            return;
        }
        waitingPage = plan.at(step++);
        albums->data(albums->index(waitingPage * PagedQuery::kPageSize), Qt::UserRole + 2);   // asks for the page
        timeout.start(15000);
    };
    QObject::connect(&timeout, &QTimer::timeout, [&] {
        int missing = 0;
        for (int i = waitingPage * PagedQuery::kPageSize; i < qMin((waitingPage + 1) * PagedQuery::kPageSize, albums->rowCount()); ++i)
            if (albums->get(i).value(QStringLiteral("title")).toString().isEmpty())
                ++missing;
        std::printf("page %d incomplete after 15 s: %d rows without data\n", waitingPage, missing);
        checkPage(waitingPage);
        QTimer::singleShot(2500, next);
    });

    QObject::connect(&sood, &Sood::coreFound, [&](const CoreInfo &c) {
        if (session)
            return;
        session = new Session(nullptr);
        QObject::connect(session, &Session::closed, [](const QString &why) {
            std::printf("closed: %s\n", qPrintable(why));
            QCoreApplication::exit(2);
        });
        QObject::connect(session, &Session::ready, [&] {
            albums = new PagedQuery(QStringLiteral("Album"),
                                    {QStringLiteral("key"), QStringLiteral("title"), QStringLiteral("image"), QStringLiteral("imgoid"), QStringLiteral("oid")},
                                    albumRow, nullptr);   // outlives main's locals' users: never torn down mid-exit
            QObject::connect(albums, &QAbstractItemModel::modelReset, [&] {
                if (!plan.isEmpty() || albums->rowCount() == 0)
                    return;
                const int pages = (albums->rowCount() + PagedQuery::kPageSize - 1) / PagedQuery::kPageSize;
                std::printf("%d albums, %d pages, %d passes\n", albums->rowCount(), pages, passes);
                for (int p = 0; p < passes; ++p) {
                    for (int i = 0; i < pages; ++i) plan.append(i);
                    for (int i = pages - 1; i >= 0; --i) plan.append(i);
                }
                next();
            });
            QObject::connect(albums, &QAbstractItemModel::dataChanged, [&] {
                if (waitingPage >= 0 && timeout.isActive() && pageComplete(waitingPage)) {
                    timeout.stop();
                    checkPage(waitingPage);
                    // Give the release sweep (2 s) time to run between steps, like scrolling does.
                    QTimer::singleShot(2500, next);
                }
            });
            albums->start(session, {});
        });
        session->open(c.host.toString(), c.uniqueId);
    });
    sood.query();
    return app.exec();
}
