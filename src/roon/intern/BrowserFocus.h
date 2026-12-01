// Roon's Focus panel on the Artists, Composers and Compositions pages: the columns it shows (read from the
// PerformerQueryInfo / WorkQueryInfo that Library::GetPerformerQueryInfo / GetWorkQueryInfo return for the current
// criteria) and the PerformerQueryCriteria / WorkQueryCriteria members each applied value becomes. Mapping from the
// official client's PerformerFocus.ToQueryCriteria and WorkFocus.ToQueryCriteria (Roon.Client.BrooModels); the
// Tracks page uses AlbumFocus.h's trackFocusCriteria / trackFocusColumns. Same filter rows and column maps as the Albums
// panel: filters [{column, id, text, exclude, min, max}], modes {column: "any"}.
#pragma once

#include "AlbumFocus.h"

namespace loom::intern {

// Artists (composer = false) and Composers (composer = true: the tag column is ComposerTags, export is IsComposerExportSupported).
QList<std::pair<QString, QVariant>> performerFocusCriteria(bool composer, const QVariantList &filters, const QVariantMap &modes);
QVariantList performerFocusColumns(bool composer, const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                                   const std::function<QString(const RoonObject &)> &name, bool *complete);
FocusMore performerFocusMoreMethod(bool composer, const QString &column);

QList<std::pair<QString, QVariant>> workFocusCriteria(const QVariantList &filters, const QVariantMap &modes);
QVariantList workFocusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                              const std::function<QString(const RoonObject &)> &name, bool *complete);
FocusMore workFocusMoreMethod(const QString &column);

// The object oids a filter list points at (performers, tags, storage locations): keep them alive while applied.
QList<quint64> browserFocusFilterOids(const QVariantList &filters);

} // namespace loom::intern
