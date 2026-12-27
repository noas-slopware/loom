#include "Fields.h"

#include <memory>
#include <unordered_map>

namespace loom::intern2 {

namespace {

struct Pool {
    std::vector<std::unique_ptr<const std::string>> texts;
    std::unordered_map<std::string_view, uint32_t> ids;   // the keys look into `texts`
    Pool() { add({}); }
    uint32_t add(std::string_view text)
    {
        const auto id = uint32_t(texts.size());
        texts.push_back(std::make_unique<const std::string>(text));
        ids.emplace(*texts.back(), id);
        return id;
    }
};

Pool &pool()
{
    static Pool *p = new Pool;   // names outlive every object, static ones too
    return *p;
}

} // namespace

Name::Name(std::string_view text)
{
    Pool &p = pool();
    const auto it = p.ids.find(text);
    m_id = it != p.ids.end() ? it->second : p.add(text);
}

const std::string &Name::str() const
{
    return *pool().texts[m_id];
}

Value &FieldMap::operator[](std::string_view name)
{
    if (const Slot *s = slot(name))
        return m_slots[size_t(s - m_slots.data())].value;
    append(Key(name), Value());
    return m_slots.back().value;
}

void FieldMap::take(FieldMap &from)
{
    m_slots = std::vector<Slot>(std::make_move_iterator(from.m_slots.begin()), std::make_move_iterator(from.m_slots.end()));
    from.m_slots.clear();
}

} // namespace loom::intern2
