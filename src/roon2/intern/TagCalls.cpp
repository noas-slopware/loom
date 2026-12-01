#include "TagCalls.h"

#include "Args.h"
#include "Wire.h"

#include "base/Strings.h"

namespace loom::intern2 {

using loom::base::trimmed;

namespace {
// IList<T> as a struct member (propType 23): integer(bodyLen) + flexInt(n) + elements.
Bytes listMember(int n, const Bytes &elements)
{
    BinaryWriter inner;
    inner.flexInt(n).raw(elements);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}
} // namespace

TagCall tagQueryCall(Remoting &remoting, const Bytes &profileId, int ordering, int direction, const Bytes &shownProfile,
                     bool shared, const std::string &filter)
{
    const Bytes order = buildStruct(remoting, "Sooloos.Broker.Api.TagQueryOrdering", {{"Ordering", ordering}, {"Direction", direction}});
    Fields c{{"UiLanguage", "en"}, {"Ordering", order}};
    if (!trimmed(filter).empty())
        c.push_back({"TextFilter", trimmed(filter)});
    c.push_back({"RequireProfiles", listMember(1, BinaryWriter().sooid(shownProfile).data())});
    c.push_back({"IncludeTagsWithNoProfile", shared});
    return {"Library", "TagQuery", {"Sooid", "TagQueryCriteria", "ResultCallback<Query<Tag>>"},
            Args().sooid(profileId).data() + buildStruct(remoting, "Sooloos.Broker.Api.TagQueryCriteria", c)};
}

TagCall getTagCall(uint64_t profileOid, const Bytes &tagId)
{
    return {"Library", "GetTag", {"Profile", "Sooid", "ResultCallback<Tag>"}, Args().ref(profileOid).sooid(tagId).data()};
}

TagCall tagItemsCall(Remoting &remoting, const std::vector<std::string> &languages, const std::string &filter)
{
    BinaryWriter langs;
    for (const std::string &l : languages)
        langs.string(l);
    const Bytes order = buildStruct(remoting, "Sooloos.Broker.Api.TagItemQueryOrdering", {{"Ordering", 0}, {"Direction", 1}});
    Fields c{{"UiLanguage", "en"}, {"LanguagePreferences", listMember(int(languages.size()), langs.data())}, {"Ordering", order}};
    if (!trimmed(filter).empty())
        c.push_back({"TextFilter", trimmed(filter)});
    return {"ExplicitTag", "GetItems", {"TagItemQueryCriteria", "ResultCallback<Query<TagItem>>"},
            buildStruct(remoting, "Sooloos.Broker.Api.TagItemQueryCriteria", c)};
}

TagCall createTagCall(Remoting &remoting, uint64_t profileOid, const std::string &name)
{
    return {"Library", "CreateTag", {"CreateTagParameters", "ResultCallback<CreateTagResult>"},
            buildStruct(remoting, "Sooloos.Broker.Api.CreateTagParameters", {{"Name", name}, {"Profile", profileOid}})};
}

TagCall playTagCall(Remoting &remoting, uint64_t zoneOid, const Bytes &profileId, const Bytes &brokerId, uint64_t tagOid,
                    const std::string &how, bool includeHidden)
{
    Fields p;
    if (brokerId.size() == 16)
        p.push_back({"BrokerId", brokerId});
    p.push_back({"Tags", listMember(1, BinaryWriter().flexLong(tagOid).data())});
    p.push_back({"LimitToSeed", how != "radio"});
    p.push_back({"LimitToLibrary", how == "shuffle"});
    p.push_back({"PreplayTrackFromSeed", true});
    p.push_back({"IncludeHidden", includeHidden});
    return {"Transport", "PlaySwim", {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
            Args().ref(zoneOid).sooid(profileId).data() + buildStruct(remoting, "Sooloos.Broker.Api.SwimParameters", p)};
}

TagCall renameTagCall(Remoting &remoting, uint64_t tagOid, const std::string &newName)
{
    return {"Library", "EditTag", {"TagBase", "EditTagParameters", "ResultCallback<EditTagResult>"},
            Args().ref(tagOid).data()
                + buildStruct(remoting, "Sooloos.Broker.Api.EditTagParameters", {{"Name", newName}, {"AllowDuplicateName", false}})};
}

TagCall setTagOwnerCall(Remoting &remoting, uint64_t tagOid, uint64_t profileOid)
{
    Fields fields;
    if (profileOid)
        fields.push_back({"Profile", profileOid});
    else
        fields.push_back({"ClearProfile", true});
    return {"Library", "EditTag", {"TagBase", "EditTagParameters", "ResultCallback<EditTagResult>"},
            Args().ref(tagOid).data() + buildStruct(remoting, "Sooloos.Broker.Api.EditTagParameters", fields)};
}

TagCall deleteTagCall(uint64_t tagOid)
{
    return {"Library", "DeleteTag", {"TagBase", "ResultCallback"}, Args().ref(tagOid).data()};
}

} // namespace loom::intern2
