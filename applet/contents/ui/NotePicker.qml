import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The notes in the folder, newest first: search, pick one to show it in this
// widget, or start a new one.
QQC2.Popup {
    id: picker

    property string folder
    property string currentFile
    property var swatchColor: name => "transparent"

    signal picked(string fileName)
    signal newNote()

    padding: Kirigami.Units.smallSpacing * 2
    margins: Kirigami.Units.smallSpacing
    focus: true

    onOpened: {
        search.text = "";
        list.currentIndex = notes.indexOf(currentFile);
        list.positionViewAtIndex(Math.max(0, list.currentIndex), ListView.Contain);
        search.forceActiveFocus();
    }

    function pick(row) {
        const name = notes.fileNameAt(row);
        if (name !== "")
            picked(name);
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing * 2

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Kirigami.SearchField {
                id: search
                Layout.fillWidth: true
                placeholderText: "Search notes…"
                onTextChanged: {
                    notes.filter = text;
                    list.currentIndex = notes.count > 0 ? 0 : -1;
                }
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
                onAccepted: picker.pick(list.currentIndex)
            }

            QQC2.Button {
                objectName: "newNoteButton"
                icon.name: "list-add"
                text: "New"
                onClicked: picker.newNote()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Start a new note here"
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            // As tall as the list, up to the popup's height
            Layout.preferredHeight: Math.max(list.contentHeight, Kirigami.Units.gridUnit * 4)
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

            ListView {
                id: list
                objectName: "noteList"
                clip: true
                highlightMoveDuration: 0
                keyNavigationEnabled: true
                reuseItems: true

                model: NoteListModel {
                    id: notes
                    // Only follow the folder while the list is showing
                    folder: picker.visible ? picker.folder : ""
                }

                delegate: QQC2.ItemDelegate {
                    id: row
                    required property int index
                    required property string fileName
                    required property string title
                    required property string preview
                    required property string noteColor
                    required property string age

                    width: ListView.view.width
                    highlighted: ListView.isCurrentItem
                    onClicked: picker.pick(index)

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing

                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: Math.round((titleLabel.implicitHeight - height) / 2)
                            readonly property real d: Math.round(Kirigami.Units.gridUnit * 0.65)
                            Layout.preferredWidth: d
                            Layout.preferredHeight: d
                            radius: d / 2
                            color: picker.swatchColor(row.noteColor)
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.25)
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0

                            RowLayout {
                                Layout.fillWidth: true
                                QQC2.Label {
                                    id: titleLabel
                                    Layout.fillWidth: true
                                    text: row.title
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    font.weight: row.fileName === picker.currentFile ? Font.DemiBold : Font.Normal
                                }
                                QQC2.Label {
                                    text: row.age
                                    font: Kirigami.Theme.smallFont
                                    opacity: 0.6
                                }
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: row.preview
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                font: Kirigami.Theme.smallFont
                                opacity: 0.6
                            }
                        }
                    }
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    visible: notes.count === 0
                    text: search.text !== "" ? "No matching notes" : "No notes yet"
                }
            }
        }
    }

    background: Kirigami.ShadowedRectangle {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        color: Kirigami.Theme.backgroundColor
        radius: Kirigami.Units.cornerRadius * 2
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.10)
        shadow.size: Kirigami.Units.gridUnit * 0.6
        shadow.yOffset: 2
        shadow.color: Qt.rgba(0, 0, 0, 0.35)
    }
}
