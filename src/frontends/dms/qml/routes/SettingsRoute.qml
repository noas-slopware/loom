import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

SettingsPage { target: win.pageEntry.args.tab || ""; onShowShortcuts: shortcutsDlg.open(); onSignInTo: service => shellA.signInTo(service) }
