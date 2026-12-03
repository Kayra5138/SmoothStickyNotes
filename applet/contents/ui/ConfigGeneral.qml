import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core

// The notes folder is shared by every sticky note (~/.config/stickynotesrc),
// so it is saved through NoteStore rather than as this widget's own setting.
Kirigami.FormLayout {
    id: page

    property string cfg_noteFile
    property string cfg_noteFileDefault

    signal configurationChanged()

    function saveConfig() {
        NoteStore.folder = folderField.text;
    }

    RowLayout {
        Kirigami.FormData.label: "Notes folder:"
        Layout.fillWidth: true

        QQC2.TextField {
            id: folderField
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 18
            text: NoteStore.folder
            onTextEdited: page.configurationChanged()
        }
        QQC2.Button {
            icon.name: "document-open-folder"
            text: "Browse…"
            onClicked: folderDialog.open()
        }
    }

    QQC2.Label {
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 24
        wrapMode: Text.Wrap
        font: Kirigami.Theme.smallFont
        opacity: 0.7
        text: "Shared by all sticky notes. Existing note files are not moved: notes whose file is not in the new folder will say so."
    }

    Item {
        Kirigami.FormData.isSection: true
    }

    QQC2.Label {
        Kirigami.FormData.label: "This note:"
        text: page.cfg_noteFile !== "" ? page.cfg_noteFile : "—"
        textFormat: Text.PlainText
    }

    FolderDialog {
        id: folderDialog
        title: "Choose the notes folder"
        currentFolder: "file://" + NoteStore.toLocalPath(folderField.text)
        onAccepted: {
            folderField.text = NoteStore.toLocalPath(selectedFolder.toString());
            page.configurationChanged();
        }
    }
}
