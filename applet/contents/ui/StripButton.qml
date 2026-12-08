import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A small icon button on the note's top strip, drawn in the note's ink so it
// reads on any paper color. Fades in with the rest of the strip.
QQC2.AbstractButton {
    id: button

    property string iconName
    property color ink
    property bool shown
    property string toolTip
    property bool on: false // lit (e.g. the pin while the note is kept on top)

    Layout.preferredWidth: Kirigami.Units.gridUnit
    Layout.preferredHeight: Kirigami.Units.gridUnit
    hoverEnabled: true
    opacity: shown ? 1 : 0

    Behavior on opacity {
        NumberAnimation { duration: Kirigami.Units.shortDuration }
    }

    QQC2.ToolTip.visible: hovered && toolTip !== ""
    QQC2.ToolTip.text: toolTip
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    background: Rectangle {
        radius: Kirigami.Units.cornerRadius
        color: Qt.rgba(button.ink.r, button.ink.g, button.ink.b, button.on ? 0.16 : 0)
    }

    contentItem: Kirigami.Icon {
        source: button.iconName
        isMask: true
        color: button.ink
        opacity: button.hovered || button.on ? 0.95 : 0.6
        implicitWidth: Kirigami.Units.iconSizes.small
        implicitHeight: Kirigami.Units.iconSizes.small
    }
}
