// The artwork of `artBase`: a small HTTP server on 127.0.0.1 (docs/arc-ipc.md, "Images"). The frontends load covers over HTTP
// from loomd's Core; ARC's Core has a certificate only arcd checks, so arcd fetches them and hands them out here. A random
// token in the path keeps other programs out.
#pragma once

#include "arc/Images.h"

#include "base/Socket.h"

#include <map>
#include <string>

namespace arc::loomapi {

class ImageServer {
public:
    explicit ImageServer(Images &images);
    ImageServer(const ImageServer &) = delete;
    ImageServer &operator=(const ImageServer &) = delete;

    bool start();
    std::string base() const;   // "http://127.0.0.1:<port>/<token>"
    std::string errorString() const { return m_server.errorString(); }

private:
    struct Client {
        std::unique_ptr<loom::base::TcpConnection> sock;
        std::string in;
        bool busy = false;    // one request at a time, answered in order
    };

    void accept(std::unique_ptr<loom::base::TcpConnection> sock);
    void serve(uint64_t id);
    void answer(uint64_t id, const std::string &target, bool head, bool keepAlive);
    void reply(uint64_t id, int status, const std::string &body, bool head, bool keepAlive);

    Images &m_images;
    loom::base::TcpServer m_server;
    std::string m_token;
    std::map<uint64_t, Client> m_clients;
    uint64_t m_next = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
