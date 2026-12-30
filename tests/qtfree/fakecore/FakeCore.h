// A fake Roon Core for process tests of loomd (Qt-free, in the test's own event loop). Never a real
// Core: it binds 127.0.0.1 only, and the tests that start a daemon run inside a private network
// namespace (tests/qtfree/netns-run.sh), so the daemon's SOOD multicast / broadcast reaches nothing.
//
//  - SOOD responder (UDP, default :9003): answers a query with service_id, unique_id, name,
//    display_version and http_port.
//  - Broker (TCP, default :9332): the ROON handshake, ConnectRequest, GETSVC(root) answered after the
//    initial push (typedefs, objects, FLUSH), PINGs, then CALLs dispatched by their DEFMETHOD signature
//    to handlers that push objects / events and answer. Unhandled calls answer "NotFound".
//  - Plain HTTP (TCP, default :9330): the GET, POST and PUT handlers below, else 404.
//
// The graph is described with types (full member declarations, as the Core's DEFTYPE carries them) and
// objects (short member name -> value); values are encoded by the member's PropType like the Core does.
#pragma once

#include "roon2/intern/Frame.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/Value.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Socket.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::fake {

using loom::base::Bytes;
using loom::base::Json;
using loom::intern2::PropType;
using loom::intern2::Value;

class FakeCore {
public:
    struct Options {
        std::string coreId = "01234567-89ab-cdef-0123-456789abcdef";
        std::string name = "Fake Core";
        std::string version = "2.75 (build 1726) earlyaccess";
        std::string host = "127.0.0.1";
        uint16_t soodPort = 9003, brokerPort = 9332, httpPort = 9330;
        uint64_t rootOid = 3;
    };
    explicit FakeCore(Options o);
    FakeCore() : FakeCore(Options{}) {}
    ~FakeCore();
    FakeCore(const FakeCore &) = delete;
    FakeCore &operator=(const FakeCore &) = delete;

    // Bind the three listeners. False (with error()) when a port is taken.
    bool start();
    const std::string &error() const { return m_error; }
    const Options &options() const { return m_opt; }

    // ---- the graph ------------------------------------------------------------------------------
    // A type: name "Sooloos.Broker.Api.Zone", members {"string Sooloos.Broker.Api.Zone::DisplayName", String}.
    // Returns its id (types are sent in definition order, before any object).
    int type(const std::string &name, const std::vector<std::pair<std::string, PropType>> &members);
    // A shorthand: members given as {shortName, PropType}; full names become "<T> <name>::<short>".
    int simpleType(const std::string &name, const std::vector<std::pair<std::string, PropType>> &members);
    // A DataList<T> type ("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.Zone>").
    int dataListType(const std::string &elementType);
    // PUSHOBJ frames: fields by short member name (refs as intern2::ObjRef); collections as items.
    Bytes pushObject(uint64_t oid, const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const;
    Bytes pushList(uint64_t oid, const std::string &typeName, const std::vector<uint64_t> &refs) const;
    // UPDATEOBJ (a whole object again, sparse like the Core).
    Bytes updateObject(uint64_t oid, const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const;
    // DEFEVENT (once per name) + EVENT on oid with raw argument bytes.
    Bytes event(uint64_t oid, const std::string &eventName, const Bytes &args);
    static Bytes flush();
    // Objects of the initial push (sent after the typedefs, before the FLUSH and the GETSVC answer).
    void initial(Bytes frames) { m_initial += frames; }

    // ---- calls ----------------------------------------------------------------------------------
    struct Call {
        std::string signature;   // "Sooloos.Broker.Api.Library::VirtualAlbumQuery(...)"
        uint64_t oid = 0;        // the object called
        Bytes args;              // argument bytes after (oid, methodId)
        bool wantsReply = false;
    };
    struct Reply {
        std::string status;      // "" = success (null status), "Success", or an error ("NotFound")
        Bytes payload;           // after the status
        Bytes before;            // frames pushed before the response (objects, events, FLUSH)
        Bytes after;             // frames pushed after it
    };
    using Handler = std::function<Reply(const Call &)>;
    // The first handler whose key is a substring of the signature answers ("Library::VirtualAlbumQuery(").
    void on(const std::string &signaturePart, Handler h) { m_handlers.emplace_back(signaturePart, std::move(h)); }
    // The same, before the ones already there (a test that answers something of the scenario's itself).
    void onFirst(const std::string &signaturePart, Handler h) { m_handlers.insert(m_handlers.begin(), {signaturePart, std::move(h)}); }
    // Every call the client made, in order (signatures), for assertions.
    const std::vector<Call> &calls() const { return m_calls; }
    // The struct types the client defined (DEFTYPE), in order: their ids are the order of first use.
    const std::vector<std::string> &clientTypes() const { return m_clientTypes; }
    // Send frames to the connected broker client now.
    void send(const Bytes &frames);
    bool brokerConnected() const { return m_broker >= 0 && m_brokerReady; }
    // Hang up on the broker client (the Core went away); the next connection starts over.
    void dropBroker();

    // SOOD answers only while this is on (a test turns it on once its IPC client is in, so it sees
    // everything the daemon does from the first discovery on).
    bool soodAnswers = true;

    // An album's other versions come after the album, as from a Core that has yet to look them up: with the answer to
    // GetWorkCounts, or by themselves for a disc's album.
    bool versionsLate = false;
    // More fields of the album the scenario's GetAlbum answers with, for a test that needs them.
    std::vector<std::pair<std::string, Value>> albumExtra;

    // ---- agent H (parity round 2): the connect answer, RemoteImport's uploads, SENDMSG bodies ------------------
    // Frames to answer the ConnectRequest with (rid given), instead of the empty answer; with answerGetSvc false the
    // root service never comes (a Core refusing our version).
    std::function<Bytes(uint32_t rid)> onConnectRequest;
    bool answerGetSvc = true;
    std::vector<Bytes> messages;   // every SENDMSG body
    struct Upload {
        std::string target;   // "/import/upload?transaction_id=...&extension=.flac&..."
        Bytes body;
    };
    std::vector<Upload> uploads;
    std::function<std::string(const Upload &)> onUpload;   // the answer body (a Sooid in hex); default: a fresh one
    // Plain HTTP GETs on the HTTP port: the body, nullopt = 404.
    std::function<std::optional<Bytes>(const std::string &target)> onHttpGet;
    // ---- agent I (parity round 3): extra response headers for those GETs ("Original-Size: 40x40\r\n"), and plain
    // HTTP POSTs (Roon's internet discovery, pointed here by LOOM_DISCOVERY_URL): the body, nullopt = 404; every POST kept.
    std::function<std::string(const std::string &target)> httpGetHeaders;
    std::function<std::optional<Bytes>(const std::string &target, const Bytes &body)> onHttpPost;
    std::vector<std::pair<std::string, Bytes>> posts;
    // SOOD queries for another service (a `service_id` or `who_has_service_id` property): the replies to send.
    std::function<std::vector<std::vector<std::pair<std::string, std::string>>>(const Json &query)> onOtherSood;

    // ---- the extension API --------------------------------------------------------------------------

private:
    struct HttpClient;
    void onSood(const Bytes &data, const std::string &sender, uint16_t port);
    void onBrokerAccept();
    void onBrokerData();
    void onBrokerFrame(const loom::intern2::Frame &f);
    void onHttpAccept();
    void onHttpData(HttpClient &c);
    const loom::intern2::TypeDef *typeByName(const std::string &name) const;
    Bytes encodeFields(const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const;

    Options m_opt;
    std::string m_error;
    int m_sood = -1;   // UDP on host:soodPort (loopback only)
    std::unique_ptr<loom::base::IoWatch> m_soodWatch;
    int m_brokerListen = -1, m_httpListen = -1;
    std::unique_ptr<loom::base::IoWatch> m_brokerListenWatch, m_httpListenWatch;
    // broker client
    int m_broker = -1;
    std::unique_ptr<loom::base::IoWatch> m_brokerWatch;
    int m_handshakeStep = 0;
    std::string m_in;
    loom::intern2::FrameParser m_parser;
    bool m_brokerReady = false;
    std::map<int, std::string> m_methods;   // method id -> signature
    std::vector<Call> m_calls;
    std::vector<std::string> m_clientTypes;
    std::vector<std::pair<std::string, Handler>> m_handlers;
    // graph
    std::vector<loom::intern2::TypeDef> m_types;
    std::map<std::string, int> m_eventIds;
    Bytes m_typeFrames, m_initial;
    // MOO clients
    std::vector<std::unique_ptr<HttpClient>> m_http;
    loom::base::Lifetime m_life;
};

// 16 bytes from a hex string (sooids, guids in fixtures).
Bytes hexBytes(const std::string &hex);

} // namespace loom::fake
