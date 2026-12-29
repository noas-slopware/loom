#include "fileview.h"

#include <QFile>

namespace loom::qs {

void FileView::setPath(const QString &path)
{
    if (path == m_path)
        return;
    m_path = path;
    emit pathChanged();
    if (m_complete)
        reload();
}

void FileView::componentComplete()
{
    m_complete = true;
    reload();
}

void FileView::reload()
{
    m_data.clear();
    if (m_path.isEmpty())
        return;
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (m_printErrors)
            qWarning("FileView: %s: %s", qPrintable(m_path), qPrintable(f.errorString()));
        emit loadFailed(int(f.error()));
        return;
    }
    m_data = f.readAll();
    emit loaded();
}

} // namespace loom::qs
