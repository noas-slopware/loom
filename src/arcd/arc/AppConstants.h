// The five ARC app constants (keyId, signKey, entitlementKey, serverKeypairA/B; docs/arc-protocol.md 2 and 14).
//
// Without an explicit `constants=` file arcd takes them from Roon's own public ARC APK: Range requests fetch the ZIP
// end record, the central directory and one lib/<abi>/libapp.so, which is inflated and CRC-checked as it streams in
// and scanned for standalone lowercase hex runs of exactly 32 (keyId candidates) and 64 chars (key candidates).
// Which candidate is which is settled by use, at sign-in (Cloud::grant): the arcv2 grant answers 403 to a wrong
// (signKey, keyId) pair, the entitlement opens only with the entitlementKey, the keypair only with the other two.
//
// Kept in arcd's 0600 state (state.json): the candidates with the APK's ETag and libapp CRC, and once identified the
// constants. When the cloud refuses constants that worked (arcv2 403), the candidates are tried again; when it refuses
// all of them, they are marked and only the APK's end record is read again: a new ETag (a new ARC release) is
// downloaded, the same one leaves the state at `error` until a frontend asks (fetchConstants). Never on a timer.
// Values are never logged.
//
// Prop `constants`: {state, source, received, total, url, error?}. state: none, downloading, candidates (to be
// identified at sign-in), resolving (identifying), ready, cancelled, error.
#pragma once

#include "Config.h"
#include "Store.h"

#include "base/Json.h"
#include "base/Signal.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace arc {

using loom::base::Json;

class AppConstants {
public:
    AppConstants(Config &config, Store &store, ipc::PropStore &props);
    ~AppConstants();

    void start();
    void registerCalls(ipc::Server &server);

    bool ready() const { return m_config.hasConstants(); }
    // Constants known, or candidates to identify by use at sign-in.
    bool canLogin() const { return ready() || hasCandidates(); }
    bool hasCandidates() const;
    std::string error() const { return m_error; }
    const std::string &source() const { return m_source; }

    // Candidates in the order to try (the observed layout first, docs/arc-protocol.md 14.1).
    std::vector<std::string> keyIdCandidates() const;
    std::vector<std::string> keyCandidates() const;

    // Cloud::grant while identifying, and with the answer.
    void setResolving(bool on);
    void resolved(const std::string &keyId, const std::string &signKey, const std::string &entitlementKey,
                  const std::string &pairA, const std::string &pairB);
    // arcv2 answered 403 to constants from the APK: try the candidates (the stored constants stay until others work).
    void rejected();
    // None of the candidates is accepted: they are marked, stored constants come back, and only a new APK (ETag) or
    // fetchConstants tries again.
    void candidatesFailed(const std::string &why);

    // Download the APK's candidates now (a no-op past the end record when its ETag is the cached one).
    void fetch();
    void cancel();

    loom::base::Signal<> changed;

private:
    struct Download;
    void publish();
    void fail(const std::string &error);
    void step(const std::string &what);
    void haveTail(const std::string &tail, long total);
    void haveDirectory(const std::string &cd);
    void haveLocalHeader(const std::string &lh);
    void finishDownload();
    void importFile(const std::string &path, ipc::Reply reply);

    Config &m_config;
    Store &m_store;
    ipc::PropStore &m_props;
    std::string m_state = "none";
    std::string m_source;   // apk, file (imported), config (constants= / $ARC_CONSTANTS)
    std::string m_error;
    std::unique_ptr<Download> m_dl;
    loom::base::Lifetime m_life;
};

} // namespace arc
