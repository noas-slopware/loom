#include "process.h"

namespace loom::qs {

Process::Process(QObject *parent) : QObject(parent)
{
    connect(&m_process, &QProcess::finished, this, [this](int code) { done(code); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            done(127);
    });
}

Process::~Process()
{
    m_process.disconnect(this);
    if (running()) {
        m_process.kill();
        m_process.waitForFinished(100);
    }
}

void Process::setRunning(bool on)
{
    if (on == running())
        return;
    if (!on) {
        m_process.terminate();
        return;
    }
    if (m_command.isEmpty())
        return;
    m_process.start(m_command.first(), m_command.mid(1), QIODevice::ReadOnly);
    emit runningChanged();
}

void Process::done(int code)
{
    if (m_out)
        m_out->finish(m_process.readAllStandardOutput());
    if (m_err)
        m_err->finish(m_process.readAllStandardError());
    emit runningChanged();
    emit exited(code);
}

} // namespace loom::qs
