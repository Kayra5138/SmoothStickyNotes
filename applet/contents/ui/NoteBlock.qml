import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami

// One block of the formatted view: a heading, a task with its checkbox, a
// bullet, or a run of other Markdown. Clicking the text starts editing at the
// end of the block; clicking a checkbox ticks it right here.
Item {
    id: block
    objectName: "block"

    required property var modelData
    property color ink
    property color accent
    property color checkInk // the tick on a filled checkbox

    signal toggle(int line)
    signal edit(int offset)

    readonly property string type: modelData.type
    readonly property bool isTask: type === "task"
    readonly property bool checked: isTask && modelData.checked
    readonly property bool hasMarker: isTask || type === "bullet"
    readonly property bool isQuote: type === "quote"
    readonly property bool isAttachment: type === "image" || type === "audio" || type === "file"
    readonly property real headingScale: type !== "heading" ? 1 : modelData.level === 1 ? 1.3 : modelData.level === 2 ? 1.15 : 1.0
    readonly property real topGap: modelData.gap ? Kirigami.Units.largeSpacing : (type === "heading" && modelData.line > 0 ? Kirigami.Units.smallSpacing : 0)
    readonly property real lineHeight: metrics.height
    readonly property real markerWidth: !hasMarker ? 0 : Math.max(Math.round(Kirigami.Units.gridUnit * 1.2), bulletText.implicitWidth + Kirigami.Units.smallSpacing * 2)

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    // Attachments get a little air above and below
    readonly property real attachmentPad: isAttachment ? Kirigami.Units.smallSpacing : 0
    implicitHeight: topGap + (isAttachment ? attachment.implicitHeight + attachmentPad * 2 : Math.max(content.implicitHeight, lineHeight))

    FontMetrics {
        id: metrics
        font: content.font
    }

    // Text: links open, anything else starts editing
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: content.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor
        onClicked: mouse => {
            const p = mapToItem(content, mouse.x, mouse.y);
            const link = content.linkAt(p.x, p.y);
            if (link !== "")
                Qt.openUrlExternally(link);
            else
                block.edit(block.modelData.endOffset);
        }
    }

    Item {
        id: marker
        visible: block.hasMarker
        x: block.modelData.indent ? block.modelData.indent * Kirigami.Units.gridUnit : 0
        y: block.topGap
        width: block.markerWidth
        height: block.lineHeight

        Text {
            id: bulletText
            visible: block.type === "bullet"
            anchors.verticalCenter: parent.verticalCenter
            x: (parent.width - width) / 2 - Kirigami.Units.smallSpacing / 2
            text: block.type === "bullet" ? block.modelData.marker : ""
            font: content.font
            color: block.withAlpha(block.ink, 0.55)
        }

        Rectangle {
            id: box
            visible: block.isTask
            readonly property real size: Math.round(block.lineHeight * 0.78)
            anchors.verticalCenter: parent.verticalCenter
            x: (parent.width - size) / 2 - Kirigami.Units.smallSpacing / 2
            width: size
            height: size
            radius: Math.round(size * 0.28)
            color: block.checked ? block.withAlpha(block.ink, 0.7) : (boxArea.containsMouse ? block.withAlpha(block.ink, 0.1) : "transparent")
            border.width: Math.max(1, Math.round(size / 11))
            border.color: block.withAlpha(block.ink, block.checked ? 0 : (boxArea.containsMouse ? 0.8 : 0.5))

            Behavior on color {
                ColorAnimation { duration: Kirigami.Units.shortDuration }
            }

            Shape {
                anchors.fill: parent
                visible: block.checked
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: block.checkInk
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

        // A bigger target than the box itself
        MouseArea {
            id: boxArea
            objectName: "taskBox"
            enabled: block.isTask
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: block.toggle(block.modelData.line)
        }
    }

    // A quote's bar
    Rectangle {
        visible: block.isQuote
        y: block.topGap
        width: Math.max(2, Math.round(Kirigami.Units.smallSpacing * 0.75))
        height: content.height
        radius: width / 2
        color: block.withAlpha(block.ink, 0.3)
    }

    // A picture, a voice note or a file, on its own line
    Loader {
        id: attachment
        active: block.isAttachment
        y: block.topGap + block.attachmentPad
        width: block.width
        sourceComponent: block.type === "image" ? imageEmbed : block.type === "audio" ? audioEmbed : fileEmbed
    }
    Component {
        id: imageEmbed
        EmbedImage {
            target: block.modelData.target
            requestedWidth: block.modelData.width
            ink: block.ink
        }
    }
    Component {
        id: audioEmbed
        EmbedAudio {
            target: block.modelData.target
            ink: block.ink
        }
    }
    Component {
        id: fileEmbed
        EmbedFile {
            target: block.modelData.target
            ink: block.ink
        }
    }

    Text {
        id: content
        visible: !block.isAttachment
        x: marker.x + block.markerWidth + (block.isQuote ? Math.round(Kirigami.Units.gridUnit * 0.7) : 0)
        y: block.topGap
        width: block.width - x
        textFormat: Text.MarkdownText
        text: block.modelData.markdown ?? ""
        wrapMode: Text.Wrap
        color: block.checked ? block.withAlpha(block.ink, 0.5) : (block.isQuote ? block.withAlpha(block.ink, 0.75) : block.ink)
        linkColor: block.accent
        font.family: Kirigami.Theme.defaultFont.family
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * block.headingScale
        font.weight: block.type === "heading" ? Font.DemiBold : Font.Normal
        font.strikeout: block.checked

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.shortDuration }
        }
    }
}
