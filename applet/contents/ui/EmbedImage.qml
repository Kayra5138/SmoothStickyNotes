import QtQuick
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// "![[photo.png]]": the picture, in the space the editor made for it.
// Click to open it in the image viewer.
Item {
    id: embed
    objectName: "imageEmbed"

    property string target
    property string path
    property color ink

    readonly property bool broken: path === "" || picture.status === Image.Error

    readonly property real radius: Kirigami.Units.cornerRadius

    // The picture (drawn through the rounded mask below, not by itself)
    Image {
        id: picture
        objectName: "picture"
        anchors.fill: parent
        visible: false
        source: embed.path !== "" ? Vault.urlOf(embed.path) : ""
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        // Decoded at the size it is shown, not the camera's
        sourceSize.width: Math.round(Math.max(embed.width, 1) * Screen.devicePixelRatio)
        autoTransform: true // phone photos stand the right way up
    }
    MultiEffect {
        anchors.fill: parent
        visible: !embed.broken
        source: picture
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }
    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        visible: false
        Rectangle {
            anchors.fill: parent
            radius: embed.radius
            color: "black"
        }
    }
    // a hairline frame, a little stronger under the mouse
    Rectangle {
        anchors.fill: parent
        visible: !embed.broken
        radius: embed.radius
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(embed.ink.r, embed.ink.g, embed.ink.b, area.containsMouse ? 0.35 : 0.12)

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
