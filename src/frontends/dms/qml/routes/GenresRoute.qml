import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

GenresGridPage { onOpenGenre: name => win.navigate("genre", { name: name }) }
