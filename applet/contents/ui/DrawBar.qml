import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The bar under the note while drawing: the way back to writing, the tools,
// the current tool's color and thickness (each opens its choices), and undo.
// Like the format bar, it scrolls sideways when the note is too narrow for it.
Flickable {
    id: bar

    property Drawing drawing
    property color ink

    signal done()
    // a button is pressed: the drawing should have the keys back
    signal touched()

    // open choices, for a note kept in front (its window takes the mouse only there)
    readonly property alias inkPopup: inkPopup
    readonly property alias thicknessPopup: thicknessPopup

    readonly property bool inks: drawing && (drawing.tool === Drawing.Pen || drawing.tool === Drawing.Marker)
    readonly property var colors: !drawing ? [] : drawing.tool === Drawing.Marker
        ? ["#f5c400", "#ff8fab", "#69db7c", "#74c0fc", "#b197fc"]
        : [bar.ink, "#e5484d", "#f08c00", "#2f9e44", "#1c7ed6", "#7048e8"]
    // a dot as thick as the tool draws, for the thickness choices
    function dotSize(thickness) {
        return [0.22, 0.38, 0.6][thickness] * Kirigami.Units.gridUnit;
    }

    implicitHeight: row.implicitHeight + Kirigami.Units.smallSpacing * 2
    contentWidth: row.implicitWidth + Kirigami.Units.smallSpacing * 2
    contentHeight: height
    flickableDirection: Flickable.HorizontalFlick
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    // (inline components can't see this file's ids: what they need comes in)
    component Separator: Rectangle {
        required property color ink
        Layout.preferredWidth: 1
        Layout.preferredHeight: Kirigami.Units.gridUnit
        Layout.leftMargin: Kirigami.Units.smallSpacing
        Layout.rightMargin: Kirigami.Units.smallSpacing
        color: Qt.rgba(ink.r, ink.g, ink.b, 0.2)
    }

    component ToolButton: FormatButton {
        required property Drawing drawing
        required property int tool
        signal touched()
        on: drawing && drawing.tool === tool
        onPressed: touched()
        onClicked: drawing.tool = tool
    }

    // The choices, over the bar
    component Choices: QQC2.Popup {
        y: -height - Kirigami.Units.smallSpacing
        padding: Kirigami.Units.smallSpacing
        background: Kirigami.ShadowedRectangle {
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            color: Kirigami.Theme.backgroundColor
            radius: Kirigami.Units.cornerRadius * 2
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)
            shadow.size: Kirigami.Units.gridUnit * 0.5
            shadow.yOffset: 2
            shadow.color: Qt.rgba(0, 0, 0, 0.35)
        }
    }

    RowLayout {
        id: row
        x: Kirigami.Units.smallSpacing
        anchors.verticalCenter: parent.verticalCenter
        spacing: Math.round(Kirigami.Units.smallSpacing / 2)

        // first, where it is always in view: back to writing
        FormatButton {
            objectName: "doneDrawing"
            iconName: "draw-brush"
            ink: bar.ink
            on: true
            toolTip: "Back to writing (Esc)"
            onClicked: bar.done()
        }

        Separator {
            ink: bar.ink
        }

        ToolButton {
            drawing: bar.drawing
            ink: bar.ink
            onTouched: bar.touched()
            objectName: "selectTool"
            tool: Drawing.Select
            iconName: "edit-select-lasso"
            toolTip: "Select: draw around lines, then move them or pull a corner (Ctrl+A for all)"
        }
        ToolButton {
            drawing: bar.drawing
            ink: bar.ink
            onTouched: bar.touched()
            objectName: "penTool"
            tool: Drawing.Pen
            iconName: "draw-freehand"
            toolTip: "Pen"
        }
        ToolButton {
            drawing: bar.drawing
            ink: bar.ink
            onTouched: bar.touched()
            objectName: "markerTool"
            tool: Drawing.Marker
            iconName: "draw-highlight"
            toolTip: "Marker"
        }
        ToolButton {
            drawing: bar.drawing
            ink: bar.ink
            onTouched: bar.touched()
            objectName: "eraserTool"
            tool: Drawing.Eraser
            iconName: "draw-eraser"
            toolTip: "Eraser"
        }

        Separator {
            ink: bar.ink
            visible: bar.drawing && bar.drawing.tool !== Drawing.Select
        }

        // the pen's or the marker's color
        FormatButton {
            id: inkButton
            objectName: "inkButton"
            visible: bar.inks
            ink: bar.ink
            on: inkPopup.opened
            toolTip: "Color"
            onPressed: bar.touched()
            onClicked: inkPopup.opened ? inkPopup.close() : inkPopup.open()

            Rectangle {
                anchors.centerIn: parent
                width: Kirigami.Units.gridUnit * 0.7
                height: width
                radius: width / 2
                color: bar.drawing ? bar.drawing.color : "transparent"
                border.width: 1
                border.color: Qt.rgba(bar.ink.r, bar.ink.g, bar.ink.b, 0.45)
            }

            Choices {
                id: inkPopup
                objectName: "inkPopup"
                x: -padding
                onClosed: bar.touched()

                contentItem: Row {
                    spacing: Math.round(Kirigami.Units.smallSpacing / 2)
                    Repeater {
                        // by count: the buttons stay while the colors change with the paper
                        model: bar.colors.length
                        delegate: QQC2.AbstractButton {
                            id: swatch
                            required property int index
                            readonly property color modelData: bar.colors[index] ?? "transparent"
                            readonly property bool on: bar.drawing && Qt.colorEqual(bar.drawing.color, modelData)
                            objectName: "inkSwatch" + index
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: true
                            width: Math.round(Kirigami.Units.gridUnit * 1.3)
                            height: width
                            onClicked: {
                                bar.drawing.color = modelData;
                                inkPopup.close();
                            }

                            contentItem: Item {
                                Rectangle {
                                    anchors.centerIn: parent
                                    readonly property real d: swatch.hovered ? Kirigami.Units.gridUnit * 0.9 : Kirigami.Units.gridUnit * 0.75
                                    width: d
                                    height: d
                                    radius: d / 2
                                    color: swatch.modelData
                                    border.width: 1
                                    border.color: Qt.rgba(0, 0, 0, 0.25)

                                    Behavior on width {
                                        NumberAnimation { duration: Kirigami.Units.shortDuration }
                                    }
                                    Behavior on height {
                                        NumberAnimation { duration: Kirigami.Units.shortDuration }
                                    }
                                }
                                // the current one: a ring around it
                                Rectangle {
                                    anchors.centerIn: parent
                                    visible: swatch.on
                                    width: Kirigami.Units.gridUnit * 1.15
                                    height: width
                                    radius: width / 2
                                    color: "transparent"
                                    border.width: 1.5
                                    border.color: Kirigami.Theme.textColor
                                }
                            }
                        }
                    }
                }
            }
        }

        // fine, medium, bold
        FormatButton {
            id: thicknessButton
            objectName: "thicknessButton"
            visible: bar.drawing && bar.drawing.tool !== Drawing.Select
            ink: bar.ink
            on: thicknessPopup.opened
            toolTip: "Thickness"
            onPressed: bar.touched()
            onClicked: thicknessPopup.opened ? thicknessPopup.close() : thicknessPopup.open()

            Rectangle {
                anchors.centerIn: parent
                readonly property real d: bar.dotSize(bar.drawing ? bar.drawing.thickness : 1)
                width: d
                height: d
                radius: d / 2
                color: bar.inks ? bar.drawing.color : "transparent"
                border.width: bar.inks ? 0 : 1.2
                border.color: bar.ink
            }

            Choices {
                id: thicknessPopup
                objectName: "thicknessPopup"
                x: -padding
                onClosed: bar.touched()

                contentItem: Row {
                    spacing: Math.round(Kirigami.Units.smallSpacing / 2)
                    Repeater {
                        model: 3
                        delegate: QQC2.AbstractButton {
                            id: choice
                            required property int index
                            objectName: "thickness" + index
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: true
                            width: Math.round(Kirigami.Units.gridUnit * 1.3)
                            height: width
                            readonly property bool on: bar.drawing && bar.drawing.thickness === index
                            onClicked: {
                                bar.drawing.thickness = index;
                                thicknessPopup.close();
                            }
                            QQC2.ToolTip.visible: hovered
                            QQC2.ToolTip.text: ["Fine", "Medium", "Bold"][index]
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                            background: Rectangle {
                                radius: Kirigami.Units.cornerRadius
                                color: Kirigami.Theme.textColor
                                opacity: choice.on ? 0.16 : choice.hovered ? 0.08 : 0
                            }
                            contentItem: Item {
                                Rectangle {
                                    anchors.centerIn: parent
                                    readonly property real d: bar.dotSize(choice.index)
                                    width: d
                                    height: d
                                    radius: d / 2
                                    color: bar.inks ? bar.drawing.color : "transparent"
                                    border.width: bar.inks ? 0 : 1.2
                                    border.color: Kirigami.Theme.textColor
                                }
                            }
                        }
                    }
                }
            }
        }

        FormatButton {
            objectName: "deleteSelection"
            visible: bar.drawing && bar.drawing.hasSelection
            iconName: "edit-delete"
            ink: bar.ink
            toolTip: "Delete (Del)"
            onPressed: bar.touched()
            onClicked: bar.drawing.deleteSelection()
        }

        Separator {
            ink: bar.ink
        }

        FormatButton {
            objectName: "undoDrawing"
            iconName: "edit-undo"
            ink: bar.ink
            enabled: bar.drawing && bar.drawing.canUndo
            opacity: enabled ? 1 : 0.35
            toolTip: "Undo (Ctrl+Z)"
            onPressed: bar.touched()
            onClicked: bar.drawing.undo()
        }
        FormatButton {
            objectName: "redoDrawing"
            iconName: "edit-redo"
            ink: bar.ink
            enabled: bar.drawing && bar.drawing.canRedo
            opacity: enabled ? 1 : 0.35
            toolTip: "Redo (Ctrl+Shift+Z)"
            onPressed: bar.touched()
            onClicked: bar.drawing.redo()
        }
    }
}
