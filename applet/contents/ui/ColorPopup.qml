import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// A row of color swatches; the current one wears a ring.
QQC2.Popup {
    id: popup

    property var names: []
    property string current
    property var swatchColor: name => "transparent"
    signal picked(string name)

    padding: Kirigami.Units.smallSpacing * 2

    contentItem: Row {
        spacing: Kirigami.Units.smallSpacing * 2

        Repeater {
            model: popup.names

            delegate: QQC2.AbstractButton {
                id: swatch
                required property string modelData
                readonly property int size: Math.round(Kirigami.Units.gridUnit * 1.1)
                width: size
                height: size
                hoverEnabled: true
                onClicked: popup.picked(modelData)

                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: modelData.charAt(0).toUpperCase() + modelData.slice(1)
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                contentItem: Item {
                    // selection ring
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: "transparent"
                        border.width: 2
                        border.color: Kirigami.Theme.highlightColor
                        visible: swatch.modelData === popup.current
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        readonly property real d: swatch.size - (swatch.hovered ? 4 : 6)
                        width: d
                        height: d
                        radius: d / 2
                        color: popup.swatchColor(swatch.modelData)
                        border.width: 1
                        border.color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.25)

                        Behavior on width {
                            NumberAnimation { duration: Kirigami.Units.shortDuration }
                        }
                        Behavior on height {
                            NumberAnimation { duration: Kirigami.Units.shortDuration }
                        }
                    }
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
