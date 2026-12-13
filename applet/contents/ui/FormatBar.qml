import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The format bar under the text, while it is being written: text looks for
// the selection, line kinds for the cursor's lines. It scrolls sideways when
// the note is too narrow for it.
Flickable {
    id: bar

    // NoteEditor.stateAt() where the cursor is ("state" is taken by Item)
    property var looks: ({})
    property color ink

    // the heading menu is open (the text has given it the focus)
    readonly property bool menuOpen: headingMenu.opened
    readonly property alias headingMenu: headingMenu

    signal format(int format)
    signal blockType(string type)
    signal link()
    // drawing mode, over the whole note
    signal draw()
    signal menuClosed()
    // a button is pressed: the text should have the focus back (on the
    // desktop, a click in a widget can hand the focus to the widget itself)
    signal touched()

    implicitHeight: row.implicitHeight + Kirigami.Units.smallSpacing * 2
    contentWidth: row.implicitWidth + Kirigami.Units.smallSpacing * 2
    contentHeight: height
    flickableDirection: Flickable.HorizontalFlick
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    RowLayout {
        id: row
        x: Kirigami.Units.smallSpacing
        anchors.verticalCenter: parent.verticalCenter
        spacing: Math.round(Kirigami.Units.smallSpacing / 2)

        FormatButton {
            objectName: "boldButton"
            label: "B"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.bold === true
            toolTip: "Bold (Ctrl+B)"
            onClicked: bar.format(NoteEditor.Bold)
        }
        FormatButton {
            label: "I"
            labelItalic: true
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.italic === true
            toolTip: "Italic (Ctrl+I)"
            onClicked: bar.format(NoteEditor.Italic)
        }
        FormatButton {
            label: "S"
            labelStrike: true
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.strike === true
            toolTip: "Strikethrough (Ctrl+Shift+X)"
            onClicked: bar.format(NoteEditor.Strike)
        }
        FormatButton {
            iconName: "draw-highlight"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.highlight === true
            toolTip: "Highlight (Ctrl+Shift+H)"
            onClicked: bar.format(NoteEditor.Highlight)
        }
        FormatButton {
            iconName: "format-text-code"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.code === true
            toolTip: "Code (Ctrl+E)"
            onClicked: bar.format(NoteEditor.Code)
        }
        FormatButton {
            objectName: "linkButton"
            iconName: "insert-link"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.link === true
            toolTip: "Link (Ctrl+K)"
            onClicked: bar.link()
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: Kirigami.Units.gridUnit
            Layout.leftMargin: Kirigami.Units.smallSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            color: Qt.rgba(bar.ink.r, bar.ink.g, bar.ink.b, 0.2)
        }

        FormatButton {
            id: headingButton
            objectName: "headingButton"
            label: bar.looks.block !== undefined && bar.looks.block.startsWith("h") ? bar.looks.block.toUpperCase() : "H"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.block !== undefined && bar.looks.block.startsWith("h")
            toolTip: "Heading (Ctrl+1, 2, 3; Ctrl+0 for text)"
            onClicked: headingMenu.popup(headingButton, 0, -headingMenu.implicitHeight)

            QQC2.Menu {
                id: headingMenu
                onClosed: bar.menuClosed()
                Repeater {
                    model: [["h1", "Heading 1"], ["h2", "Heading 2"], ["h3", "Heading 3"], ["paragraph", "Text"]]
                    QQC2.MenuItem {
                        required property var modelData
                        objectName: modelData[0] + "Item"
                        text: modelData[1]
                        checkable: true
                        checked: bar.looks.block === modelData[0]
                        onTriggered: bar.blockType(modelData[0])
                    }
                }
            }
        }
        FormatButton {
            iconName: "format-list-unordered"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.block === "bullet"
            toolTip: "Bulleted list"
            onClicked: bar.blockType("bullet")
        }
        FormatButton {
            iconName: "format-list-ordered"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.block === "ordered"
            toolTip: "Numbered list"
            onClicked: bar.blockType("ordered")
        }
        FormatButton {
            objectName: "taskButton"
            iconName: "checkbox"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.block === "task"
            toolTip: "Checklist (Ctrl+Enter)"
            onClicked: bar.blockType("task")
        }
        FormatButton {
            iconName: "format-text-blockquote"
            ink: bar.ink
            onPressed: bar.touched()
            on: bar.looks.quote === true
            toolTip: "Quote"
            onClicked: bar.blockType("quote")
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: Kirigami.Units.gridUnit
            Layout.leftMargin: Kirigami.Units.smallSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            color: Qt.rgba(bar.ink.r, bar.ink.g, bar.ink.b, 0.2)
        }

        FormatButton {
            objectName: "drawButton"
            iconName: "draw-brush"
            ink: bar.ink
            toolTip: "Draw"
            onClicked: bar.draw()
        }
    }
}
