import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The note itself: a sheet of paper with a thin top strip (color dot, sync
// warning), messages when something needs a decision, and the text.
Item {
    id: card

    property NoteFile note
    property string createError
    signal retryCreate()

    // Paper colors by name; "glass" (the default) follows the Plasma theme.
    // A note may also say "color: '#rrggbb'".
    readonly property var paperColors: ({
        "yellow": "#f6e7a1",
        "orange": "#f7cfa4",
        "pink": "#f4c2d0",
        "purple": "#d9cbf0",
        "blue": "#bfd8f2",
        "green": "#c9e5c3"
    })
    readonly property var colorOrder: ["glass", "yellow", "orange", "pink", "purple", "blue", "green"]

    readonly property string colorName: note && note.color !== "" ? note.color : "glass"
    readonly property bool glass: !(colorName in paperColors) && !/^#[0-9a-fA-F]{6}$/.test(colorName)
    readonly property color themeBackground: Kirigami.Theme.backgroundColor
    readonly property color paper: glass ? Qt.rgba(themeBackground.r, themeBackground.g, themeBackground.b, 0.82)
                                         : (paperColors[colorName] ?? colorName)
    readonly property color ink: glass ? Kirigami.Theme.textColor
                                       : (Kirigami.ColorUtils.brightnessForColor(paper) === Kirigami.ColorUtils.Light ? "#262626" : "#f2f2f2")
    readonly property int radius: Kirigami.Units.cornerRadius * 2

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    function swatchColor(name) {
        return name === "glass" ? Qt.rgba(themeBackground.r, themeBackground.g, themeBackground.b, 1) : paperColors[name];
    }

    HoverHandler {
        id: hover
    }

    Kirigami.ShadowedRectangle {
        id: sheet
        anchors.fill: parent
        anchors.margins: Kirigami.Units.smallSpacing
        radius: card.radius
        color: card.paper
        border.width: 1
        border.color: card.glass ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08)
        // A shadow would show through translucent glass as a dark smudge
        shadow.size: card.glass ? 0 : Kirigami.Units.gridUnit * 0.7
        shadow.yOffset: 2
        shadow.color: Qt.rgba(0, 0, 0, 0.30)

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.longDuration }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // --- top strip ------------------------------------------------
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 1.3)
                topLeftRadius: card.radius - 1
                topRightRadius: card.radius - 1
                color: card.glass ? Qt.rgba(1, 1, 1, 0.035) : Qt.rgba(0, 0, 0, 0.045)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Kirigami.Units.smallSpacing * 2
                    anchors.rightMargin: Kirigami.Units.smallSpacing * 2
                    spacing: Kirigami.Units.smallSpacing

                    // Syncthing left a conflict copy of this note next to it
                    Kirigami.Icon {
                        visible: card.note && card.note.syncConflicts.length > 0
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: "data-warning"
                        isMask: true
                        color: card.glass ? Kirigami.Theme.neutralTextColor : "#a35a00"

                        HoverHandler {
                            id: warningHover
                        }
                        QQC2.ToolTip.visible: warningHover.hovered
                        QQC2.ToolTip.text: card.note ? "Syncthing made a conflict copy of this note:\n" + card.note.syncConflicts.join("\n") : ""
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    QQC2.AbstractButton {
                        id: colorButton
                        Layout.preferredWidth: Kirigami.Units.gridUnit
                        Layout.preferredHeight: Kirigami.Units.gridUnit
                        opacity: hover.hovered || colorPopup.opened ? 1 : 0
                        enabled: card.note && card.note.status !== NoteFile.Idle
                        hoverEnabled: true
                        onClicked: colorPopup.opened ? colorPopup.close() : colorPopup.open()

                        Behavior on opacity {
                            NumberAnimation { duration: Kirigami.Units.shortDuration }
                        }

                        QQC2.ToolTip.visible: hovered && !colorPopup.opened
                        QQC2.ToolTip.text: "Note color"
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                readonly property real size: colorButton.hovered ? Kirigami.Units.gridUnit * 0.8 : Kirigami.Units.gridUnit * 0.65
                                width: size
                                height: size
                                radius: size / 2
                                color: card.glass ? card.swatchColor("glass") : card.paper
                                border.width: 1
                                border.color: card.withAlpha(card.ink, 0.45)

                                Behavior on width {
                                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                                }
                                Behavior on height {
                                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                                }
                            }
                        }

                        ColorPopup {
                            id: colorPopup
                            y: parent.height + Kirigami.Units.smallSpacing
                            x: parent.width - width
                            names: card.colorOrder
                            current: card.glass ? "glass" : card.colorName
                            swatchColor: card.swatchColor
                            onPicked: name => {
                                card.note.color = name;
                                close();
                            }
                        }
                    }
                }
            }

            // --- things that need a decision ---------------------------------
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.createError !== "" && (!card.note || card.note.status === NoteFile.Idle)
                type: Kirigami.MessageType.Error
                text: "Could not create a note file. " + card.createError
                actions: Kirigami.Action {
                    text: "Try Again"
                    icon.name: "view-refresh"
                    onTriggered: card.retryCreate()
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Conflict
                type: Kirigami.MessageType.Warning
                text: "This note was changed somewhere else while you were typing."
                actions: [
                    Kirigami.Action {
                        text: "Keep Mine"
                        onTriggered: card.note.keepMine()
                    },
                    Kirigami.Action {
                        text: "Use Theirs"
                        onTriggered: card.note.useFile()
                    }
                ]
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Missing
                type: Kirigami.MessageType.Warning
                text: card.note ? "The note file is gone: " + card.note.path : ""
                actions: Kirigami.Action {
                    text: "Recreate"
                    icon.name: "document-new"
                    onTriggered: card.note.keepMine()
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Error
                type: Kirigami.MessageType.Error
                text: card.note ? card.note.errorString : ""
                actions: Kirigami.Action {
                    text: "Retry"
                    icon.name: "view-refresh"
                    onTriggered: card.note.dirty ? card.note.save() : card.note.reload()
                }
            }

            // --- the text ---------------------------------------------------
            QQC2.ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                QQC2.TextArea {
                    id: editor
                    objectName: "editor"

                    property bool syncing: false

                    background: null
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    font: Kirigami.Theme.defaultFont
                    color: card.ink
                    placeholderText: "Write something…"
                    placeholderTextColor: card.withAlpha(card.ink, 0.45)
                    selectionColor: card.glass ? Kirigami.Theme.highlightColor : card.withAlpha(card.ink, 0.22)
                    selectedTextColor: card.glass ? Kirigami.Theme.highlightedTextColor : card.ink
                    leftPadding: Math.round(Kirigami.Units.gridUnit * 0.75)
                    rightPadding: Math.round(Kirigami.Units.gridUnit * 0.75)
                    topPadding: Kirigami.Units.smallSpacing * 2
                    bottomPadding: Kirigami.Units.largeSpacing
                    enabled: card.note && card.note.status !== NoteFile.Idle

                    onTextChanged: {
                        if (!syncing && card.note)
                            card.note.body = text;
                    }
                    onActiveFocusChanged: {
                        if (!activeFocus && card.note)
                            card.note.save();
                    }
                    Keys.onEscapePressed: focus = false

                    function pull() {
                        if (!card.note || text === card.note.body)
                            return;
                        syncing = true;
                        const pos = cursorPosition;
                        text = card.note.body;
                        cursorPosition = Math.min(pos, length);
                        syncing = false;
                    }
                    Component.onCompleted: pull()

                    Connections {
                        target: card.note
                        function onReloaded() {
                            editor.pull();
                        }
                    }
                }
            }
        }
    }
}
