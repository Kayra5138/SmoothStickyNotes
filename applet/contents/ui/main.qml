import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

// The widget. The note itself (Note.qml) needs the native part,
// StickyNotes.Core; this file does not, so a widget installed without it
// (from "Get New Widgets") can say so instead of failing to load.
PlasmoidItem {
    id: root

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Plasmoid.icon: "knotes"
    preferredRepresentation: fullRepresentation

    readonly property Component note: Qt.createComponent("Note.qml")
    readonly property bool loads: note.status === Component.Ready

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: "Open Notes Folder"
            icon.name: "folder-open"
            visible: root.loads
            onTriggered: {
                const n = root.fullRepresentationItem ? root.fullRepresentationItem.item : null;
                if (n)
                    Qt.openUrlExternally("file://" + n.notesFolder);
            }
        }
    ]

    fullRepresentation: Loader {
        sourceComponent: root.loads ? root.note : missingCard
        // Plasma moves this into the desktop's box after it is made
        onParentChanged: if (item && item.findDesktop) item.findDesktop()

        Layout.minimumWidth: Kirigami.Units.gridUnit * 7
        Layout.minimumHeight: Kirigami.Units.gridUnit * 5
        Layout.preferredWidth: Kirigami.Units.gridUnit * 15
        Layout.preferredHeight: Kirigami.Units.gridUnit * 13

        Component {
            id: missingCard
            MissingCore {
                reason: root.note.errorString()
            }
        }
    }
}
