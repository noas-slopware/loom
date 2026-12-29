// Quickshell.Io's Process and StdioCollector as dux-qml-common's Proc uses them.
#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom::qs {

class StdioCollector : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text NOTIFY streamFinished)

public:
    using QObject::QObject;
    QString text() const { return QString::fromUtf8(m_data); }
    void finish(const QByteArray &data)
    {
        m_data = data;
        emit streamFinished();
    }

signals:
    void streamFinished();

private:
    QByteArray m_data;
};

class Process : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList command MEMBER m_command NOTIFY commandChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(loom::qs::StdioCollector *stdout MEMBER m_out NOTIFY collectorsChanged)
    Q_PROPERTY(loom::qs::StdioCollector *stderr MEMBER m_err NOTIFY collectorsChanged)

public:
    explicit Process(QObject *parent = nullptr);
    ~Process() override;
    bool running() const { return m_process.state() != QProcess::NotRunning; }
    void setRunning(bool on);

signals:
    void commandChanged();
    void runningChanged();
    void collectorsChanged();
    void exited(int exitCode);

private:
    void done(int code);

    QProcess m_process;
    QStringList m_command;
    StdioCollector *m_out = nullptr;
    StdioCollector *m_err = nullptr;
};

} // namespace loom::qs
