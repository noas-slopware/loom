// Roon's toast texts: Broker::AlertIssued carries a TextKey and TextParameters, the client's script turns them into
// the words its alert window (win_alert, alerts.broo:258) shows. That script is the if/else chain at alerts.broo:321-366
// (ui.broox code @12929699), ported here key by key. Constants: $branding_product is "Roon", $branding_product_radio
// "Roon Radio" (init code @21768056 / @21768204). The AirPlay texts are the global functions airplay_unauthorized_text,
// airplay_refuses_roon_text, airplay_not_accepted_text, airplay_alert_name and airplay_device_for_alert (@22241648,
// @22242116, @22242434, @22241165, @22240971). A key the chain doesn't know shows as the key itself, like Roon (line 366);
// the wording matches Roon.Client.Models.ErrorCatalog's playback.* entries.
#include "LiveRows2.h"

#include "base/Strings.h"

#include <map>
#include <optional>

namespace loom::daemon2::live {

namespace {

constexpr const char *kProduct = "Roon";
constexpr const char *kRadio = "Roon Radio";

std::string param(const Json &params, const std::string &key)
{
    if (!params.is_object() || !params.contains(key))
        return {};
    const Json &v = params.at(key);
    return v.is_string() ? v.get<std::string>() : v.is_number() ? v.dump() : std::string();
}

bool hasParam(const Json &params, const std::string &key)
{
    return params.is_object() && params.contains(key) && !params.at(key).is_null();
}

// airplay_alert_name(alert, device): the zone the Core names in `zone_name`, "<zone> (<device>)" when the device's own
// name differs, the device's name without a zone, nothing when neither is known.
std::optional<std::string> airplayName(const Json &params, const AirPlayAlertDevice &device)
{
    if (!hasParam(params, "zone_name"))
        return device.known ? std::optional<std::string>(device.name) : std::nullopt;
    const std::string zone = param(params, "zone_name");
    if (!device.known || device.name == zone)
        return zone;
    return zone + " (" + device.name + ")";
}

} // namespace

std::string alertToastText(const std::string &key, const Json &params, const AirPlayAlertDevice &device)
{
    const std::string product = kProduct, radio = kRadio;
    static const std::map<std::string, std::string> fixed = {
        {"auth_error_hqplayer", "Playback Couldn’t Start: Authorization Error"},
        {"sig_error_hqplayer", "Playback Couldn’t Start: Signature Error"},
        {"version_error_hqplayer", "Playback couldn’t start: HQPlayer may require an update."},
        {"waiting_for_device_startup", "Starting playback on your Audio device. This may take a moment!"},
        {"waiting_for_device_startup_devialet", "Devialet Expert powering up. This may take a moment!"},
        {"playback_error_missing_codec", "Playback failed because a required CODEC is not available."},
        {"playback_error_endpoint_error", "Playback was interrupted because the audio device reported an error."},
        {"playback_error_endpoint_interrupted", "Playback was interrupted by another app."},
        {"playback_error_endpoint_unplugged", "Audio device was disconnected."},
        {"playback_error_endpoint_device_in_use", "Audio device in use"},
        {"playback_error_endpoint_device_init_failed", "Failed to initialize the Audio device"},
        {"playback_error_endpoint_device_open_failed", "Failed to open the Audio device"},
        {"playback_error_track_start_failed", "Playback was interrupted because a track failed to load."},
        {"playback_start_error_unexpected", "Unexpected error communicating with Audio device."},
        {"sonavox_source_allocation_failed", "Playback failed because too many streams are active."},
        {"music_corrupt_error", "Playback was interrupted because of a corrupt audio file."},
        {"music_media_slow", "An audio file is loading slowly. This may indicate a performance or hardware problem."},
        {"media_interrupted_slow", "Playback was interrupted because media took too long to load."},
        {"radio_network_error", "Unable to play this station. Its address may have changed, or it may be temporarily unavailable."},
        {"radio_network_ended", "Unable to connect to this station. Check your internet connection and try again."},
        {"tidal_media_slow", "TIDAL media is loading slowly. This may indicate a networking or connectivity problem."},
        {"tidal_account_error", "This track is not currently available from TIDAL."},
        {"tidal_subscription_error", "Unable to start streaming. Check your TIDAL account and try again."},
        {"qobuz_media_slow", "Qobuz media is loading slowly. This may indicate a networking or connectivity problem."},
        {"qobuz_track_not_available", "This track is not currently available from Qobuz."},
        {"qobuz_account_error", "Unable to start streaming. Check your Qobuz account and try again."},
        {"kkbox_not_in_territory", "This track is not currently available from KKBox in your region."},
        {"stopping_too_many_failures", "Too many failures. Stopping playback."},
        {"nugs_account_error", "This content may not be available, please check with nugs."},
    };
    if (const auto it = fixed.find(key); it != fixed.end())
        return it->second;
    if (key == "source_select_failed")
        return "Audio device refused to switch input to " + product + ".";
    if (key == "source_select_failed_hqplayer")
        return "Playback failed because " + product + " couldn't connect to HQPlayer.";
    if (key == "playback_error_endpoint_lost")
        return product + " lost control of the Audio device.";
    if (key == "playback_error_endpoint_standby")
        return product + " lost control of the Audio device because it was turned off.";
    if (key == "playback_error_endpoint_setup")
        return product + " lost control of the Audio device because it is in setup mode.";
    if (key == "playback_error_endpoint_firmware_update")
        return product + " lost control of the Audio device because of a firmware update.";
    if (key == "playback_error_endpoint_source_deselected")
        return product + " lost control of the Audio device because the input was switched.";
    if (key == "skipped_unavailable_tracks") {
        // alert['count'] == 1: the parameter is a string ("1") on the wire.
        const std::string count = param(params, "count");
        return count == "1" ? std::string("1 track skipped due to unavailability.") : count + " tracks skipped due to unavailability.";
    }
    if (key == "played_empty_swim")
        return radio + ": Nothing Similar to play!";
    if (key == "swim_offline_network_error")
        return "Network error: Limiting " + radio + " to library";
    if (key == "swim_offline_unexpected_error")
        return "Unexpected error: Limiting " + radio + " to library";
    if (key == "swim_offline_seed_not_found")
        return "Nothing similar found: Limiting " + radio + " to library";
    if (key == "airplay_unauthorized") {
        const auto name = airplayName(params, device);
        if (param(params, "access") == "restricted" && name)
            return *name + " only accepts AirPlay from some senders. Change its AirPlay access setting to allow everyone on the same network.";
        if (device.known && device.requiresVerification && name)
            return *name + " needs to be paired again.";
        return "Playback failed because the AirPlay password was incorrect";
    }
    if (key == "airplay_refuses_roon") {
        const auto name = airplayName(params, device);
        return (name ? *name : std::string("An AirPlay device")) + " cannot play from " + product + ". It refused both AirPlay 2 and AirPlay 1.";
    }
    if (key == "airplay_not_accepted") {
        const auto name = airplayName(params, device);
        return (name ? *name : std::string("A Mac")) + " did not allow " + product + " to play. Play again, and click Allow on the Mac.";
    }
    return key;
}

} // namespace loom::daemon2::live
