#include "AccountCalls.h"

#include "Wire.h"

namespace loom::intern2::calls {

namespace {
const std::string kRes = "ResultCallback";
Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args, bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}
} // namespace

Call accountsLoginUrl() { return mk("Accounts", "LoginSSOGenerateUrl", {"ResultCallback<string>"}, {}); }
Call accountsLoginConfirm(const std::string &code) { return mk("Accounts", "LoginSSOConfirm", {"string"}, Args().str(code).data(), false); }
Call accountsLogout() { return mk("Accounts", "Logout", {}, {}, false); }
Call accountsRefreshAccountData() { return mk("Accounts", "RefreshAccountData", {kRes}, {}); }
Call accountsRefreshMachineStatus() { return mk("Accounts", "RefreshMachineStatus", {kRes}, {}); }
Call accountsBumpMachine(const std::string &machineId) { return mk("Accounts", "BumpMachine", {"string", kRes}, Args().str(machineId).data()); }

Call serviceStartOauth(const std::string &service, const std::string &language)
{
    return mk(service, "StartOauth", {"string", "ResultCallback<OauthTransactionFinisher>"}, Args().str(language).data());
}
Call serviceClearLogin(const std::string &service) { return mk(service, "ClearLogin", {}, {}, false); }
Call serviceSetDisabled(const std::string &service, bool disabled) { return mk(service, "SetDisabled", {"bool", kRes}, Args().boolean(disabled).data()); }
Call serviceRetryLogin(const std::string &service) { return mk(service, service == "Qobuz" ? "RetryLogin" : "RetryOauth", {kRes}, {}); }
Call qobuzLogin(const std::string &user, const std::string &password)
{
    return mk("Qobuz", "Login", {"string", "string", kRes}, Args().str(user).str(password).data());
}

Call dropboxAuthenticationUrl() { return mk("Dropbox", "GetAuthenticationUrl", {"ResultCallback<string>"}, {}); }
Call dropboxAuthenticate(const std::string &code) { return mk("Dropbox", "Authenticate", {"string", kRes}, Args().str(code).data()); }
Call dropboxClear() { return mk("Dropbox", "ClearAuthentication", {}, {}, false); }
Call dropboxRetry() { return mk("Dropbox", "RetryAuthentication", {}, {}, false); }

Call profileSetScrobbler(Remoting &rem, bool listenBrainz, const std::string &token)
{
    return mk("Profile", "Edit", {"ProfileEdit", kRes},
              buildStruct(rem, "Sooloos.Broker.Api.ProfileEdit", {{listenBrainz ? "ListenBrainzToken" : "ScrobblerToken", token}}));
}
Call profileRetryScrobbler(bool listenBrainz)
{
    return mk("Profile", listenBrainz ? "RetryListenBrainzConnection" : "RetryLastFmConnection", {kRes}, {});
}

} // namespace loom::intern2::calls
