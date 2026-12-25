// Signing in: the Roon account (Accounts), the streaming services (Tidal, KKBox and Nugs through the browser, Qobuz with a
// name and password), Dropbox for backups and ListenBrainz. The Core does every sign-in and keeps what comes of it; a remote
// only starts one. Pure builders; signatures are Roon.Broker.Api.Remote/TypeDirectory.cs verbatim (tst_intern2), the
// client's call sites Roon.Client.BrooModels brooexposure_BROKER{Accounts,Tidal,Qobuz,KKBox,Nugs,Dropbox,Profile} and
// RootBase._ParseBackToAppUrl ("login").
#pragma once

#include "Calls.h"

#include <string>

namespace loom::intern2::calls {

// Accounts::LoginSSOGenerateUrl(ResultCallback<string>): the page to open; the browser then ends at roon://login?code=...,
// whose code goes to LoginSSOConfirm(string) (no callback: AccountStatus says how it went).
Call accountsLoginUrl();
Call accountsLoginConfirm(const std::string &code);
Call accountsLogout();
Call accountsRefreshAccountData();   // roon://refreshaccount
// RefreshMachineStatus(ResultCallback) ("Retry") and BumpMachine(string, ResultCallback): this server takes the place of another.
Call accountsRefreshMachineStatus();
Call accountsBumpMachine(const std::string &machineId);

// "Tidal", "KKBox", "Nugs": StartOauth(string user_language, ResultCallback<OauthTransactionFinisher>), RetryOauth(ResultCallback).
Call serviceStartOauth(const std::string &service, const std::string &language);
// Every service: ClearLogin() (sign out, or give up waiting), SetDisabled(bool, ResultCallback), and a retry with the saved
// sign-in (RetryOauth; Qobuz: RetryLogin).
Call serviceClearLogin(const std::string &service);
Call serviceSetDisabled(const std::string &service, bool disabled);
Call serviceRetryLogin(const std::string &service);
Call qobuzLogin(const std::string &user, const std::string &password);

Call dropboxAuthenticationUrl();
Call dropboxAuthenticate(const std::string &code);
Call dropboxClear();
Call dropboxRetry();

// Profile::Edit with only ListenBrainzToken / ScrobblerToken (Last.fm) set ("" disconnects), RetryLastFmConnection /
// RetryListenBrainzConnection(ResultCallback).
Call profileSetScrobbler(Remoting &rem, bool listenBrainz, const std::string &token);
Call profileRetryScrobbler(bool listenBrainz);

} // namespace loom::intern2::calls
