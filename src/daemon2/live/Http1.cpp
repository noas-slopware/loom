#include "Http1.h"

#include <algorithm>
#include <charconv>
#include <format>

namespace loom::daemon2::net {

namespace {

std::string lower(std::string s)
{
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

} // namespace

std::optional<Url> parseUrl(const std::string &url)
{
    Url u;
    size_t at;
    if (url.starts_with("http://")) {
        at = 7;
    } else if (url.starts_with("https://")) {
        u.tls = true;
        at = 8;
    } else {
        return std::nullopt;
    }
    const size_t slash = url.find('/', at);
    u.hostHeader = url.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
    u.target = slash == std::string::npos ? "/" : url.substr(slash);
    const std::string &hp = u.hostHeader;
    if (hp.starts_with('[')) {   // [v6]:port
        const size_t close = hp.find(']');
        if (close == std::string::npos)
            return std::nullopt;
        u.host = hp.substr(1, close - 1);
        u.port = close + 1 < hp.size() && hp[close + 1] == ':' ? hp.substr(close + 2) : std::string();
    } else {
        const size_t colon = hp.rfind(':');
        u.host = colon == std::string::npos ? hp : hp.substr(0, colon);
        u.port = colon == std::string::npos ? std::string() : hp.substr(colon + 1);
    }
    if (u.port.empty())
        u.port = u.tls ? "443" : "80";
    if (u.host.empty())
        return std::nullopt;
    return u;
}

std::string requestText(const std::string &method, const Url &url, const std::vector<std::pair<std::string, std::string>> &headers,
                        const std::string &body)
{
    std::string req = std::format("{} {} HTTP/1.1\r\nHost: {}\r\nConnection: close\r\n", method, url.target, url.hostHeader);
    for (const auto &[k, v] : headers)
        req += k + ": " + v + "\r\n";
    if (!body.empty() || method == "POST" || method == "PUT")
        req += std::format("Content-Length: {}\r\n", body.size());
    req += "\r\n";
    req += body;
    return req;
}

bool ResponseReader::add(std::string_view data)
{
    if (m_at == At::Length || m_at == At::UntilClose) {   // most of an answer: straight into the body
        const size_t n = m_at == At::Length ? std::min(m_missing, data.size()) : data.size();
        m_response.body.append(data.substr(0, n));
        if (m_at == At::Length && (m_missing -= n) == 0)
            m_at = At::Done;
    } else if (m_at != At::Done && m_at != At::Bad) {
        const size_t before = m_in.size();
        m_in.append(data);
        if (m_at == At::Head) {
            const size_t end = m_in.find("\r\n\r\n", before < 3 ? 0 : before - 3);
            if (end == std::string::npos)
                return false;
            headDone(end);
        }
        step();
    }
    return m_at == At::Done || m_at == At::Bad;
}

void ResponseReader::headDone(size_t end)
{
    const std::string head = m_in.substr(0, end + 2);   // every line with its CRLF
    m_in.erase(0, end + 4);
    const size_t space = head.find(' ');
    const size_t first = head.find("\r\n");
    if (!head.starts_with("HTTP/") || space > first) {
        m_at = At::Bad;
        return;
    }
    m_response.status = std::atoi(head.c_str() + space + 1);
    for (size_t line = first + 2; line < head.size();) {
        const size_t eol = head.find("\r\n", line);
        const std::string_view h = std::string_view(head).substr(line, eol - line);
        if (const size_t colon = h.find(':'); colon != std::string_view::npos) {
            std::string_view v = h.substr(colon + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
                v.remove_prefix(1);
            m_response.headers[lower(std::string(h.substr(0, colon)))] = std::string(v);
        }
        line = eol + 2;
    }
    const auto te = m_response.headers.find("transfer-encoding");
    const auto cl = m_response.headers.find("content-length");
    if (m_head || m_response.status == 204 || m_response.status == 304) {
        m_at = At::Done;
    } else if (te != m_response.headers.end() && lower(te->second).find("chunked") != std::string::npos) {
        m_at = At::ChunkSize;
    } else if (cl != m_response.headers.end()) {
        const std::string &v = cl->second;
        const auto r = std::from_chars(v.data(), v.data() + v.size(), m_missing);
        m_at = r.ec != std::errc() ? At::Bad : m_missing ? At::Length : At::Done;
    } else {
        m_at = At::UntilClose;
    }
    if (m_at == At::Length || m_at == At::UntilClose)
        add(std::exchange(m_in, {}));
}

// The chunks that are in m_in.
void ResponseReader::step()
{
    size_t at = 0;
    while (m_at == At::ChunkSize || m_at == At::ChunkData) {
        if (m_at == At::ChunkData) {
            const size_t n = std::min(m_missing, m_in.size() - at);
            m_response.body.append(m_in, at, n);
            at += n;
            m_missing -= n;
            if (m_missing || m_in.size() - at < 2)
                break;
            at += 2;   // its CRLF
            m_at = At::ChunkSize;
        }
        const size_t eol = m_in.find("\r\n", at);
        if (eol == std::string::npos)
            break;
        const auto r = std::from_chars(m_in.data() + at, m_in.data() + eol, m_missing, 16);
        m_at = r.ec != std::errc() ? At::Bad : m_missing ? At::ChunkData : At::Done;
        at = eol + 2;
    }
    m_in.erase(0, at);
}

std::optional<HttpResponse> ResponseReader::take()
{
    if (m_at != At::Done && m_at != At::UntilClose)
        return std::nullopt;
    return std::move(m_response);
}

} // namespace loom::daemon2::net
