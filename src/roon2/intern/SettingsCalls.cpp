#include "SettingsCalls.h"

#include "Wire.h"

namespace loom::intern2::calls {

namespace {

const std::string kRes = "ResultCallback";
const std::string kApi = "Sooloos.Broker.Api.";

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args,
        bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

} // namespace

Call librarySetPreferredStreamingService(const std::string &value)
{
    return mk("Library", "SetPreferredStreamingService", {"string", kRes}, Args().str(value).data());
}

Call locationsSetImportLocation(uint64_t location)
{
    return mk("Locations", "SetImportLocation", {"Location"}, Args().ref(location).data(), false);
}

Call serviceSetDesiredStreamFormat(const std::string &service, int format)
{
    return mk(service, "SetDesiredStreamFormat", {service + "StreamFormat", kRes}, Args().enumValue(format).data());
}

Call serviceSyncLibrary(const std::string &service) { return mk(service, "SyncLibrary", {}, {}, false); }

Call profileSetScrobbleRadio(bool listenBrainz, bool on)
{
    return mk("Profile", listenBrainz ? "SetScrobbleRadioTracksListenBrainz" : "SetScrobbleRadioTracksLastFm", {"bool", kRes},
              Args().boolean(on).data());
}

Call mobileVerifyPortForward() { return mk("Mobile", "VerifyPortForward", {kRes}, {}); }

Call mobileSetCurrentPort(std::optional<int> port)
{
    BinaryWriter w;
    w.boolean(port.has_value());
    if (port)
        w.integer(*port);
    return mk("Mobile", "SetCurrentPort", {"int?", kRes}, w.data());
}

Call profileEdit(Remoting &rem, const ProfileEditArgs &e)
{
    Fields f;
    if (e.name)
        f.push_back({"Name", *e.name});
    if (e.setImage && e.image.empty())
        f.push_back({"RemoveImage", true});
    if (e.setImage && !e.image.empty())
        f.push_back({"Image", Value(e.image)});
    if (e.birthDate && e.birthDate->empty())
        f.push_back({"RemoveBirthDate", true});
    if (e.birthDate && !e.birthDate->empty())
        f.push_back({"BirthDate", *e.birthDate});
    return mk("Profile", "Edit", {"ProfileEdit", kRes}, buildStruct(rem, kApi + "ProfileEdit", f));
}

Call backupsAddDestination(Remoting &rem, int secondsAfterMidnightUtc, int secondsBetween, int kept, uint64_t location)
{
    const Fields f{{"SecondsAfterMidnightUtc", secondsAfterMidnightUtc},
                   {"SecondsBetweenBackups", secondsBetween},
                   {"NumberOfBackupsKept", kept},
                   {"Location", Value(uint64_t(location))}};
    return mk("Backups", "AddAutomaticBackupDestination",
              {"AutomaticBackupDestinationConfig", "ResultCallback<AutomaticBackupDestination>"},
              buildStruct(rem, kApi + "AutomaticBackupDestinationConfig", f));
}

Call backupsEditDestination(Remoting &rem, uint64_t destination, int secondsAfterMidnightUtc, int secondsBetween, int kept,
                            uint64_t location)
{
    Fields f{{"SecondsAfterMidnightUtc", secondsAfterMidnightUtc},
             {"SecondsBetweenBackups", secondsBetween},
             {"NumberOfBackupsKept", kept},
             {"HasLocation", location != 0}};
    if (location)
        f.push_back({"Location", Value(uint64_t(location))});
    return mk("Backups", "EditAutomaticBackupDestination", {"AutomaticBackupDestination", "AutomaticBackupDestinationEditConfig", kRes},
              Args().ref(destination).raw(buildStruct(rem, kApi + "AutomaticBackupDestinationEditConfig", f)).data());
}

Call backupsRemoveDestination(uint64_t destination)
{
    return mk("Backups", "RemoveAutomaticBackupDestination", {"AutomaticBackupDestination", kRes}, Args().ref(destination).data());
}

Call backupsRemoveBackup(uint64_t location, const std::string &machineId, const std::string &backupName)
{
    return mk("Backups", "RemoveBackup", {"FileSystemEntry", "string", "string", "ResultCallback<BackupStatus>"},
              Args().ref(location).str(machineId).str(backupName).data());
}

Call backupsRestore2(uint64_t location, const std::string &machineId, const std::string &backupName)
{
    return mk("Backups", "RestoreBackup2", {"FileSystemEntry", "string", "string"},
              Args().ref(location).str(machineId).str(backupName).data(), false);
}

Call backupsClearRestoreProgress() { return mk("Backups", "ClearRestoreProgress", {}, {}, false); }

Call extensionGetSettings() { return mk("RoonApiExtension", "GetSettings", {"ResultCallback<RoonApiSettings>"}, {}); }

Call extensionSaveSettings(const std::string &json, bool dryRun)
{
    return mk("RoonApiSettings", "SaveSettings", {"string", "bool", "ResultCallback<RoonApiSettingsSaveResult>"},
              Args().str(json).boolean(dryRun).data());
}

Call extensionButtonPress(const std::string &buttonId, const std::string &json)
{
    return mk("RoonApiSettings", "ButtonPress", {"string", "string", "ResultCallback<RoonApiSettingsButtonPressResult>"},
              Args().str(buttonId).str(json).data());
}

Call extensionSettingsDestroy() { return mk("RoonApiSettings", "Destroy", {}, {}, false); }

} // namespace loom::intern2::calls
