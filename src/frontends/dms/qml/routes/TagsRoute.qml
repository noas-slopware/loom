import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

TagsPage { onOpenTag: id => win.openTag(id); onNewTag: createTagDialog.open() }
