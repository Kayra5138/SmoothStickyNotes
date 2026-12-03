import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core
import "Time.js" as Time

// "![[Voice note ….mp3]]": play/pause, a bar to see and move the position,
// and the time. The name shows on hover.
Item {
    id: embed

    property string target
    property color ink

    property string path: Vault.resolve(target, NoteStore.folder)
    readonly property real progress: player.duration > 0 ? Math.min(1, player.position / player.duration) : 0

    implicitHeight: (path === "" ? missing.implicitHeight : pill.height) + (errorText.visible ? errorText.implicitHeight + 2 : 0)

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    Timer {
        interval: 3000
        repeat: true
        running: embed.path === "" && embed.visible
        onTriggered: embed.path = Vault.resolve(embed.target, NoteStore.folder)
    }

    AudioPlayer {
        id: player
        objectName: "player"
        source: embed.path
    }

    MissingAttachment {
        id: missing
        visible: embed.path === ""
        width: parent.width
        ink: embed.ink
        text: embed.target + " not found"
    }

    Rectangle {
        id: pill
        visible: embed.path !== ""
        width: parent.width
        height: Math.round(Kirigami.Units.gridUnit * 1.6)
        radius: height / 2
        color: embed.withAlpha(embed.ink, rowHover.hovered ? 0.1 : 0.07)

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.shortDuration }
        }

        HoverHandler {
            id: rowHover
        }
        QQC2.ToolTip.visible: rowHover.hovered && player.error === ""
        QQC2.ToolTip.text: embed.target
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay * 2

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Kirigami.Units.smallSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing * 2

            // play / pause
            QQC2.AbstractButton {
                id: playButton
                objectName: "playButton"
                Layout.preferredWidth: parent.height - Kirigami.Units.smallSpacing
                Layout.preferredHeight: Layout.preferredWidth
                hoverEnabled: true
                onClicked: player.toggle()

                contentItem: Rectangle {
                    radius: width / 2
                    color: embed.withAlpha(embed.ink, playButton.hovered ? 0.9 : 0.75)

                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        source: player.playing ? "media-playback-pause" : "media-playback-start"
                        isMask: true
                        color: Kirigami.ColorUtils.brightnessForColor(embed.ink) === Kirigami.ColorUtils.Light ? "#202020" : "#f5f5f5"
                    }
                }
            }

            // position bar: click or drag to move
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Rectangle {
                    id: track
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: Math.max(3, Math.round(Kirigami.Units.smallSpacing * 0.8))
                    radius: height / 2
                    color: embed.withAlpha(embed.ink, 0.18)

                    Rectangle {
                        width: Math.max(track.height, track.width * embed.progress)
                        height: parent.height
                        radius: parent.radius
                        color: embed.withAlpha(embed.ink, 0.7)
                        visible: embed.progress > 0
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    enabled: player.duration > 0
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    function seekTo(x) {
                        player.seek(Math.round(Math.max(0, Math.min(1, x / width)) * player.duration));
                    }
                    onPressed: mouse => seekTo(mouse.x)
                    onPositionChanged: mouse => {
                        if (pressed)
                            seekTo(mouse.x);
                    }
                }
            }

            Text {
                text: player.duration > 0 ? Time.format(player.playing || player.position > 0 ? player.position : player.duration)
                                          : Time.format(player.position)
                font.family: Kirigami.Theme.smallFont.family
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                font.features: { "tnum": 1 } // digits don't jiggle while it plays
                color: embed.withAlpha(embed.ink, 0.7)
            }
        }
    }

    // Playback trouble shows under the player
    Text {
        id: errorText
        visible: player.error !== ""
        y: (embed.path === "" ? missing.implicitHeight : pill.height) + 2
        width: parent.width
        text: player.error
        elide: Text.ElideRight
        font: Kirigami.Theme.smallFont
        color: Kirigami.Theme.negativeTextColor
    }
}
