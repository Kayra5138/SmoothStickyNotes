import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import StickyNotes.Core

// One sticky note on the desktop. The note is a Markdown file in the shared
// notes folder; this widget only remembers which file (noteFile), Plasma
// remembers where the widget sits and how big it is.
PlasmoidItem {
    id: root

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Plasmoid.icon: "knotes"
    preferredRepresentation: fullRepresentation

    property string createError: ""

    NoteFile {
        id: noteDoc
        folder: NoteStore.folder
        fileName: Plasmoid.configuration.noteFile
    }

    // A new widget gets a new note file
    function ensureNote() {
        if (Plasmoid.configuration.noteFile)
            return;
        const name = NoteStore.createNote("glass");
        if (name === "") {
            createError = NoteStore.lastError;
            return;
        }
        createError = "";
        Plasmoid.configuration.noteFile = name;
    }
    Component.onCompleted: ensureNote()

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: "Open Notes Folder"
            icon.name: "folder-open"
            onTriggered: Qt.openUrlExternally("file://" + NoteStore.folder)
        }
    ]

    fullRepresentation: NoteCard {
        note: noteDoc
        createError: root.createError
        onRetryCreate: root.ensureNote()

        Layout.minimumWidth: Kirigami.Units.gridUnit * 7
        Layout.minimumHeight: Kirigami.Units.gridUnit * 5
        Layout.preferredWidth: Kirigami.Units.gridUnit * 15
        Layout.preferredHeight: Kirigami.Units.gridUnit * 13
    }
}
