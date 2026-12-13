import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Any color: saturation and brightness on a square, the hue on a strip, or
// its #rrggbb. Picks as it moves, so the color shows at once.
ColumnLayout {
    id: picker

    signal picked(color color)

    property real hue: 0
    property real saturation: 1
    property real brightness: 1
    readonly property color current: Qt.hsva(hue, saturation, brightness, 1)

    // Starts from this color (a grey keeps the hue it had)
    function show(c) {
        if (c.hsvHue >= 0)
            hue = c.hsvHue;
        saturation = c.hsvSaturation;
        brightness = c.hsvValue;
        hex.text = c.toString().slice(1, 7);
    }
    function pick() {
        hex.text = current.toString().slice(1, 7);
        picked(current);
    }

    spacing: Kirigami.Units.smallSpacing
    readonly property real side: Kirigami.Units.gridUnit * 10

    // saturation → across, brightness → down
    Item {
        Layout.preferredWidth: picker.side
        Layout.preferredHeight: Math.round(picker.side * 0.6)

        Rectangle {
            id: square
            anchors.fill: parent
            radius: Kirigami.Units.cornerRadius
            color: Qt.hsva(picker.hue, 1, 1, 1)
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    GradientStop { position: 0; color: "#00000000" }
                    GradientStop { position: 1; color: "black" }
                }
            }
        }
        Rectangle {
            x: picker.saturation * square.width - width / 2
            y: (1 - picker.brightness) * square.height - height / 2
            width: Kirigami.Units.gridUnit * 0.7
            height: width
            radius: width / 2
            color: picker.current
            border.width: 2
            border.color: "white"
            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                radius: width / 2
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.4)
            }
        }
        MouseArea {
            objectName: "pickerSquare"
            anchors.fill: parent
            preventStealing: true
            function at(mouse) {
                picker.saturation = Math.max(0, Math.min(1, mouse.x / width));
                picker.brightness = 1 - Math.max(0, Math.min(1, mouse.y / height));
                picker.pick();
            }
            onPressed: mouse => at(mouse)
            onPositionChanged: mouse => at(mouse)
        }
    }

    // the hue
    Item {
        Layout.preferredWidth: picker.side
        Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 0.75)

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0 / 6; color: "#ff0000" }
                GradientStop { position: 1 / 6; color: "#ffff00" }
                GradientStop { position: 2 / 6; color: "#00ff00" }
                GradientStop { position: 3 / 6; color: "#00ffff" }
                GradientStop { position: 4 / 6; color: "#0000ff" }
                GradientStop { position: 5 / 6; color: "#ff00ff" }
                GradientStop { position: 6 / 6; color: "#ff0000" }
            }
        }
        Rectangle {
            x: picker.hue * parent.width - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: parent.height + 4
            height: width
            radius: width / 2
            color: Qt.hsva(picker.hue, 1, 1, 1)
            border.width: 2
            border.color: "white"
        }
        MouseArea {
            objectName: "pickerHue"
            anchors.fill: parent
            anchors.margins: -4
            preventStealing: true
            function at(mouse) {
                picker.hue = Math.max(0, Math.min(0.999, (mouse.x - 4) / (width - 8)));
                picker.pick();
            }
            onPressed: mouse => at(mouse)
            onPositionChanged: mouse => at(mouse)
        }
    }

    RowLayout {
        Layout.preferredWidth: picker.side
        spacing: Kirigami.Units.smallSpacing

        Rectangle {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 1.2
            Layout.preferredHeight: Layout.preferredWidth
            radius: width / 2
            color: picker.current
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.25)
        }
        QQC2.Label {
            text: "#"
            opacity: 0.7
        }
        QQC2.TextField {
            id: hex
            objectName: "pickerHex"
            Layout.fillWidth: true
            font.family: "monospace"
            maximumLength: 6
            validator: RegularExpressionValidator {
                regularExpression: /[0-9a-fA-F]{0,6}/
            }
            onTextEdited: {
                if (text.length === 6) {
                    const n = i => parseInt(text.slice(i, i + 2), 16) / 255;
                    const c = Qt.rgba(n(0), n(2), n(4), 1);
                    picker.show(c);
                    picker.picked(c);
                }
            }
        }
    }
}
