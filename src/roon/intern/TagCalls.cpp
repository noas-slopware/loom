#include "TagCalls.h"

#include "Args.h"
#include "Wire.h"

namespace loom::intern {

namespace {
// IList<T> as a struct member (propType 23): integer(bodyLen) + flexInt(n) + elements.
QByteArray listMember(int n, const QByteArray &elements)
{
    BinaryWriter inner;
    inner.flexInt(n).raw(elements);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}
} // namespace

TagCall tagQueryCall(Remoting &remoting, const QByteArray &profileId, int ordering, int direction,
                     const QByteArray &shownProfile, bool shared, const QString &filter)
{
    const QByteArray order = buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.TagQueryOrdering"),
                                         {{QStringLiteral("Ordering"), ordering}, {QStringLiteral("Direction"), direction}});
    QList<std::pair<QString, QVariant>> c{{QStringLiteral("UiLanguage"), QStringLiteral("en")}, {QStringLiteral("Ordering"), order}};
    if (!filter.trimmed().isEmpty())
        c.append({QStringLiteral("TextFilter"), filter.trimmed()});
    c.append({QStringLiteral("RequireProfiles"), listMember(1, BinaryWriter().sooid(shownProfile).data())});
    c.append({QStringLiteral("IncludeTagsWithNoProfile"), shared});
    return {QStringLiteral("Library"), QStringLiteral("TagQuery"),
            {QStringLiteral("Sooid"), QStringLiteral("TagQueryCriteria"), QStringLiteral("ResultCallback<Query<Tag>>")},
            Args().sooid(profileId).data() + buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.TagQueryCriteria"), c)};
}

TagCall getTagCall(quint64 profileOid, const QByteArray &tagId)
{
    return {QStringLiteral("Library"), QStringLiteral("GetTag"),
            {QStringLiteral("Profile"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<Tag>")},
            Args().ref(profileOid).sooid(tagId).data()};
}

TagCall tagItemsCall(Remoting &remoting, const QStringList &languages, const QString &filter)
{
    BinaryWriter langs;
    for (const QString &l : languages)
        langs.string(l);
    const QByteArray order = buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.TagItemQueryOrdering"),
                                         {{QStringLiteral("Ordering"), 0}, {QStringLiteral("Direction"), 1}});
    QList<std::pair<QString, QVariant>> c{{QStringLiteral("UiLanguage"), QStringLiteral("en")},
                                          {QStringLiteral("LanguagePreferences"), listMember(int(languages.size()), langs.data())},
                                          {QStringLiteral("Ordering"), order}};
    if (!filter.trimmed().isEmpty())
        c.append({QStringLiteral("TextFilter"), filter.trimmed()});
    return {QStringLiteral("ExplicitTag"), QStringLiteral("GetItems"),
            {QStringLiteral("TagItemQueryCriteria"), QStringLiteral("ResultCallback<Query<TagItem>>")},
            buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.TagItemQueryCriteria"), c)};
}

TagCall createTagCall(Remoting &remoting, quint64 profileOid, const QString &name)
{
    return {QStringLiteral("Library"), QStringLiteral("CreateTag"),
            {QStringLiteral("CreateTagParameters"), QStringLiteral("ResultCallback<CreateTagResult>")},
            buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.CreateTagParameters"),
                        {{QStringLiteral("Name"), name}, {QStringLiteral("Profile"), profileOid}})};
}

TagCall playTagCall(Remoting &remoting, quint64 zoneOid, const QByteArray &profileId, const QByteArray &brokerId,
                    quint64 tagOid, const QString &how, bool includeHidden)
{
    QList<std::pair<QString, QVariant>> p;
    if (brokerId.size() == 16)
        p.append({QStringLiteral("BrokerId"), brokerId});
    p.append({QStringLiteral("Tags"), listMember(1, BinaryWriter().flexLong(tagOid).data())});
    p.append({QStringLiteral("LimitToSeed"), how != QLatin1String("radio")});
    p.append({QStringLiteral("LimitToLibrary"), how == QLatin1String("shuffle")});
    p.append({QStringLiteral("PreplayTrackFromSeed"), true});
    p.append({QStringLiteral("IncludeHidden"), includeHidden});
    return {QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
            {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")},
            Args().ref(zoneOid).sooid(profileId).data() + buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.SwimParameters"), p)};
}

TagCall renameTagCall(Remoting &remoting, quint64 tagOid, const QString &newName)
{
    return {QStringLiteral("Library"), QStringLiteral("EditTag"),
            {QStringLiteral("TagBase"), QStringLiteral("EditTagParameters"), QStringLiteral("ResultCallback<EditTagResult>")},
            Args().ref(tagOid).data() + buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.EditTagParameters"),
                                                    {{QStringLiteral("Name"), newName}, {QStringLiteral("AllowDuplicateName"), false}})};
}

TagCall setTagOwnerCall(Remoting &remoting, quint64 tagOid, quint64 profileOid)
{
    QList<std::pair<QString, QVariant>> fields;
    if (profileOid)
        fields.append({QStringLiteral("Profile"), QVariant::fromValue(profileOid)});
    else
        fields.append({QStringLiteral("ClearProfile"), true});
    return {QStringLiteral("Library"), QStringLiteral("EditTag"),
            {QStringLiteral("TagBase"), QStringLiteral("EditTagParameters"), QStringLiteral("ResultCallback<EditTagResult>")},
            Args().ref(tagOid).data() + buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.EditTagParameters"), fields)};
}

TagCall deleteTagCall(quint64 tagOid)
{
    return {QStringLiteral("Library"), QStringLiteral("DeleteTag"),
            {QStringLiteral("TagBase"), QStringLiteral("ResultCallback")},
            Args().ref(tagOid).data()};
}

} // namespace loom::intern
