import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A button of the format bar: an icon (or a short label) in the note's ink,
// lit when its format is on where the cursor is. It never takes the focus,
// so the text keeps its cursor and selection.
QQC2.AbstractButton {
    id: button

    property string iconName
    property string label
    // how the label itself looks: B bold, I italic, S struck
    property bool labelItalic: false
    property bool labelStrike: false
    property color ink
    property bool on: false
    property string toolTip

    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    implicitWidth: Math.round(Kirigami.Units.gridUnit * 1.2)
    implicitHeight: implicitWidth
    Layout.preferredWidth: implicitWidth
    Layout.preferredHeight: implicitHeight

    QQC2.ToolTip.visible: hovered && toolTip !== ""
    QQC2.ToolTip.text: toolTip
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    background: Rectangle {
        radius: Kirigami.Units.cornerRadius
        color: Qt.rgba(button.ink.r, button.ink.g, button.ink.b, button.on ? 0.16 : button.hovered ? 0.08 : 0)

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.shortDuration }
        }
    }

    contentItem: Item {
        Kirigami.Icon {
            visible: button.iconName !== ""
            anchors.centerIn: parent
            width: Kirigami.Units.iconSizes.small
            height: width
            source: button.iconName
            isMask: true
            color: button.ink
            opacity: button.on || button.hovered ? 1 : 0.7
        }
        Text {
            visible: button.label !== ""
            anchors.centerIn: parent
            text: button.label
            font.family: Kirigami.Theme.defaultFont.family
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            font.weight: Font.Bold
            font.italic: button.labelItalic
            font.strikeout: button.labelStrike
            color: button.ink
            opacity: button.on || button.hovered ? 1 : 0.7
        }
    }
}
