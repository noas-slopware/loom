// Quickshell.Io's FileView as dux-qml-common's widgets use it: a file read once per path.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QQmlParserStatus>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom::qs {

class FileView : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool printErrors MEMBER m_printErrors NOTIFY printErrorsChanged)

public:
    using QObject::QObject;
    QString path() const { return m_path; }
    void setPath(const QString &path);
    Q_INVOKABLE QString text() const { return QString::fromUtf8(m_data); }
    Q_INVOKABLE QByteArray data() const { return m_data; }
    Q_INVOKABLE void reload();
    void classBegin() override {}
    void componentComplete() override;

signals:
    void pathChanged();
    void printErrorsChanged();
    void loaded();
    void loadFailed(int error);

private:
    QString m_path;
    QByteArray m_data;
    bool m_printErrors = true;
    bool m_complete = false;
};

} // namespace loom::qs
