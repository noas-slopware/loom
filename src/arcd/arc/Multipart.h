// Incremental parser for the Core's streamed multipart pages (docs/arc-protocol.md 3.4 and 11.3):
//
//   --<b>\r\n<headers>\r\n\r\n<body>\r\n--<b>\r\n<headers>...\r\n--<b>--
//
// The Core sends the closing boundary and then nothing at all (no chunk terminator, no close), so
// the caller must stop reading as soon as done() turns true.
#pragma once

#include "base/Bytes.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace arc {

struct MultipartPart {
    std::map<std::string, std::string> headers;   // lower-case names
    loom::base::Bytes body;
    std::string header(const std::string &lowerName) const
    {
        auto it = headers.find(lowerName);
        return it == headers.end() ? std::string() : it->second;
    }
};

class MultipartParser {
public:
    explicit MultipartParser(std::string boundary);
    // From a Content-Type value ("Multipart/Related; boundary=abc"); "" when there is none.
    static std::string boundaryFrom(std::string_view contentType);

    // Feed bytes; onPart runs for each complete part. Returns false on a framing error.
    bool feed(std::string_view data);
    bool done() const { return m_state == State::Done; }
    bool failed() const { return m_state == State::Failed; }

    std::function<void(MultipartPart &)> onPart;

private:
    enum class State { Start, AfterBoundary, InPart, Done, Failed };
    void emit(std::string_view piece);

    std::string m_boundary;
    std::string m_sep;   // "\r\n--<b>"
    std::string m_buf;
    size_t m_searchFrom = 0;
    State m_state = State::Start;
};

} // namespace arc
