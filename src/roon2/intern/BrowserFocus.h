// Roon's Focus panel on the Artists, Composers and Compositions pages: the columns it shows (read from the
// PerformerQueryInfo / WorkQueryInfo that Library::GetPerformerQueryInfo / GetWorkQueryInfo return for the current
// criteria) and the PerformerQueryCriteria / WorkQueryCriteria members each applied value becomes. Mapping from the
// official client's PerformerFocus.ToQueryCriteria and WorkFocus.ToQueryCriteria (Roon.Client.BrooModels); the
// Tracks page uses AlbumFocus.h's trackFocusCriteria / trackFocusColumns. Same filter rows and column maps as the Albums
// panel: filters [{column, id, text, exclude, min, max}], modes {column: "any"}.
//
// Filters, modes and the columns are IPC data (JSON); criteria are struct members (Fields).
#pragma once

#include "AlbumFocus.h"

namespace loom::intern2 {

// Artists (composer = false) and Composers (composer = true: the tag column is ComposerTags, export is IsComposerExportSupported).
Fields performerFocusCriteria(bool composer, const loom::base::Json &filters, const loom::base::Json &modes);
loom::base::Json performerFocusColumns(bool composer, const ObjectGraph &g, const RoonObject &info, const loom::base::Json &filters,
                                       const NameFn &name, bool *complete);
FocusMore performerFocusMoreMethod(bool composer, const std::string &column);

Fields workFocusCriteria(const loom::base::Json &filters, const loom::base::Json &modes);
loom::base::Json workFocusColumns(const ObjectGraph &g, const RoonObject &info, const loom::base::Json &filters, const NameFn &name,
                                  bool *complete);
FocusMore workFocusMoreMethod(const std::string &column);

// The inverse of performerFocusCriteria / workFocusCriteria for a browser bookmark's Focus (PerformerFocus / WorkFocus
// .restore_from_bookmark: Library::DeserializePerformerQuery / DeserializeWorkQuery): {focus, modes, filter, favorites} for
// page "artists", "composers" or "works", chip texts as the panel shows them.
loom::base::Json browserFocusFromCriteria(const std::string &page, const Value &criteria, const ObjectGraph &g, const NameFn &name,
                                          bool *complete);

// The object oids a filter list points at (performers, tags, storage locations): keep them alive while applied.
std::vector<uint64_t> browserFocusFilterOids(const loom::base::Json &filters);

} // namespace loom::intern2
