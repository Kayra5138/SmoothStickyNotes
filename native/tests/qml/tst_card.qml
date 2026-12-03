import QtQuick
import QtTest
import StickyNotes.Core
import "../../../applet/contents/ui" as UI
import "../../../applet/contents/ui/Time.js" as Time

// The note card driven with real mouse and key events, on a scratch folder
// (run-qml-tests.sh points the notes folder there).
Item {
    id: root
    width: 420
    height: 480

    NoteFile {
        id: note
        folder: NoteStore.folder
        saveDelay: 50
    }

    UI.NoteCard {
        id: card
        anchors.fill: parent
        note: note
        onNewNote: note.fileName = NoteStore.createNote("glass")
        onOpenNote: fileName => note.fileName = fileName
        // as main.qml does
        onRename: title => {
            note.save();
            if (NoteStore.renameNote(note.fileName, title) === "")
                renameError = NoteStore.lastError;
        }
    }
    Connections {
        target: NoteStore
        function onNoteRenamed(oldFileName, newFileName) {
            if (note.fileName === oldFileName)
                note.fileName = newFileName;
        }
    }

    TestCase {
        name: "NoteCard"
        when: windowShown

        // Every item and popup below card, each once (a Control's
        // contentItem is often among its children too)
        function walk(item, seen, visit) {
            if (!item || seen.indexOf(item) >= 0)
                return;
            seen.push(item);
            visit(item);
            if (item.data)
                for (let i = 0; i < item.data.length; ++i)
                    walk(item.data[i], seen, visit);
            if (item.contentItem)
                walk(item.contentItem, seen, visit);
        }
        function findAll(item, name) {
            const out = [];
            walk(item, [], i => {
                if (i.objectName === name)
                    out.push(i);
            });
            return out;
        }
        function find(item, name) {
            return findAll(item, name)[0] ?? null;
        }
        function blocks() {
            return findAll(card, "block").filter(b => b.visible);
        }

        function init() {
            const name = NoteStore.createNote("yellow");
            verify(name !== "", NoteStore.lastError);
            note.fileName = name;
            note.reload(); // the load is otherwise deferred
            compare(note.status, NoteFile.Ready);
            note.body = "# Groceries\n- [ ] milk\n- [x] bread\n\nCall **mom**";
            note.save();
            if (card.editing)
                keyClick(Qt.Key_Escape);
            tryCompare(card, "editing", false);
            tryVerify(() => blocks().length === 4);
            waitForRendering(card); // let the column place its blocks
        }

        function test_view_shows_blocks() {
            const b = blocks();
            compare(b[0].type, "heading");
            compare(b[1].type, "task");
            compare(b[1].checked, false);
            compare(b[2].checked, true);
            compare(b[3].type, "text");
            verify(b[0].height > b[1].height); // heading is bigger
            verify(b[1].y > b[0].y && b[2].y > b[1].y && b[3].y > b[2].y);
        }

        function test_checkbox_ticks_and_saves() {
            const box = find(blocks()[1], "taskBox");
            mouseClick(box);
            tryVerify(() => note.body.indexOf("- [x] milk") >= 0);
            tryCompare(note, "dirty", false);
            verify(!card.editing);
            tryVerify(() => blocks()[1].checked);
            wait(50); // the old blocks go away
            waitForRendering(card);
            mouseClick(find(blocks()[2], "taskBox"));
            tryVerify(() => note.body.indexOf("- [ ] bread") >= 0);
        }

        function test_click_text_edits_there() {
            mouseClick(blocks()[1], blocks()[1].width - 10, 5);
            tryCompare(card, "editing", true);
            const editor = find(card, "editor");
            verify(editor.activeFocus);
            compare(editor.cursorPosition, "# Groceries\n- [ ] milk".length);
        }

        function test_enter_continues_and_ends_lists() {
            mouseClick(blocks()[1], blocks()[1].width - 10, 5);
            tryCompare(card, "editing", true);
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_E);
            keyClick(Qt.Key_G);
            keyClick(Qt.Key_G);
            keyClick(Qt.Key_S);
            compare(note.body, "# Groceries\n- [ ] milk\n- [ ] eggs\n- [x] bread\n\nCall **mom**");
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Return); // empty item: the list ends there
            compare(note.body, "# Groceries\n- [ ] milk\n- [ ] eggs\n\n- [x] bread\n\nCall **mom**");
            keyClick(Qt.Key_Return, Qt.ShiftModifier); // plain newline
            compare(note.body, "# Groceries\n- [ ] milk\n- [ ] eggs\n\n\n- [x] bread\n\nCall **mom**");
        }

        function test_ctrl_enter_cycles_task() {
            const last = blocks()[3];
            mouseClick(last, 5, 5);
            tryCompare(card, "editing", true);
            keyClick(Qt.Key_Return, Qt.ControlModifier);
            compare(note.body, "# Groceries\n- [ ] milk\n- [x] bread\n\n- [ ] Call **mom**");
            keyClick(Qt.Key_Return, Qt.ControlModifier);
            compare(note.body, "# Groceries\n- [ ] milk\n- [x] bread\n\n- [x] Call **mom**");
        }

        function test_escape_returns_to_view_and_saves() {
            mouseClick(blocks()[3], 5, 5);
            tryCompare(card, "editing", true);
            keyClick(Qt.Key_Exclam);
            verify(note.dirty);
            keyClick(Qt.Key_Escape);
            compare(card.editing, false);
            compare(note.dirty, false);
            tryVerify(() => blocks().length === 4);
        }

        function test_empty_space_edits_at_end() {
            mouseClick(card, card.width / 2, card.height - 20);
            tryCompare(card, "editing", true);
            compare(find(card, "editor").cursorPosition, note.body.length);
        }

        // Regression: loading a note of another color recolors the editor,
        // which must never push the editor's stale text into the note
        function test_colored_note_loads_intact() {
            const name = NoteStore.createNote("pink");
            const writer = Qt.createQmlObject('import StickyNotes.Core; NoteFile {}', root);
            writer.folder = NoteStore.folder;
            writer.fileName = name;
            writer.reload();
            writer.body = "- [ ] keep me";
            verify(writer.save());
            writer.destroy();

            // from a glass note (theme ink) to a pink one (dark ink)
            note.fileName = NoteStore.createNote("glass");
            note.reload();
            wait(50);
            note.fileName = name;
            wait(400);
            compare(note.color, "pink");
            compare(note.body, "- [ ] keep me");
            compare(note.dirty, false);
            mouseClick(blocks()[0], blocks()[0].width - 10, 5);
            tryCompare(card, "editing", true);
            compare(find(card, "editor").text, "- [ ] keep me");
        }

        function test_rename_from_title() {
            const title = findAll(card, "").filter(i => i.toString().indexOf("Label") >= 0 && i.text === NoteStore.titleOf(note.fileName))[0];
            verify(title, "title label");
            mouseClick(title);
            keyClick(Qt.Key_A, Qt.ControlModifier);
            keyClick(Qt.Key_L);
            keyClick(Qt.Key_I);
            keyClick(Qt.Key_S);
            keyClick(Qt.Key_T);
            keyClick(Qt.Key_Return);
            tryCompare(note, "fileName", "list.md");
            tryCompare(note, "status", NoteFile.Ready);
            compare(note.body, "# Groceries\n- [ ] milk\n- [x] bread\n\nCall **mom**");
            compare(card.renameError, "");
            // a taken name is refused and said so
            const other = NoteStore.createNote("glass");
            mouseClick(title);
            keyClick(Qt.Key_A, Qt.ControlModifier);
            for (const ch of NoteStore.titleOf(other))
                keyClick(ch);
            keyClick(Qt.Key_Return);
            verify(card.renameError.indexOf("already") >= 0, card.renameError);
            compare(note.fileName, "list.md");
            card.renameError = "";
        }


        // --- attachments (run-qml-tests.sh makes the vault) ---------------
        readonly property string vault: NoteStore.folder.replace(/\/stickynotes$/, "")
        readonly property string bin: vault.replace(/\/vault$/, "/bin")

        function showBody(text) {
            note.body = text;
            note.save();
            // the new blocks, not the old ones on their way out
            const want = JSON.stringify(card.blocks);
            tryVerify(() => JSON.stringify(blocks().map(b => b.modelData)) === want);
            waitForRendering(card);
        }

        function test_image_shows() {
            showBody("![[red.png]]\ntext under");
            const b = blocks();
            compare(b[0].type, "image");
            const loader = b[0].children.find(c => c.sourceComponent !== undefined && c.active);
            verify(loader && loader.item, "image loaded");
            compare(loader.item.path, vault + "/_ekler/red.png");
            compare(loader.item.shownWidth, 40); // its own size, narrower than the note
            compare(loader.item.implicitHeight, 20);
            verify(b[1].y >= b[0].y + 20);
        }

        function test_missing_attachment_says_so() {
            showBody("![[not-here.png]]");
            const loader = blocks()[0].children.find(c => c.sourceComponent !== undefined && c.active);
            compare(loader.item.path, "");
            compare(loader.item.broken, true);
        }

        function test_audio_plays() {
            if (Vault.resolve("tone.mp3", NoteStore.folder) === "")
                skip("needs ffmpeg");
            showBody("![[tone.mp3]]");
            const player = find(card, "player");
            verify(player);
            player.output = bin + "/fake-play";
            tryVerify(() => player.duration > 900);
            mouseClick(find(card, "playButton"));
            verify(player.playing);
            tryVerify(() => player.position > 100);
            mouseClick(find(card, "playButton"));
            verify(!player.playing);
            verify(!card.editing); // the player is not a place to type
        }

        function test_record_voice_note() {
            const rec = find(card, "recorder");
            rec.program = bin + "/fake-record";
            rec.scratchFolder = vault.replace(/\/vault$/, "/scratch");
            showBody("Shopping");
            mouseClick(find(card, "recordButton"));
            tryVerify(() => rec.recording);
            tryVerify(() => rec.elapsed >= 250);
            mouseClick(find(card, "stopRecording"));
            tryVerify(() => /\n!\[\[Voice note [^\]]+\.mp3\]\]$/.test(note.body), 3000, note.body);
            compare(note.dirty, false);
            const name = note.body.match(/!\[\[(.+)\]\]/)[1];
            verify(Vault.resolve(name, NoteStore.folder).indexOf("/_ekler/") > 0);
            tryVerify(() => blocks().length === 2 && blocks()[1].type === "audio");

            // discarded: nothing added
            mouseClick(find(card, "recordButton"));
            tryVerify(() => rec.recording);
            mouseClick(find(card, "discardRecording"));
            tryVerify(() => !rec.recording);
            wait(100);
            compare(note.body.split("![[").length, 2);
        }

        function test_time_format() {
            compare(Time.format(0), "0:00");
            compare(Time.format(65000), "1:05");
            compare(Time.format(3723000), "1:02:03");
        }

        function test_insert_while_editing() {
            showBody("one\n\ntwo");
            mouseClick(blocks()[0], 5, 5); // the end of "one"
            tryCompare(card, "editing", true);
            card.insertEmbeds(["![[red.png]]"]);
            compare(note.body, "one\n![[red.png]]\n\ntwo");
            keyClick(Qt.Key_Escape);
            compare(note.dirty, false);
        }

        function test_picker_new_note() {
            const before = note.fileName;
            mouseClick(find(card, "notesButton"));
            const list = find(card, "noteList");
            tryVerify(() => list.count >= 1);
            mouseClick(find(card, "newNoteButton"));
            tryVerify(() => note.fileName !== before);
            tryCompare(card, "editing", true);
            keyClick(Qt.Key_H);
            keyClick(Qt.Key_I);
            compare(note.body, "hi");
            keyClick(Qt.Key_Escape);
            compare(note.dirty, false);
        }

        function test_picker_opens_other_note() {
            const first = note.fileName;
            note.fileName = NoteStore.createNote("blue");
            note.reload();
            mouseClick(find(card, "notesButton"));
            const list = find(card, "noteList");
            tryVerify(() => list.count >= 2);
            const row = list.model.indexOf(first);
            verify(row >= 0);
            list.positionViewAtIndex(row, ListView.Contain);
            const item = list.itemAtIndex(row);
            mouseClick(item);
            tryCompare(note, "fileName", first);
            tryCompare(note, "color", "yellow");
        }
    }
}
