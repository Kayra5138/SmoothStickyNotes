import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// "![[paper.pdf]]": a chip with the file's name; click to open it
Item {
    id: embed

    property string target
    property color ink

    property string path: Vault.resolve(target, NoteStore.folder)

    implicitHeight: path === "" ? missing.implicitHeight : chip.height

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    Timer {
        interval: 3000
        repeat: true
        running: embed.path === "" && embed.visible
        onTriggered: embed.path = Vault.resolve(embed.target, NoteStore.folder)
    }

    MissingAttachment {
        id: missing
        visible: embed.path === ""
        width: parent.width
        ink: embed.ink
        text: embed.target + " not found"
    }

    Rectangle {
        id: chip
        visible: embed.path !== ""
        width: Math.min(parent.width, row.implicitWidth + Kirigami.Units.largeSpacing * 2)
        height: Math.round(Kirigami.Units.gridUnit * 1.5)
        radius: Kirigami.Units.cornerRadius
        color: embed.withAlpha(embed.ink, area.containsMouse ? 0.12 : 0.07)

        RowLayout {
            id: row
            anchors.fill: parent
            anchors.leftMargin: Kirigami.Units.largeSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                source: "mail-attachment"
                isMask: true
                color: embed.ink
                opacity: 0.7
            }
            Text {
                Layout.fillWidth: true
                text: embed.target
                elide: Text.ElideMiddle
                font: Kirigami.Theme.smallFont
                color: embed.ink
            }
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: Qt.openUrlExternally(Vault.urlOf(embed.path))
        }
    }
}
