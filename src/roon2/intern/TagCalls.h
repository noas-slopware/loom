// Tag calls, encoded as the official client sends them (client Roon.Client.Models
// TagBrowser.cs / TagFocus.cs, ExplicitTagItemBrowser.cs / TagItemFocus.cs,
// RootBase.method_create_tag, brooexposure_BROKERLibrary.method_get_tag,
// brooexposure_BROKERZone.method_play_tags). Pure builders, so tst_tags checks the
// bytes LiveSource sends; the read-only ones were also answered by her Core.
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace loom::intern2 {

using loom::base::Bytes;
class Remoting;

struct TagCall {
    std::string service;                  // interface for methodSignature(): "Library", "ExplicitTag", "Transport"
    std::string method;
    std::vector<std::string> paramTypes;  // short names, methodSignature() expands them
    Bytes args;
};

// Library::TagQuery(Sooid, TagQueryCriteria, ResultCallback<Query<Tag>>) with
// TagQueryCriteria{UiLanguage, Ordering{Ordering, Direction}, TextFilter (if any),
// RequireProfiles [profile], IncludeTagsWithNoProfile}. ordering: TagOrdering (0 Name,
// 1 CreatedTime, 2 ModifiedTime); direction: OrderingDirection (1 up, 2 down).
TagCall tagQueryCall(Remoting &remoting, const Bytes &profileId, int ordering, int direction, const Bytes &shownProfile,
                     bool shared, const std::string &filter);
// Library::GetTag(Profile, Sooid, ResultCallback<Tag>)
TagCall getTagCall(uint64_t profileOid, const Bytes &tagId);
// ExplicitTag::GetItems(TagItemQueryCriteria, ResultCallback<Query<TagItem>>) with
// {UiLanguage, LanguagePreferences, Ordering{Ordering Type, Direction up}, TextFilter (if any)}.
TagCall tagItemsCall(Remoting &remoting, const std::vector<std::string> &languages, const std::string &filter);
// Library::CreateTag(CreateTagParameters{Name, Profile}, ResultCallback<CreateTagResult>)
// (AllowDuplicateName stays false, the client's value).
TagCall createTagCall(Remoting &remoting, uint64_t profileOid, const std::string &name);
// Transport::PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with
// SwimParameters{BrokerId, Tags [tag], LimitToSeed, LimitToLibrary, PreplayTrackFromSeed,
// IncludeHidden}; how: "now" (the tag's music), "shuffle" (library only), "radio" (Roon Radio
// seeded by it). Priority is the client's SwimPriority.Now (0, the default).
TagCall playTagCall(Remoting &remoting, uint64_t zoneOid, const Bytes &profileId, const Bytes &brokerId, uint64_t tagOid,
                    const std::string &how, bool includeHidden);
// Library::EditTag(TagBase, EditTagParameters, ResultCallback<EditTagResult>) — rename or change owner/shared.
TagCall renameTagCall(Remoting &remoting, uint64_t tagOid, const std::string &newName);
TagCall setTagOwnerCall(Remoting &remoting, uint64_t tagOid, uint64_t profileOid);   // 0 = Shared (ClearProfile)
// Library::DeleteTag(TagBase, ResultCallback).
TagCall deleteTagCall(uint64_t tagOid);

} // namespace loom::intern2
