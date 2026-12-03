import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami

// One thing drawn over (or under) the text, where the editor says: a
// checkbox, a bullet or number, a quote's bar, a code line's background.
Item {
    id: deco

    required property var model
    property color ink
    property color paper // the tick on a filled checkbox
    property real offsetX
    property real offsetY

    signal toggle(int block)

    readonly property string kind: model.kind
    x: offsetX + model.x
    y: offsetY + model.y
    width: model.width
    height: model.height
    // bars and backgrounds go under the text
    z: kind === "quote" || kind === "code" ? -1 : 1

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    // --- checkbox --------------------------------------------------------------
    Rectangle {
        id: box
        objectName: "taskBox"
        visible: deco.kind === "task"
        readonly property real size: Math.round(Kirigami.Units.gridUnit * 0.8)
        readonly property bool checked: deco.model.checked === true
        anchors.verticalCenter: parent.verticalCenter
        x: (parent.width - size) / 2 - Kirigami.Units.smallSpacing / 2
        width: size
        height: size
        radius: Math.round(size * 0.28)
        color: checked ? deco.withAlpha(deco.ink, 0.7) : (boxArea.containsMouse ? deco.withAlpha(deco.ink, 0.1) : "transparent")
        border.width: Math.max(1, Math.round(size / 11))
        border.color: deco.withAlpha(deco.ink, checked ? 0 : (boxArea.containsMouse ? 0.8 : 0.5))

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.shortDuration }
        }

        Shape {
            anchors.fill: parent
            visible: box.checked
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: deco.paper
                strokeWidth: Math.max(1.5, box.size * 0.13)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                startX: box.size * 0.25
                startY: box.size * 0.52
                PathLine { x: box.size * 0.43; y: box.size * 0.70 }
                PathLine { x: box.size * 0.76; y: box.size * 0.31 }
            }
        }
    }
    // a bigger target than the box
    MouseArea {
        id: boxArea
        visible: deco.kind === "task"
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: deco.toggle(deco.model.block)
    }

    // --- bullet or number ------------------------------------------------------
    Text {
        visible: deco.kind === "bullet"
        anchors.verticalCenter: parent.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: Kirigami.Units.smallSpacing * 1.5
        text: deco.model.label ?? ""
        font: Kirigami.Theme.defaultFont
        color: deco.withAlpha(deco.ink, 0.6)
    }

    // --- quote bar, code background --------------------------------------------
    Rectangle {
        visible: deco.kind === "quote"
        anchors.fill: parent
        radius: width / 2
        color: deco.withAlpha(deco.ink, 0.3)
    }
    Rectangle {
        visible: deco.kind === "code"
        anchors.fill: parent
        color: deco.withAlpha(deco.ink, 0.06)
    }
}
