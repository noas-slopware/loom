import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Copyright information" (dialog_copyright_info): the notices Roon's own client shows for Roon and the components it is
// built from, then "Open Source Components" and "Done". These are Roon's, not Loom's: the dialog says so, and Loom's own credits
// are on its About page. The TIDAL notice shows only while no TIDAL account is configured, as in Roon.
SheetDialog {
    id: root
    readonly property bool tidalConfigured: (Roon.serviceLogins || []).some(s => s.id === "tidal" && s.status !== "NoAccountConfigured" && s.status !== "NotSupported")
    readonly property string oggText: "The OggVorbis source code is copyright © 1994-2015 by the Xiph.org Foundation"
    readonly property var entries: [
        { name: "Roon", text: "Copyright © 2016 Roon Labs LLC" },
        { name: "TIDAL", text: "Copyright © 2013 Aspiro Music AS. All rights reserved.", hidden: root.tidalConfigured },
        { name: "QOBUZ", text: "Copyright © 2018 XANDRIE SA - 45 rue de Delizy, 93692 Pantin CEDEX, France" },
        { name: "MQA", text: "MQA and the Sound Wave Device are registered trade marks of MQA Limited © 2016" },
        { name: "TiVo Corporation", text: "Copyright © " + new Date().getFullYear() + " TiVo Corporation" },
        { name: "Last.fm", text: "CBS Interactive © 2015 Last.fm Ltd. All rights reserved" },
        { name: "iTunes", text: "iTunes® is a trademark of Apple Inc., registered in the U.S. and other countries." },
        { name: "Mono", text: "Copyright © 2015 The Mono Project" },
        { name: "libFLAC", text: "Copyright © 2000-2015 Josh Coalson" },
        { name: "libogg", text: root.oggText, link: "http://www.xiph.org/" },
        { name: "libvorbis", text: root.oggText, link: "http://www.xiph.org/" },
        { name: "leveldb", text: "Copyright © 2015 the LevelDB Authors. All rights reserved." },
        { name: "libjpeg", text: "libjpeg is copyright © 1991-2015, Thomas G. Lane." },
        { name: "libjpeg-turbo", text: "" },
        { name: "libpng", text: "Copyright © 2004, 2006-2015 Glenn Randers-Pehrson" },
        { name: "zlib", text: "Copyright © 1995-2013 Jean-loup Gailly and Mark Adler" },
        { name: "FreeType", text: "Copyright 1996-2002, 2006 by David Turner, Robert Wilhelm, and Werner Lemberg" },
        { name: "TagLib", text: "Copyright © 2015 Scott Wheeler" },
        { name: "Apple Lossless Audio Codec", text: "Copyright © 2011 Apple Inc. All rights reserved." },
        { name: "alac_decoder", text: "Copyright © 2004 David Hammerton" },
        { name: "Cairo", text: "Copyright © 2015 the Cairo Authors." },
        { name: "Pixman", text: "" },
        { name: "NSIS", text: "Copyright © 1999-2015 Contributors" },
        { name: "EPPlus", text: "Copyright © 2011 Jan Källman" },
        { name: "BS2B", text: "Copyright © 2005 Boris Mikhaylov" },
        { name: "GIFLIB", text: "The GIFLIB distribution is Copyright © 1997  Eric S. Raymond" },
        { name: "libtiff", text: "Copyright © 1988-1997 Sam Leffler\nCopyright © 1991-1997 Silicon Graphics, Inc." },
        { name: "ClosedXML", text: "Copyright © 2016 ClosedXML" },
        { name: "Open XML SDK", text: "Copyright © Microsoft Corporation" },
        { name: "Excel Number Format", text: "Copyright © 2017 andersnm" },
        { name: "MusicBrainz", text: "Portions of content provided by MusicBrainz.org, licensed under CC0 1.0", link: "https://musicbrainz.org/", link2: "https://go.roonlabs.com/Roon/MBzCC0", link2Text: "CC0 1.0" },
        { name: "Soundiiz", text: "Soundiiz® is a registered trademark of Soundiiz, used under license agreement" },
        { name: "Markdig", text: "Copyright © 2018-2019 Alexandre Mutel" },
        { name: "SymSpell", text: "Copyright© 2018 Wolf Garbe" },
        { name: "SoftWx.Match", text: "Copyright ©2015-2018 SoftWx, Inc." }
    ].filter(e => !e.hidden)

    title: "Copyright information"
    preferredWidth: Kirigami.Units.gridUnit * 30
    preferredHeight: Kirigami.Units.gridUnit * 34
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    Controls.ScrollView {
        implicitHeight: Kirigami.Units.gridUnit * 26
        ColumnLayout {
            width: root.availableWidth - Kirigami.Units.gridUnit * 2
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: "These notices are Roon's, as its own app shows them. Loom's own credits are on its About page."
            }
            Repeater {
                model: root.entries
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: modelData.name; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                    Controls.Label { Layout.fillWidth: true; visible: !!modelData.text; text: modelData.text; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!modelData.link
                        text: modelData.link || ""
                        color: Kirigami.Theme.linkColor
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally(modelData.link) }
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!modelData.link2
                        text: modelData.link2Text || ""
                        color: Kirigami.Theme.linkColor
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally(modelData.link2) }
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                text: "Open Source Components"
                color: Kirigami.Theme.linkColor
                font.weight: Font.DemiBold
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally("http://go.roonlabs.com/Roon/oss") }
            }
            // copyright_info_open_source_components: the page the notices come from.
            Controls.Label {
                Layout.fillWidth: true
                text: "http://roonlabs.com/open-source-components/"
                color: Kirigami.Theme.linkColor
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally("http://roonlabs.com/open-source-components/") }
            }
        }
    }
}
