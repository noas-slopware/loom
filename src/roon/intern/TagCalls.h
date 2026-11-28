// Tag calls, encoded as the official client sends them (client Roon.Client.Models
// TagBrowser.cs / TagFocus.cs, ExplicitTagItemBrowser.cs / TagItemFocus.cs,
// RootBase.method_create_tag, brooexposure_BROKERLibrary.method_get_tag,
// brooexposure_BROKERZone.method_play_tags). Pure builders, so tst_tags checks the
// bytes LiveSource sends; the read-only ones were also answered by her Core.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace loom::intern {

class Remoting;

struct TagCall {
    QString service;         // interface for methodSignature(): "Library", "ExplicitTag", "Transport"
    QString method;
    QStringList paramTypes;  // short names, methodSignature() expands them
    QByteArray args;
};

// Library::TagQuery(Sooid, TagQueryCriteria, ResultCallback<Query<Tag>>) with
// TagQueryCriteria{UiLanguage, Ordering{Ordering, Direction}, TextFilter (if any),
// RequireProfiles [profile], IncludeTagsWithNoProfile}. ordering: TagOrdering (0 Name,
// 1 CreatedTime, 2 ModifiedTime); direction: OrderingDirection (1 up, 2 down).
TagCall tagQueryCall(Remoting &remoting, const QByteArray &profileId, int ordering, int direction,
                     const QByteArray &shownProfile, bool shared, const QString &filter);
// Library::GetTag(Profile, Sooid, ResultCallback<Tag>)
TagCall getTagCall(quint64 profileOid, const QByteArray &tagId);
// ExplicitTag::GetItems(TagItemQueryCriteria, ResultCallback<Query<TagItem>>) with
// {UiLanguage, LanguagePreferences, Ordering{Ordering Type, Direction up}, TextFilter (if any)}.
TagCall tagItemsCall(Remoting &remoting, const QStringList &languages, const QString &filter);
// Library::CreateTag(CreateTagParameters{Name, Profile}, ResultCallback<CreateTagResult>)
// (AllowDuplicateName stays false, the client's value).
TagCall createTagCall(Remoting &remoting, quint64 profileOid, const QString &name);
// Transport::PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with
// SwimParameters{BrokerId, Tags [tag], LimitToSeed, LimitToLibrary, PreplayTrackFromSeed,
// IncludeHidden}; how: "now" (the tag's music), "shuffle" (library only), "radio" (Roon Radio
// seeded by it). Priority is the client's SwimPriority.Now (0, the default).
TagCall playTagCall(Remoting &remoting, quint64 zoneOid, const QByteArray &profileId, const QByteArray &brokerId,
                    quint64 tagOid, const QString &how, bool includeHidden);
// Library::EditTag(TagBase, EditTagParameters, ResultCallback<EditTagResult>) — rename or change owner/shared.
TagCall renameTagCall(Remoting &remoting, quint64 tagOid, const QString &newName);
TagCall setTagOwnerCall(Remoting &remoting, quint64 tagOid, quint64 profileOid);   // 0 = Shared (ClearProfile)
// Library::DeleteTag(TagBase, ResultCallback).
TagCall deleteTagCall(quint64 tagOid);

} // namespace loom::intern
