import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Window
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

    // --- kept in front of the windows -------------------------------------------
    // The same note, in a window of its own in the shell's top layer (full-
    // screen windows still cover it). Pinning only brings it to the front: it
    // stays where it is, and stays where it was moved when unpinned.
    function pin(card) {
        const p = card.mapToItem(null, 0, 0);
        const w = card.Window.window;
        noteDoc.save();
        Plasmoid.configuration.pinnedScreen = w && w.screen ? w.screen.name : "";
        Plasmoid.configuration.pinnedX = Math.round(p.x);
        Plasmoid.configuration.pinnedY = Math.round(p.y);
        Plasmoid.configuration.pinnedWidth = Math.round(card.width);
        Plasmoid.configuration.pinnedHeight = Math.round(card.height);
        Plasmoid.configuration.pinned = true;
    }
    function unpin() {
        noteDoc.save();
        if (root.fullRepresentationItem)
            root.fullRepresentationItem.placeAt(Plasmoid.configuration.pinnedX, Plasmoid.configuration.pinnedY,
                                                Plasmoid.configuration.pinnedWidth, Plasmoid.configuration.pinnedHeight);
        Plasmoid.configuration.pinned = false;
    }

    Loader {
        active: Plasmoid.configuration.pinned
        sourceComponent: Window {
            id: front
            color: "transparent"
            flags: Qt.FramelessWindowHint
            title: "Smooth Sticky Note"
            visible: false

            function takeMouse() {
                Placement.setInputArea(front, frontCard.inputRects);
            }

            NoteCard {
                id: frontCard
                objectName: "frontCard"
                floating: true
                note: noteDoc
                x: Plasmoid.configuration.pinnedX
                y: Plasmoid.configuration.pinnedY
                width: Math.max(Kirigami.Units.gridUnit * 7, Plasmoid.configuration.pinnedWidth)
                height: Math.max(Kirigami.Units.gridUnit * 5, Plasmoid.configuration.pinnedHeight)
                createError: root.createError
                renameError: root.renameError
                onRetryCreate: root.ensureNote()
                onOpenNote: fileName => root.openNote(fileName)
                onNewNote: root.newNote()
                onRename: title => root.rename(title)
                onDismissRenameError: root.renameError = ""
                onTogglePin: root.unpin()
                onInputRectsChanged: front.takeMouse()
                onPlaced: {
                    Plasmoid.configuration.pinnedX = Math.round(x);
                    Plasmoid.configuration.pinnedY = Math.round(y);
                    Plasmoid.configuration.pinnedWidth = Math.round(width);
                    Plasmoid.configuration.pinnedHeight = Math.round(height);
                }
            }

            Component.onCompleted: {
                Placement.keepOnTop(front, Plasmoid.configuration.pinnedScreen);
                visible = true;
                takeMouse();
            }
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
        // while kept in front, the note is shown there instead
        visible: !Plasmoid.configuration.pinned
        onTogglePin: root.pin(this)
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
