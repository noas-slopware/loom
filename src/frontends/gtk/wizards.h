// Roon's big editors opened from the album / track editors' Options and the share entry: the metadata wizard
// (identify.cpp), the disc identify dialog (identify.cpp), the track grouping editor (albumizer.cpp) and the image share
// cards (sharecard.cpp).
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>
#include <vector>

namespace loom::gtk {

void openIdentify(const std::string &albumOid);                                       // win_metadata_wizard
void openDiscIdentify(const std::string &albumOid, int mediaNumber, int discCount);   // dialog_identify_disc
// win_albumizer: albums (Missing or extra tracks, Merge albums) or tracks (Group tracks).
void openAlbumizer(const std::vector<std::string> &albumOids, const std::vector<std::string> &trackOids);
void openShareCard(const std::string &kind, const std::string &oid, const J &hint = J());                // dialog_share_album / _track / _artist
// Roon's onboarding wizards (win_wizard_folders, win_wizard_streaming, win_wizard_audio) as one dialog: step "folders", "services"
// or "audio".
void openSetupWizard(const std::string &step);
void followOnboarding();   // opens the wizard when loomd says it is due (prop `onboarding`) and follows its step
// signin.cpp
bool accountScreenDue();                          // the server has no account or no license
void fillAccountScreen(GtkWidget *holder);
void openServiceSignIn(const std::string &id);
void fillServiceLogins(GtkWidget *group);         // the streaming services with "Log in", for the wizard
bool anyStreamingService();
void showShareError(const std::string &error);                                        // dialog_share_error

} // namespace loom::gtk
