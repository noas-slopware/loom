import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ArtistsPage { browserPage: "artists"; onOpenArtist: key => win.openArtist(key) }
