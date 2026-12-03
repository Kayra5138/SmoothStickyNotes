import QtQuick
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// "![[photo.png]]": the picture, at its own size or as wide as the note
// allows (or as the "|300" size asks). Click to open it in the image viewer.
Item {
    id: embed

    property string target
    property int requestedWidth
    property color ink

    property string path: Vault.resolve(target, NoteStore.folder)
    // From the file's header, so the space is right before the picture loads
    readonly property size natural: path !== "" ? Vault.imageSize(path) : Qt.size(0, 0)
    readonly property bool known: natural.width > 0 && natural.height > 0
    readonly property real shownWidth: Math.min(width, requestedWidth > 0 ? requestedWidth : natural.width)
    readonly property bool broken: path === "" || !known || picture.status === Image.Error

    implicitHeight: broken ? missing.implicitHeight : Math.round(shownWidth * natural.height / natural.width)

    // A synced note often arrives before its pictures: look again now and then
    Timer {
        interval: 3000
        repeat: true
        running: embed.path === "" && embed.visible
        onTriggered: embed.path = Vault.resolve(embed.target, NoteStore.folder)
    }

    // A plain Image: Kirigami's ShadowedImage drew nothing (or upside down)
    // in tests, so no rounded corners; a hairline frame instead
    Image {
        id: picture
        objectName: "picture"
        visible: !embed.broken
        width: embed.shownWidth
        height: embed.implicitHeight
        source: embed.path !== "" && embed.known ? Vault.urlOf(embed.path) : ""
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        // Decoded at the size it is shown, not the camera's
        sourceSize.width: Math.round(Math.max(embed.shownWidth, 1) * Screen.devicePixelRatio)
        autoTransform: true

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: 1
            border.color: Qt.rgba(embed.ink.r, embed.ink.g, embed.ink.b, area.containsMouse ? 0.35 : 0.12)
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: Qt.openUrlExternally(Vault.urlOf(embed.path))
        }
    }

    MissingAttachment {
        id: missing
        visible: embed.broken
        width: parent.width
        ink: embed.ink
        text: embed.path === "" ? embed.target + " not found" : embed.target + " can't be shown"
    }
}
