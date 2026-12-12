import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Shown instead of the note when it cannot load. Most often the widget's
// native part is missing: "Get New Widgets" installs only these QML files.
Item {
    id: missing

    // Why the note did not load (the QML engine's words)
    property string reason: ""
    readonly property bool coreMissing: reason.indexOf("StickyNotes.Core") !== -1
    readonly property string installUrl: "https://codeberg.org/Kayra5138/SmoothStickyNotes#install"

    readonly property color themeBackground: Kirigami.Theme.backgroundColor

    Rectangle {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.smallSpacing
        radius: Kirigami.Units.cornerRadius * 2
        color: Qt.rgba(missing.themeBackground.r, missing.themeBackground.g, missing.themeBackground.b, 0.82)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.10)

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Math.round(Kirigami.Units.gridUnit * 0.75)
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                wrapMode: Text.Wrap
                text: missing.coreMissing ? "One more part to install" : "This note could not load"
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                opacity: 0.8
                text: missing.coreMissing
                      ? "Smooth Sticky Notes has a native part that “Get New Widgets” cannot install. Install the package for your system, then restart Plasma."
                      : missing.reason
            }
            QQC2.Button {
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: missing.coreMissing
                icon.name: "internet-services"
                text: "How to Install"
                onClicked: Qt.openUrlExternally(missing.installUrl)
            }
            Item {
                Layout.fillHeight: true
            }
        }
    }
}
