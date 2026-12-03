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
    property string renameError: ""

    NoteFile {
        id: noteDoc
        folder: NoteStore.folder
        fileName: Plasmoid.configuration.noteFile
    }

    // A new widget gets a new note file
    function ensureNote() {
        if (Plasmoid.configuration.noteFile)
            return;
        newNote();
    }
    Component.onCompleted: ensureNote()

    function newNote() {
        const name = NoteStore.createNote("glass");
        if (name === "") {
            createError = NoteStore.lastError;
            return;
        }
        createError = "";
        openNote(name);
    }

    function openNote(fileName) {
        noteDoc.save();
        Plasmoid.configuration.noteFile = fileName;
    }

    function rename(title) {
        noteDoc.save();
        if (NoteStore.renameNote(noteDoc.fileName, title) === "")
            renameError = NoteStore.lastError;
        else
            renameError = "";
    }

    // Renamed here or in another widget showing the same note: follow it
    Connections {
        target: NoteStore
        function onNoteRenamed(oldFileName, newFileName) {
            if (Plasmoid.configuration.noteFile === oldFileName)
                Plasmoid.configuration.noteFile = newFileName;
        }
    }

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
        renameError: root.renameError
        onRetryCreate: root.ensureNote()
        onOpenNote: fileName => root.openNote(fileName)
        onNewNote: root.newNote()
        onRename: title => root.rename(title)
        onDismissRenameError: root.renameError = ""

        Layout.minimumWidth: Kirigami.Units.gridUnit * 7
        Layout.minimumHeight: Kirigami.Units.gridUnit * 5
        Layout.preferredWidth: Kirigami.Units.gridUnit * 15
        Layout.preferredHeight: Kirigami.Units.gridUnit * 13
    }
}
