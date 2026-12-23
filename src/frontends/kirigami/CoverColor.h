// The colour a picture is about, for the pages of Year On Record: its strongest hue, not its average (which is brown).
// Kirigami.ImageColors reads an item off the screen, so it finds nothing for a picture on a page that is not shown yet (and
// a share card is drawn in the same moment it opens); this one reads the picture itself, through the engine's network
// access, whose answer doesn't depend on what is on the screen.
#pragma once

#include <QColor>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>
#include <array>
#include <cmath>

namespace loom {

class CoverColor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    // Invalid until the picture is here, and for one without any colour in it (black and white covers).
    Q_PROPERTY(QColor color READ color NOTIFY colorChanged)
    Q_PROPERTY(bool found READ found NOTIFY colorChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)

public:
    using QObject::QObject;
    ~CoverColor() override { drop(); }

    QUrl source() const { return m_source; }
    QColor color() const { return m_color; }
    bool found() const { return m_color.isValid(); }
    bool loading() const { return m_reply != nullptr; }
    void setSource(const QUrl &u)
    {
        if (u == m_source)
            return;
        m_source = u;
        emit sourceChanged();
        drop();
        QQmlEngine *engine = qmlEngine(this);
        if (u.isEmpty() || !engine) {
            setColor({});
            emit loadingChanged();
            return;
        }
        m_reply = engine->networkAccessManager()->get(QNetworkRequest(u));
        connect(m_reply, &QNetworkReply::finished, this, [this] {
            QNetworkReply *r = m_reply;
            m_reply = nullptr;
            r->deleteLater();
            setColor(r->error() == QNetworkReply::NoError ? mainColor(QImage::fromData(r->readAll())) : QColor());
            emit loadingChanged();
        });
        emit loadingChanged();
    }

    // Twenty-four hues, each weighed by how colourful its pixels are; the heaviest with its neighbours, averaged.
    static QColor mainColor(const QImage &picture)
    {
        if (picture.isNull())
            return {};
        const QImage img = picture.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        struct Bin { double weight = 0, r = 0, g = 0, b = 0; };
        std::array<Bin, 24> bins;
        double all = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                const QColor c = img.pixelColor(x, y);
                const double s = c.hslSaturationF(), l = c.lightnessF();
                if (s < 0.12 || l < 0.08 || l > 0.94)
                    continue;
                const double w = s * (1 - std::abs(2 * l - 1));
                Bin &bin = bins[size_t(c.hslHueF() * 24) % 24];
                bin.weight += w, bin.r += w * c.redF(), bin.g += w * c.greenF(), bin.b += w * c.blueF();
                all += w;
            }
        if (all < 0.03 * img.width() * img.height())
            return {};
        size_t best = 0;
        double top = -1;
        for (size_t i = 0; i < 24; ++i)
            if (const double w = bins[i].weight + 0.5 * (bins[(i + 1) % 24].weight + bins[(i + 23) % 24].weight); w > top)
                top = w, best = i;
        if (bins[best].weight <= 0)
            return {};
        const Bin &b = bins[best];
        return QColor::fromRgbF(float(b.r / b.weight), float(b.g / b.weight), float(b.b / b.weight));
    }

signals:
    void sourceChanged();
    void colorChanged();
    void loadingChanged();

private:
    void drop()
    {
        if (QNetworkReply *r = m_reply) {
            m_reply = nullptr;
            r->disconnect(this);
            r->abort();
            r->deleteLater();
        }
    }
    void setColor(const QColor &c)
    {
        if (c == m_color)
            return;
        m_color = c;
        emit colorChanged();
    }
    QUrl m_source;
    QColor m_color;
    QPointer<QNetworkReply> m_reply;
};

} // namespace loom
