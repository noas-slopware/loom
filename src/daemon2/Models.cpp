#include "Models.h"

namespace loom::daemon2 {

Model::Model(std::vector<std::string> roles)
    : m_roles(std::move(roles))
{
}

Model::~Model()
{
    destroyed.emit();
}

// ---- RowModel ------------------------------------------------------------------------------------

RowModel::RowModel(std::vector<std::string> roles)
    : Model(std::move(roles))
{
}

Json RowModel::get(int row) const
{
    if (row < 0 || row >= int(m_rows.size()))
        return Json::object();
    Json &r = m_rows[size_t(row)];
    if (r.is_null()) {
        Json made = m_make ? m_make(size_t(row)) : Json();
        if (!made.is_object() || made.empty())
            return Json::object();
        r = std::move(made);
    }
    return r;
}

void RowModel::setLoading(bool on)
{
    const bool was = loading();
    m_loading = on;
    if (!on)
        m_filled = true;
    if (loading() != was)
        loadingChanged.emit();
}

void RowModel::setTotal(int total)
{
    if (m_total == total)
        return;
    m_total = total;
    totalChanged.emit();
}

const std::vector<Json> &RowModel::rows() const
{
    if (m_make)
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].is_null())
                get(int(i));
    return m_rows;
}

void RowModel::filled()
{
    if (m_filled)
        return;
    m_filled = true;
    loadingChanged.emit();
}

void RowModel::setRows(Json rows)
{
    std::vector<Json> next;
    if (rows.is_array())
        next = std::move(rows.get_ref<Json::array_t &>());
    for (Json &v : next)
        if (!v.is_object())
            v = Json::object();   // QVariant::toMap()
    auto ident = [](const Json &m) -> const Json & {
        if (const auto it = m.find("id"); it != m.end())
            return *it;
        if (const auto it = m.find("key"); it != m.end())
            return *it;
        return m;
    };
    const size_t oldN = m_rows.size(), newN = next.size();
    size_t pre = 0;
    while (pre < oldN && pre < newN && ident(m_rows[pre]) == ident(next[pre]))
        ++pre;
    size_t suf = 0;
    while (suf < oldN - pre && suf < newN - pre && ident(m_rows[oldN - 1 - suf]) == ident(next[newN - 1 - suf]))
        ++suf;
    const size_t midEnd = newN - suf;
    std::vector<Json> inserted(std::make_move_iterator(next.begin() + long(pre)), std::make_move_iterator(next.begin() + long(midEnd)));
    std::vector<std::pair<size_t, Json>> changed;
    for (size_t i = 0; i < newN; ++i)
        if ((i < pre && m_rows[i] != next[i]) || (i >= midEnd && m_rows[oldN - newN + i] != next[i]))
            changed.emplace_back(i, std::move(next[i]));
    update(pre, oldN - pre - suf, std::move(inserted), std::move(changed));
}

void RowModel::update(size_t at, size_t removed, std::vector<Json> inserted, std::vector<std::pair<size_t, Json>> changed)
{
    filled();
    const size_t oldN = m_rows.size();
    bool any = removed > 0 || !inserted.empty();
    if (removed > 0) {
        m_rows.erase(m_rows.begin() + long(at), m_rows.begin() + long(at + removed));
        rowsRemoved.emit();
    }
    if (!inserted.empty()) {
        m_rows.insert(m_rows.begin() + long(at), std::make_move_iterator(inserted.begin()), std::make_move_iterator(inserted.end()));
        rowsInserted.emit();
    }
    for (auto &[i, row] : changed) {
        if (row.is_null()) {
            if (m_rows[i].is_null())
                continue;
            if (m_make)
                row = m_make(i);
            if (!row.is_object() || row.empty())
                row = Json();   // not now: the next get() asks again
        }
        if (m_rows[i] == row)
            continue;
        m_rows[i] = std::move(row);
        any = true;
        dataChanged.emit(int(i), int(i));
    }
    if (!any)
        return;
    if (oldN != m_rows.size())
        countChanged.emit();
    totalChanged.emit();
}

// ---- ModelStore ----------------------------------------------------------------------------------

namespace {

const std::vector<std::string> kAlbumRoles = {"key", "title", "artist", "format", "image", "subtitle", "badge"};
const std::vector<std::string> kPlaylistRoles = {"key", "oid", "title", "subtitle", "smart", "image", "tracks", "length",
                                                 "deletable", "editable", "folderId", "owner", "images", "collage", "shared", "service"};

const std::vector<std::string> &fixedRoles(const std::string &id)
{
    static const std::map<std::string, std::vector<std::string>> roles = {
        {"queue", {"id", "title", "artist", "album", "image", "length", "played", "current", "fromRadio", "trackOid", "addedBy", "kind",
                   "thumbsUp", "viewParts", "partCount", "secondsPlayed", "playedPercent", "lastPlayed", "playedBy", "available", "corrupt",
                   "favorite", "hasLyrics", "artists", "currentPart", "banned"}},
        {"albums", kAlbumRoles},
        {"artists", {"key", "name", "image", "subtitle"}},
        {"recent", kAlbumRoles},
        {"dailyPicks", {"key", "reason", "title", "images"}},
        {"playlists", kPlaylistRoles},
        {"railPlaylists", kPlaylistRoles},
    };
    return roles.at(id);
}

} // namespace

const std::vector<std::string> &ModelStore::fixedIds()
{
    static const std::vector<std::string> ids = {"queue", "albums", "artists", "recent", "dailyPicks", "playlists", "railPlaylists"};
    return ids;
}

ModelStore::ModelStore(Fixed fixed)
{
    if (fixed == Fixed::None)
        return;
    for (const std::string &id : fixedIds())
        m_models[id] = ownRows(id, fixedRoles(id));
}

ModelStore::~ModelStore()
{
    m_life.reset();
    for (auto &[id, m] : m_models) {
        const auto c = m_destroyConn.find(id);
        if (c != m_destroyConn.end() && m)
            m->destroyed.disconnect(c->second);
    }
}

RowModel *ModelStore::ownRows(const std::string &id, const std::vector<std::string> &roles)
{
    auto &slot = m_owned[id];
    if (!slot)
        slot = std::make_unique<RowModel>(roles);
    return slot.get();
}

Model *ModelStore::model(const std::string &id) const
{
    const auto it = m_models.find(id);
    return it == m_models.end() ? nullptr : it->second;
}

std::vector<std::pair<std::string, Model *>> ModelStore::all() const
{
    return {m_models.begin(), m_models.end()};
}

RowModel *ModelStore::rows(const std::string &id) const
{
    const auto it = m_owned.find(id);
    return it == m_owned.end() ? nullptr : it->second.get();
}

RowModel *ModelStore::rows(const std::string &id, const std::vector<std::string> &roles)
{
    if (RowModel *m = rows(id))
        return m;
    RowModel *m = ownRows(id, roles);
    m_models[id] = m;
    modelSet.emit(id, m);
    return m;
}

void ModelStore::setModel(const std::string &id, Model *m)
{
    if (!m) {
        const auto own = m_owned.find(id);
        m = own == m_owned.end() ? nullptr : own->second.get();
    }
    Model *old = model(id);
    if (old == m)
        return;
    if (const auto c = m_destroyConn.find(id); c != m_destroyConn.end()) {
        if (old)
            old->destroyed.disconnect(c->second);
        m_destroyConn.erase(c);
    }
    if (!m) {
        m_models.erase(id);
        return;
    }
    m_models[id] = m;

    const bool owned = m_owned.contains(id) && m_owned[id].get() == m;
    if (!owned)
        m_destroyConn[id] = m->destroyed.connect(m_life, [this, id, m] {
            if (model(id) == m) {
                m_destroyConn.erase(id);
                // A fixed id falls back to the store's own rows; anything else just leaves.
                const auto own = m_owned.find(id);
                if (own != m_owned.end()) {
                    m_models[id] = own->second.get();
                    modelSet.emit(id, own->second.get());
                } else {
                    m_models.erase(id);
                }
            }
        });
    modelSet.emit(id, m);
}

RowModel *ModelStore::listModel(const std::string &name)
{
    const std::string id = "list:" + name;
    if (RowModel *m = rows(id))
        return m;
    RowModel *m = ownRows(id, {"key", "oid", "kind", "title", "subtitle", "detail", "image", "trailing", "albumKey", "trackKey",
                               "section", "played", "artistKey", "artists"});
    m_models[id] = m;
    modelSet.emit(id, m);
    return m;
}

RowModel *ModelStore::shelfModel(const std::string &key)
{
    const std::string id = "shelf:" + key;
    if (RowModel *m = rows(id))
        return m;
    RowModel *m = ownRows(id, {"key", "oid", "kind", "title", "artist", "image", "format", "subtitle", "name", "path", "date",
                               "explicit", "tidal", "inLibrary", "length", "album", "albumKey", "artistKey", "compilation"});
    m_models[id] = m;
    modelSet.emit(id, m);
    return m;
}

} // namespace loom::daemon2
