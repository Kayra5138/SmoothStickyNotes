import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A quiet line in place of an attachment that isn't there (yet)
RowLayout {
    property color ink
    property alias text: label.text

    spacing: Kirigami.Units.smallSpacing
    opacity: 0.6

    Kirigami.Icon {
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Kirigami.Units.iconSizes.small
        source: "image-missing"
        isMask: true
        color: parent.ink
    }
    Text {
        id: label
        Layout.fillWidth: true
        elide: Text.ElideMiddle
        font: Kirigami.Theme.smallFont
        color: parent.ink
    }
}
