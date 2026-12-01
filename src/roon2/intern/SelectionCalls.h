// Calls behind Roon's selection bar (docs/ipc-protocol.md "Selection bar"): the multi-item forms of the item menu's
// actions, Merge, the selection's play button and the multi editor's reads. Pure builders like Calls.h / GapCalls.h;
// every signature is the client's TypeDirectory.cs string (Roon.Broker.Api.Remote), batch sizes are the client's
// (Roon.Client.BrooModels brooexposure_BROKERLibrary.method_*: albums and performers 10, works 50, tracks 100).
#pragma once

#include "Calls.h"

#include <string>
#include <vector>

namespace loom::intern2::calls {

// The client's batch size for one Library call on a list of `kind` (album artist composer: 10, work: 50, track: 100).
size_t selectionBatch(const std::string &kind);

// Library::SetListenLaterState(Sooid, IEnumerable<base>, ListenLaterState, ResultCallback); base TrackBase / AlbumBase /
// PerformerBase; state 1 = Pending (add), 0 = None (remove).
Call setListenLaterList(const Bytes &profile, const std::string &baseType, const Oids &items, int state);

// Library::AddToLibrary(Profile, IEnumerable<base>) (no callback): RootBase.method_add_many_to_library.
Call addToLibraryList(uint64_t profileObject, const std::string &baseType, const Oids &items);

// Merge (Roon's dialog_merge_performers / dialog_merge_works -> Library.method_merge_performers / merge_works):
// Library::EditPerformerMappings(PerformerMappingEdit{AddMappings: [PerformerMapping{SourcePerformer, TargetPerformer}]})
// and Library::EditWorkMappings(WorkMappingEdit{AddMappings: [WorkMapping{SourceWork, TargetWork}]}), one mapping per
// selected object that isn't the primary, duplicates dropped.
Call mergePerformers(Remoting &rem, const Oids &items, uint64_t primary);
Call mergeWorks(Remoting &rem, const Oids &items, uint64_t primary);

// Library::GetPerformerLites(IEnumerable<PerformerBase>, ResultCallback<IList<PerformerLite>>) and
// Library::GetWorkLites(IEnumerable<WorkBase>, ResultCallback<IList<WorkLite>>): what merge_click asks for a browser
// selection before the dialog opens.
Call getPerformerLites(const Oids &performers);
Call getWorkLites(const Oids &works);

// Library::DeleteTags(IList<TagBase>, ResultCallback) (confirm_and_delete_tags -> Library.method_delete_tags).
Call deleteTags(const Oids &tags);

// The multi editor's reads: Library::GetTrackEditInfo(IEnumerable<TrackBase>, ResultCallback<IList<TrackEditInfo>>);
// albums Library::GetMultiAlbumEditInfo(AlbumEditInfoParameters{Albums, LanguagePreferences}, ...) when the Core has
// SupportsGetAlbumEditInfoV2, else Library::GetAlbumEditInfo(IEnumerable<AlbumBase>, ResultCallback<IList<AlbumEditInfo>>)
// (MultiAlbumEdit.method_load).
Call getTrackEditInfoList(const Oids &tracks);
Call getAlbumEditInfoList(const Oids &albums);
Call getMultiAlbumEditInfo(Remoting &rem, const Oids &albums, const std::vector<std::string> &languages);

} // namespace loom::intern2::calls
