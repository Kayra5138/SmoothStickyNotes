import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The bar under the note while drawing: the way back to writing, the tools,
// the current tool's color and thickness (each opens its choices), undo, and
// erasing everything. On a narrow note it takes a second row.
Item {
    id: bar

    property Drawing drawing
    property color ink

    signal done()
    // a button is pressed: the drawing should have the keys back
    signal touched()

    // open choices, for a note kept in front (its window takes the mouse only there)
    readonly property alias inkPopup: inkPopup
    readonly property alias thicknessPopup: thicknessPopup
    readonly property alias clearPopup: clearPopup

    readonly property bool inks: drawing && (drawing.tool === Drawing.Pen || drawing.tool === Drawing.Brush || drawing.tool === Drawing.Marker)
    readonly property var colors: !drawing ? [] : drawing.tool === Drawing.Marker
        ? ["#f5c400", "#ff8fab", "#69db7c", "#74c0fc", "#b197fc"]
        : [bar.ink, "#e5484d", "#f08c00", "#2f9e44", "#1c7ed6", "#7048e8"]
    // a dot as thick as the tool draws, for the thickness choices
    function dotSize(thickness) {
        return [0.22, 0.38, 0.6][thickness] * Kirigami.Units.gridUnit;
    }

    implicitHeight: row.implicitHeight + Kirigami.Units.smallSpacing * 2
    clip: true

    // (inline components can't see this file's ids: what they need comes in)
    component Separator: Item {
        required property color ink
        width: Kirigami.Units.smallSpacing * 2 + 1
        height: Math.round(Kirigami.Units.gridUnit * 1.2)
        Rectangle {
            anchors.centerIn: parent
            width: 1
            height: Kirigami.Units.gridUnit
            color: Qt.rgba(parent.ink.r, parent.ink.g, parent.ink.b, 0.2)
        }
    }

    component ToolButton: FormatButton {
        required property Drawing drawing
        required property int tool
        signal touched()
        on: drawing && drawing.tool === tool
        onPressed: touched()
        onClicked: drawing.tool = tool
    }

    // A color to pick; the current one wears a ring
    component Swatch: QQC2.AbstractButton {
        id: swatch
        property color swatchColor
        property bool on: false
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        width: Math.round(Kirigami.Units.gridUnit * 1.3)
        height: width

        contentItem: Item {
            Rectangle {
                anchors.centerIn: parent
                readonly property real d: swatch.hovered ? Kirigami.Units.gridUnit * 0.9 : Kirigami.Units.gridUnit * 0.75
                width: d
                height: d
                radius: d / 2
                color: swatch.swatchColor
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.25)

                Behavior on width {
                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                }
                Behavior on height {
                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                }
            }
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

    // The choices, over the bar
    component Choices: QQC2.Popup {
        y: -height - Kirigami.Units.smallSpacing
        // kept inside the window, however wide it grows
        margins: Kirigami.Units.smallSpacing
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

    Flow {
        id: row
        x: Kirigami.Units.smallSpacing
        y: Kirigami.Units.smallSpacing
        width: parent.width - Kirigami.Units.smallSpacing * 2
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
            objectName: "brushTool"
            tool: Drawing.Brush
            iconName: "draw-calligraphic"
            toolTip: "Brush: thicker as you slow down, or press harder with a pen tablet"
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
                onAboutToShow: {
                    more.checked = false;
                    picker.show(bar.drawing.color);
                }
                onClosed: bar.touched()

                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Row {
                        spacing: Math.round(Kirigami.Units.smallSpacing / 2)
                        Repeater {
                            // by count: the buttons stay while the colors change with the paper
                            model: bar.colors.length
                            delegate: Swatch {
                                required property int index
                                objectName: "inkSwatch" + index
                                swatchColor: bar.colors[index] ?? "transparent"
                                on: bar.drawing && Qt.colorEqual(bar.drawing.color, swatchColor)
                                onClicked: {
                                    bar.drawing.color = swatchColor;
                                    inkPopup.close();
                                }
                            }
                        }
                        // a color picked below, while it is the current one
                        Swatch {
                            objectName: "customSwatch"
                            visible: bar.drawing && !bar.colors.some(c => Qt.colorEqual(c, bar.drawing.color))
                            swatchColor: bar.drawing ? bar.drawing.color : "transparent"
                            on: true
                            onClicked: inkPopup.close()
                        }
                        QQC2.AbstractButton {
                            id: more
                            objectName: "moreColors"
                            checkable: true
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: true
                            width: Math.round(Kirigami.Units.gridUnit * 1.3)
                            height: width
                            QQC2.ToolTip.visible: hovered
                            QQC2.ToolTip.text: "More colors"
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                            background: Rectangle {
                                radius: Kirigami.Units.cornerRadius
                                color: Kirigami.Theme.textColor
                                opacity: more.checked ? 0.16 : more.hovered ? 0.08 : 0
                            }
                            contentItem: Kirigami.Icon {
                                source: "color-picker"
                                implicitWidth: Kirigami.Units.iconSizes.small
                                implicitHeight: implicitWidth
                            }
                        }
                    }

                    ColorPicker {
                        id: picker
                        objectName: "colorPicker"
                        visible: more.checked
                        Layout.alignment: Qt.AlignHCenter
                        onPicked: c => bar.drawing.color = c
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

        // everything, after asking
        FormatButton {
            objectName: "clearDrawing"
            visible: bar.drawing && !bar.drawing.empty
            iconName: "edit-clear-all"
            ink: bar.ink
            on: clearPopup.opened
            toolTip: "Erase everything"
            onPressed: bar.touched()
            onClicked: clearPopup.opened ? clearPopup.close() : clearPopup.open()

            Choices {
                id: clearPopup
                objectName: "clearPopup"
                x: Math.min(0, parent.width - width)
                padding: Kirigami.Units.smallSpacing * 2
                onClosed: bar.touched()

                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing * 2
                    QQC2.Label {
                        text: "Erase the whole drawing?"
                    }
                    QQC2.Button {
                        objectName: "confirmClear"
                        focusPolicy: Qt.NoFocus
                        icon.name: "edit-clear-all"
                        text: "Erase"
                        onClicked: {
                            bar.drawing.clear();
                            clearPopup.close();
                        }
                    }
                }
            }
        }
    }
}
