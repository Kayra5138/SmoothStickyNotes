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

    contentItem: Kirigami.Icon {
        source: button.iconName
        isMask: true
        color: button.ink
        opacity: button.hovered ? 0.95 : 0.6
        implicitWidth: Kirigami.Units.iconSizes.small
        implicitHeight: Kirigami.Units.iconSizes.small
    }
}
