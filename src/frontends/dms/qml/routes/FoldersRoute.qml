import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

FoldersPage { onOpenFolder: (location, path) => win.openFolder(location, path) }
