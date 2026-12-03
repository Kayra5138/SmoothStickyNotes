import QtQuick
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// "![[photo.png]]": the picture, in the space the editor made for it.
// Click to open it in the image viewer.
Item {
    id: embed

    property string target
    property string path
    property color ink

    readonly property bool broken: path === "" || picture.status === Image.Error

    // A plain Image: Kirigami's ShadowedImage drew nothing (or upside down)
    // in tests, so no rounded corners; a hairline frame instead
    Image {
        id: picture
        objectName: "picture"
        visible: !embed.broken
        anchors.fill: parent
        source: embed.path !== "" ? Vault.urlOf(embed.path) : ""
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        // Decoded at the size it is shown, not the camera's
        sourceSize.width: Math.round(Math.max(embed.width, 1) * Screen.devicePixelRatio)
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
        visible: embed.broken
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        ink: embed.ink
        text: embed.path === "" ? embed.target + " not found" : embed.target + " can't be shown"
    }
}
