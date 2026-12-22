#include "Multipart.h"

#include <algorithm>
#include <cctype>

namespace arc {

MultipartParser::MultipartParser(std::string boundary) : m_boundary(std::move(boundary)), m_sep("\r\n--" + m_boundary) {}

std::string MultipartParser::boundaryFrom(std::string_view ct)
{
    std::string lowerCt(ct);
    std::transform(lowerCt.begin(), lowerCt.end(), lowerCt.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    const size_t p = lowerCt.find("boundary=");
    if (p == std::string::npos)
        return {};
    std::string b(ct.substr(p + 9));
    if (const size_t semi = b.find(';'); semi != std::string::npos)
        b.resize(semi);
    while (!b.empty() && (b.back() == ' ' || b.back() == '\r' || b.back() == '\n'))
        b.pop_back();
    if (b.size() >= 2 && b.front() == '"' && b.back() == '"')
        b = b.substr(1, b.size() - 2);
    return b;
}

bool MultipartParser::feed(std::string_view data)
{
    if (m_state == State::Done)
        return true;
    if (m_state == State::Failed)
        return false;
    m_buf.append(data);
    for (;;) {
        switch (m_state) {
        case State::Start: {
            const std::string open = "--" + m_boundary;
            if (m_buf.size() < open.size())
                return true;
            if (m_buf.compare(0, open.size(), open) != 0) {
                m_state = State::Failed;
                return false;
            }
            m_buf.erase(0, open.size());
            m_state = State::AfterBoundary;
            break;
        }
        case State::AfterBoundary:
            if (m_buf.size() < 2)
                return true;
            if (m_buf.compare(0, 2, "--") == 0) {
                m_state = State::Done;
                m_buf.clear();
                return true;
            }
            m_state = State::InPart;
            m_searchFrom = 0;
            break;
        case State::InPart: {
            const size_t k = m_buf.find(m_sep, m_searchFrom);
            if (k == std::string::npos) {
                m_searchFrom = m_buf.size() >= m_sep.size() ? m_buf.size() - m_sep.size() + 1 : 0;
                return true;
            }
            const std::string piece = m_buf.substr(0, k);
            m_buf.erase(0, k + m_sep.size());
            m_state = State::AfterBoundary;
            emit(piece);
            if (m_state != State::AfterBoundary)
                return m_state != State::Failed;
            break;
        }
        case State::Done:
            return true;
        case State::Failed:
            return false;
        }
    }
}

void MultipartParser::emit(std::string_view piece)
{
    if (piece.starts_with("\r\n"))
        piece.remove_prefix(2);
    MultipartPart part;
    const size_t end = piece.find("\r\n\r\n");
    std::string_view head = end == std::string_view::npos ? piece : piece.substr(0, end);
    if (end != std::string_view::npos)
        part.body = loom::base::Bytes(piece.substr(end + 4));
    while (!head.empty()) {
        const size_t nl = head.find("\r\n");
        std::string_view line = head.substr(0, nl);
        head = nl == std::string_view::npos ? std::string_view() : head.substr(nl + 2);
        const size_t colon = line.find(':');
        if (colon == std::string_view::npos)
            continue;
        std::string k(line.substr(0, colon));
        std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::string_view v = line.substr(colon + 1);
        while (!v.empty() && v.front() == ' ')
            v.remove_prefix(1);
        part.headers[k] = std::string(v);
    }
    if (onPart)
        onPart(part);
}

} // namespace arc
