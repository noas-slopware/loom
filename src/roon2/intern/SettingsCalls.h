// Settings that need the Core (Roon's settings_*.broo, backup.broo, profiles.broo): the streaming service preference,
// the import location, a service's streaming quality and library sync, scrobbling Live Radio, the Roon ARC port,
// Profile::Edit with birth date and picture, backup schedules / restore / delete, and an extension's settings. Pure
// builders; signatures are Roon.Broker.Api.Remote/TypeDirectory.cs verbatim (tst_intern2), the client's call sites
// Roon.Client.BrooModels brooexposure_BROKER{Library,Locations,Tidal,Qobuz,KKBox,Nugs,Profile,Mobile,Backups} and
// BrooRoonApiSettings.
#pragma once

#include "Calls.h"

#include <optional>
#include <string>

namespace loom::intern2::calls {

// Library::SetPreferredStreamingService(string, ResultCallback): "None", "Tidal", "Qobuz", "KKBox".
Call librarySetPreferredStreamingService(const std::string &value);
// Locations::SetImportLocation(Location) (no callback).
Call locationsSetImportLocation(uint64_t location);
// <Service>::SetDesiredStreamFormat(<Service>StreamFormat, ResultCallback) for "Tidal", "Qobuz", "KKBox", "Nugs" (the enum's
// wire value), and <Service>::SyncLibrary() (no callback; TIDAL, Qobuz and KKBOX have it).
Call serviceSetDesiredStreamFormat(const std::string &service, int format);
Call serviceSyncLibrary(const std::string &service);
// Profile::SetScrobbleRadioTracksLastFm / SetScrobbleRadioTracksListenBrainz(bool, ResultCallback).
Call profileSetScrobbleRadio(bool listenBrainz, bool on);
// Mobile::VerifyPortForward(ResultCallback) ("Perform Connectivity Test"), SetCurrentPort(int?, ResultCallback) (null =
// automatic, "Reset"; 0 = remote access off).
Call mobileVerifyPortForward();
Call mobileSetCurrentPort(std::optional<int> port);

// Profile::Edit(ProfileEdit, ResultCallback) the way method_edit fills it: Name when it changed, RemoveBirthDate for a
// cleared date, BirthDate ("YYYYMMDD") when set, Image (the file's bytes, sent as they are) or RemoveImage.
struct ProfileEditArgs {
    std::optional<std::string> name;
    std::optional<std::string> birthDate;   // "" = remove
    bool setImage = false;
    Bytes image;                            // empty with setImage = "Remove photo"
};
Call profileEdit(Remoting &rem, const ProfileEditArgs &e);

// Backups (brooexposure_BROKERBackups): AddAutomaticBackupDestination(AutomaticBackupDestinationConfig,
// ResultCallback<AutomaticBackupDestination>), EditAutomaticBackupDestination(AutomaticBackupDestination,
// AutomaticBackupDestinationEditConfig, ResultCallback), RemoveAutomaticBackupDestination(AutomaticBackupDestination,
// ResultCallback), RemoveBackup(FileSystemEntry, string machineid, string backupname, ResultCallback<BackupStatus>),
// RestoreBackup2(FileSystemEntry, string, string) (no callback; the client only restores when IsRestoreBackup2Supported),
// ClearRestoreProgress() (no callback). Times are seconds after midnight UTC (the client converts from local time).
Call backupsAddDestination(Remoting &rem, int secondsAfterMidnightUtc, int secondsBetween, int kept, uint64_t location);
Call backupsEditDestination(Remoting &rem, uint64_t destination, int secondsAfterMidnightUtc, int secondsBetween, int kept,
                            uint64_t location);
Call backupsRemoveDestination(uint64_t destination);
Call backupsRemoveBackup(uint64_t location, const std::string &machineId, const std::string &backupName);
Call backupsRestore2(uint64_t location, const std::string &machineId, const std::string &backupName);
Call backupsClearRestoreProgress();

// An extension's settings (dialog_extension_settings): RoonApiExtension::GetSettings(ResultCallback<RoonApiSettings>),
// then on that object SaveSettings(string json, bool is_dry_run, ResultCallback<RoonApiSettingsSaveResult>),
// ButtonPress(string buttonid, string json, ResultCallback<RoonApiSettingsButtonPressResult>) and Destroy().
Call extensionGetSettings();
Call extensionSaveSettings(const std::string &json, bool dryRun);
Call extensionButtonPress(const std::string &buttonId, const std::string &json);
Call extensionSettingsDestroy();

} // namespace loom::intern2::calls
