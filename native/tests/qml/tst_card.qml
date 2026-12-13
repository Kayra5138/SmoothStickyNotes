import QtQuick
import QtTest
import org.kde.kirigami as Kirigami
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

    // takes the focus the way the desktop's widget container can
    Item {
        id: stealer
        focus: false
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
        // found once, not kept up as bindings (the card's children aren't bindable)
        property var editor: null
        property var noteEditor: null
        function initTestCase() {
            editor = find(card, "editor");
            noteEditor = find(card, "noteEditor");
        }
        readonly property string vault: NoteStore.folder.replace(/\/stickynotes$/, "")
        readonly property string bin: vault.replace(/\/vault$/, "/bin")
        readonly property string groceries: "# Groceries\n- [ ] milk\n- [x] bread\n\nCall **mom**"

        // Opens a fresh note with this body, as the card shows it
        function show(body, color) {
            const name = NoteStore.createNote(color ?? "yellow");
            verify(name !== "", NoteStore.lastError);
            const writer = Qt.createQmlObject('import StickyNotes.Core; NoteFile {}', root);
            writer.folder = NoteStore.folder;
            writer.fileName = name;
            writer.reload();
            writer.body = body;
            verify(writer.save());
            writer.destroy();
            note.fileName = name;
            note.reload();
            tryVerify(() => noteEditor.markdown() === body);
            waitForRendering(card);
        }
        function boxes() {
            return findAll(card, "taskBox").filter(b => b.visible);
        }
        // Clicks the text at this character
        function clickAt(pos) {
            const r = editor.positionToRectangle(pos);
            mouseClick(editor, r.x + 1, r.y + r.height / 2);
            tryVerify(() => editor.activeFocus);
            editor.cursorPosition = pos; // exactly there
        }
        function typeText(text) {
            for (const ch of text)
                keyClick(ch);
        }
        function saved(body) {
            tryCompare(note, "body", body);
            tryCompare(note, "dirty", false);
        }

        function init() {
            card.stopDrawing();
            if (editor.activeFocus)
                editor.focus = false;
            show(groceries);
        }

        function test_shows_as_it_looks() {
            compare(editor.text, "Groceries\nmilk\nbread\n\nCall mom"); // no markers
            const b = boxes();
            compare(b.length, 2);
            compare(b[0].checked, false);
            compare(b[1].checked, true);
            verify(b[1].mapToItem(card, 0, 0).y > b[0].mapToItem(card, 0, 0).y);
        }

        function test_checkbox_ticks_and_saves() {
            mouseClick(boxes()[0]);
            saved("# Groceries\n- [x] milk\n- [x] bread\n\nCall **mom**");
            tryVerify(() => boxes()[0].checked);
            keyClick(Qt.Key_Z, Qt.ControlModifier); // undo needs focus: it has none
            mouseClick(boxes()[1]);
            saved("# Groceries\n- [x] milk\n- [ ] bread\n\nCall **mom**");
        }

        function test_click_and_type() {
            clickAt(editor.text.indexOf("milk") + 4);
            typeText(" and eggs");
            saved("# Groceries\n- [ ] milk and eggs\n- [x] bread\n\nCall **mom**");
        }

        function test_markers_stay_text() {
            clickAt(editor.text.indexOf("bread") + 5);
            typeText(" *1* # [x]");
            saved("# Groceries\n- [ ] milk\n- [x] bread \\*1\\* # \\[x\\]\n\nCall **mom**");
            compare(editor.text.split("\n")[2], "bread *1* # [x]");
        }

        function test_enter_continues_and_ends_lists() {
            clickAt(editor.text.indexOf("milk") + 4);
            keyClick(Qt.Key_Return);
            typeText("eggs");
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Return); // an empty item ends the list
            typeText("then");
            saved("# Groceries\n- [ ] milk\n- [ ] eggs\nthen\n- [x] bread\n\nCall **mom**");
        }

        function test_backspace_takes_the_box_first() {
            clickAt(editor.text.indexOf("milk"));
            keyClick(Qt.Key_Backspace);
            saved("# Groceries\nmilk\n- [x] bread\n\nCall **mom**");
            keyClick(Qt.Key_Backspace); // now it joins the line above
            saved("# Groceriesmilk\n- [x] bread\n\nCall **mom**");
        }

        function test_shortcuts_format_the_selection() {
            const s = editor.text.indexOf("Call");
            clickAt(s);
            editor.select(s, s + 4);
            keyClick(Qt.Key_B, Qt.ControlModifier);
            saved("# Groceries\n- [ ] milk\n- [x] bread\n\n**Call mom**");
            keyClick(Qt.Key_I, Qt.ControlModifier);
            saved("# Groceries\n- [ ] milk\n- [x] bread\n\n***Call* mom**"); // bold lasts longer: outermost
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            saved(groceries);
            // nothing selected: for what comes next
            editor.cursorPosition = editor.text.length;
            keyClick(Qt.Key_B, Qt.ControlModifier);
            typeText("!");
            saved("# Groceries\n- [ ] milk\n- [x] bread\n\nCall **mom**!");
        }

        function test_format_bar() {
            const bar = find(card, "formatBar");
            tryCompare(bar, "visible", false); // only while writing
            const m = editor.text.indexOf("milk");
            clickAt(m);
            tryVerify(() => bar.visible && bar.height > 0);
            editor.select(m, m + 4);
            mouseClick(find(card, "boldButton"));
            saved("# Groceries\n- [ ] **milk**\n- [x] bread\n\nCall **mom**");
            verify(editor.activeFocus); // the bar never takes it
            compare(editor.selectedText, "milk");
            editor.cursorPosition = editor.text.indexOf("bread");
            mouseClick(find(card, "headingButton"));
            tryVerify(() => bar.menuOpen);
            tryVerify(() => find(card, "h2Item") !== null && find(card, "h2Item").visible);
            mouseClick(find(card, "h2Item"));
            saved("# Groceries\n- [ ] **milk**\n## bread\n\nCall **mom**");
            tryVerify(() => editor.activeFocus); // back to the text
            mouseClick(find(card, "taskButton"));
            saved("# Groceries\n- [ ] **milk**\n- [ ] bread\n\nCall **mom**");
            tryCompare(card.looks, "block", "task");
        }

        // On the desktop a click in a widget can take the focus from the text
        // first: the bar must still be there and act on the selection
        function test_format_bar_after_losing_focus() {
            const bar = find(card, "formatBar");
            const m = editor.text.indexOf("bread");
            clickAt(m);
            editor.select(m, m + 5);
            tryVerify(() => bar.visible && bar.height === bar.implicitHeight); // done opening
            waitForRendering(card); // laid out
            const button = find(card, "boldButton");
            const at = button.mapToItem(root, button.width / 2, button.height / 2);
            stealer.forceActiveFocus();
            verify(!editor.activeFocus);
            mouseClick(root, at.x, at.y);
            saved("# Groceries\n- [ ] milk\n- [x] **bread**\n\nCall **mom**");
            tryVerify(() => editor.activeFocus); // and the text has it back
            keyClick(Qt.Key_I, Qt.ControlModifier); // so shortcuts work again
            saved("# Groceries\n- [ ] milk\n- [x] ***bread***\n\nCall **mom**");
        }

        function test_heading_shortcut() {
            clickAt(editor.text.indexOf("Call"));
            keyClick(Qt.Key_2, Qt.ControlModifier);
            saved("# Groceries\n- [ ] milk\n- [x] bread\n\n## Call **mom**");
            keyClick(Qt.Key_0, Qt.ControlModifier);
            saved(groceries);
        }

        function test_links() {
            const s = editor.text.indexOf("mom");
            clickAt(s);
            editor.select(s, s + 3);
            keyClick(Qt.Key_K, Qt.ControlModifier);
            const linkEditor = find(card, "linkEditor");
            tryVerify(() => linkEditor.opened);
            typeText("https://kde.org");
            keyClick(Qt.Key_Return);
            tryVerify(() => !linkEditor.opened);
            saved("# Groceries\n- [ ] milk\n- [x] bread\n\nCall **[mom](https://kde.org)**");
            tryVerify(() => editor.activeFocus);
            editor.cursorPosition = s + 1;
            const linkCard = find(card, "linkCard");
            tryVerify(() => linkCard.visible);
            compare(card.linkHere.url, "https://kde.org");
            mouseClick(find(card, "removeLink"));
            saved(groceries);
            tryVerify(() => !linkCard.visible);
        }

        function test_image_line() {
            show("![[red.png]]\ntext under");
            const pic = find(card, "picture");
            verify(pic);
            tryCompare(pic, "status", Image.Ready);
            compare(pic.width, 40);
            compare(pic.height, 20);
            // typing on the picture's line starts a line under it
            const under = editor.text.indexOf("text");
            clickAt(under);
            keyClick(Qt.Key_Backspace); // selects the picture
            compare(editor.cursorPosition, 1);
            typeText("x");
            saved("![[red.png]]\nx\ntext under");
            editor.cursorPosition = 1;
            keyClick(Qt.Key_Backspace); // removes it
            saved("x\ntext under");
        }

        function test_missing_attachment_says_so() {
            show("![[not-here.png]]");
            tryVerify(() => find(card, "imageEmbed") !== null);
            compare(find(card, "imageEmbed").broken, true);
        }

        function test_audio_plays() {
            if (Vault.resolve("tone.mp3", NoteStore.folder) === "")
                skip("needs ffmpeg");
            show("![[tone.mp3]]");
            const player = find(card, "player");
            verify(player);
            player.output = bin + "/fake-play";
            tryVerify(() => player.duration > 900);
            mouseClick(find(card, "playButton"));
            verify(player.playing);
            tryVerify(() => player.position > 100);
            mouseClick(find(card, "playButton"));
            verify(!player.playing);
        }

        function test_record_voice_note() {
            const rec = find(card, "recorder");
            rec.program = bin + "/fake-record";
            rec.scratchFolder = vault.replace(/\/vault$/, "/scratch");
            show("Shopping");
            mouseClick(find(card, "recordButton"));
            tryVerify(() => rec.recording);
            // linked in the note from the start, shown as being recorded
            const embed = "![[" + rec.targetName + "]]";
            saved("Shopping\n" + embed);
            tryVerify(() => findAll(card, "player").length === 1);
            tryVerify(() => rec.elapsed >= 250);
            mouseClick(find(card, "stopRecording"));
            tryVerify(() => !rec.recording);
            compare(note.body, "Shopping\n" + embed);
            // the file lands when the recorder has finished it
            tryVerify(() => Vault.resolve(rec.targetName, NoteStore.folder).indexOf("/_ekler/") > 0);
            tryVerify(() => find(card, "player").source !== "", 1500); // found at once, not in a few seconds

            // discarded: its line goes too
            mouseClick(find(card, "recordButton"));
            tryVerify(() => rec.recording);
            const second = "![[" + rec.targetName + "]]";
            saved("Shopping\n" + embed + "\n" + second);
            mouseClick(find(card, "discardRecording"));
            saved("Shopping\n" + embed);
        }

        function test_external_change_shows() {
            const writer = Qt.createQmlObject('import StickyNotes.Core; NoteFile {}', root);
            writer.folder = NoteStore.folder;
            writer.fileName = note.fileName;
            writer.reload();
            writer.body = "- [x] from the phone";
            verify(writer.save());
            writer.destroy();
            tryCompare(editor, "text", "from the phone");
            tryVerify(() => boxes().length === 1 && boxes()[0].checked);
        }

        // Regression: a note of another color loads intact
        function test_colored_note_loads_intact() {
            show("glass first", "glass");
            show("- [ ] keep me", "pink");
            wait(300);
            compare(note.body, "- [ ] keep me");
            compare(note.dirty, false);
            compare(editor.text, "keep me");
        }

        // A card made after its note was read (the note kept in front is)
        function test_card_made_after_the_note_loaded() {
            const late = Qt.createComponent("../../../applet/contents/ui/NoteCard.qml").createObject(root, {note: note, width: 300, height: 200});
            verify(late);
            const lateEditor = find(late, "editor");
            tryCompare(lateEditor, "text", "Groceries\nmilk\nbread\n\nCall mom");
            late.destroy();
        }

        // --- drawing ------------------------------------------------------
        function drawLine(item, from, to) {
            mousePress(item, from.x, from.y, Qt.LeftButton);
            const steps = 8;
            for (let i = 1; i <= steps; ++i)
                mouseMove(item, from.x + (to.x - from.x) * i / steps, from.y + (to.y - from.y) * i / steps, -1, Qt.LeftButton);
            mouseRelease(item, to.x, to.y, Qt.LeftButton);
        }
        // A bar that slides open: shown, and done sliding
        function opened(bar) {
            tryVerify(() => bar.visible);
            wait(Kirigami.Units.shortDuration + 50);
            tryVerify(() => bar.height === bar.implicitHeight);
        }
        function startDrawing() {
            clickAt(0);
            opened(find(card, "formatBar"));
            mouseClick(find(card, "drawButton"));
            tryCompare(card, "drawMode", true);
            const layer = find(card, "drawing");
            layer.saveDelay = 30;
            layer.tool = Drawing.Pen;
            opened(find(card, "drawBar"));
            return layer;
        }

        function test_draw_over_the_text() {
            show(groceries);
            const layer = startDrawing();
            tryVerify(() => !find(card, "formatBar").visible);
            // across the text: the text stays as it was
            drawLine(layer, Qt.point(20, 20), Qt.point(200, 60));
            compare(layer.count, 1);
            tryVerify(() => note.drawing !== "");
            compare(note.drawing, NoteStore.titleOf(note.fileName) + " drawing.svg");
            const file = Vault.resolve(note.drawing, NoteStore.folder);
            verify(file.indexOf("/_ekler/") > 0, file);
            compare(noteEditor.markdown(), groceries);
            saved(groceries);

            // Esc: back to writing
            keyClick(Qt.Key_Escape);
            tryCompare(card, "drawMode", false);
            tryVerify(() => editor.activeFocus);
            verify(layer.visible); // the drawing still shows
        }

        function test_drawing_follows_the_note() {
            show("one line");
            const layer = startDrawing();
            drawLine(layer, Qt.point(20, 20), Qt.point(120, 30));
            tryVerify(() => note.drawing !== "");
            const name = note.fileName;
            // another note has none; coming back shows it again
            note.fileName = NoteStore.createNote("yellow");
            tryCompare(layer, "count", 0);
            note.fileName = name;
            tryCompare(layer, "count", 1);
            keyClick(Qt.Key_Escape);
        }

        function test_drawing_below_the_text_makes_room() {
            show("short");
            const layer = startDrawing();
            const before = editor.height;
            drawLine(layer, Qt.point(30, before - 10), Qt.point(60, before + 200));
            tryVerify(() => editor.height >= layer.extentBottom + 1, 1000, "editor " + editor.height + " drawing " + layer.extentBottom);
            verify(editor.height > before);
            keyClick(Qt.Key_Escape);
        }

        function test_eraser_and_undo() {
            show("erase me");
            const layer = startDrawing();
            drawLine(layer, Qt.point(20, 80), Qt.point(220, 80));
            compare(layer.count, 1);
            mouseClick(find(card, "eraserTool"));
            compare(layer.tool, Drawing.Eraser);
            drawLine(layer, Qt.point(120, 50), Qt.point(120, 110));
            compare(layer.count, 2); // cut in two
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            compare(layer.count, 1);
            keyClick(Qt.Key_Z, Qt.ControlModifier | Qt.ShiftModifier);
            compare(layer.count, 2);
            keyClick(Qt.Key_Escape);
        }

        function test_select_move_and_resize() {
            show("move it");
            const layer = startDrawing();
            drawLine(layer, Qt.point(40, 60), Qt.point(100, 90));
            const bottom = layer.extentBottom;
            mouseClick(find(card, "selectTool"));
            // a lasso around it
            mousePress(layer, 30, 50, Qt.LeftButton);
            for (const p of [[110, 50], [110, 100], [30, 100], [30, 52]])
                mouseMove(layer, p[0], p[1], -1, Qt.LeftButton);
            mouseRelease(layer, 30, 52, Qt.LeftButton);
            verify(layer.hasSelection);
            verify(find(card, "deleteSelection").visible);
            // dragged from inside its frame: it moves
            drawLine(layer, Qt.point(70, 75), Qt.point(70, 115));
            tryVerify(() => Math.abs(layer.extentBottom - (bottom + 40)) < 0.5, 1000, "bottom " + layer.extentBottom);
            // pulled by its bottom-right corner: it grows
            const right = 100 + 1.5 + 4, low = layer.extentBottom + 4;
            drawLine(layer, Qt.point(right, low), Qt.point(right + 60, low + 60));
            verify(layer.extentBottom > bottom + 60, "bottom " + layer.extentBottom);
            // Delete takes it away; undo brings it back
            keyClick(Qt.Key_Delete);
            compare(layer.count, 0);
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            compare(layer.count, 1);
            keyClick(Qt.Key_Escape); // the selection
            keyClick(Qt.Key_Escape); // drawing mode
            tryCompare(card, "drawMode", false);
        }

        function test_draw_bar_colors_and_thickness() {
            show("colors");
            const layer = startDrawing();
            compare(layer.tool, Drawing.Pen);
            // each opens its choices over the bar
            mouseClick(find(card, "inkButton"));
            const inks = find(card, "inkPopup");
            tryVerify(() => inks.opened);
            mouseClick(find(card, "inkSwatch1"));
            verify(Qt.colorEqual(layer.color, "#e5484d"));
            tryVerify(() => !inks.visible);
            mouseClick(find(card, "thicknessButton"));
            const sizes = find(card, "thicknessPopup");
            tryVerify(() => sizes.opened);
            mouseClick(find(card, "thickness2"));
            compare(layer.thickness, 2);
            tryVerify(() => !sizes.visible);
            mouseClick(find(card, "markerTool"));
            verify(Qt.colorEqual(layer.color, "#f5c400"));
            compare(layer.thickness, 1);
            mouseClick(find(card, "penTool"));
            verify(Qt.colorEqual(layer.color, "#e5484d"));
            mouseClick(find(card, "doneDrawing"));
            tryCompare(card, "drawMode", false);
        }

        function test_brush_custom_color_and_clear() {
            show("brush");
            const layer = startDrawing();
            mouseClick(find(card, "brushTool"));
            compare(layer.tool, Drawing.Brush);
            drawLine(layer, Qt.point(30, 60), Qt.point(200, 90));
            compare(layer.count, 1);

            // a color from the picker: it shows as the current one
            mouseClick(find(card, "inkButton"));
            const inks = find(card, "inkPopup");
            tryVerify(() => inks.opened);
            verify(!find(card, "colorPicker").visible);
            mouseClick(find(card, "moreColors"));
            const picker = find(card, "colorPicker");
            tryVerify(() => picker.visible);
            const square = find(card, "pickerSquare");
            mouseClick(square, square.width * 0.8, square.height * 0.2);
            const hue = find(card, "pickerHue");
            mouseClick(hue, hue.width * 0.62, hue.height / 2);
            const picked = layer.color;
            verify(!Qt.colorEqual(picked, card.ink));
            verify(find(card, "customSwatch").visible);
            // by its #rrggbb
            const hex = find(card, "pickerHex");
            hex.forceActiveFocus();
            hex.selectAll();
            typeText("2f9e44");
            verify(Qt.colorEqual(layer.color, "#2f9e44"));
            verify(!find(card, "customSwatch").visible); // one of the palette's
            inks.close();
            tryVerify(() => !inks.visible);

            // erase everything: it asks first, and undo brings it back
            mouseClick(find(card, "clearDrawing"));
            const ask = find(card, "clearPopup");
            tryVerify(() => ask.opened);
            compare(layer.count, 1);
            mouseClick(find(card, "confirmClear"));
            compare(layer.count, 0);
            tryVerify(() => !ask.visible);
            keyClick(Qt.Key_Z, Qt.ControlModifier);
            compare(layer.count, 1);
            keyClick(Qt.Key_Escape);
            tryCompare(card, "drawMode", false);
        }

        function test_time_format() {
            compare(Time.format(0), "0:00");
            compare(Time.format(65000), "1:05");
            compare(Time.format(3723000), "1:02:03");
        }

        function test_rename_from_title() {
            const title = findAll(card, "").filter(i => i.toString().indexOf("Label") >= 0 && i.text === NoteStore.titleOf(note.fileName))[0];
            verify(title, "title label");
            mouseClick(title);
            keyClick(Qt.Key_A, Qt.ControlModifier);
            typeText("list");
            keyClick(Qt.Key_Return);
            tryCompare(note, "fileName", "list.md");
            tryCompare(note, "status", NoteFile.Ready);
            compare(note.body, groceries);
            compare(card.renameError, "");
            const other = NoteStore.createNote("glass");
            mouseClick(title);
            keyClick(Qt.Key_A, Qt.ControlModifier);
            typeText(NoteStore.titleOf(other));
            keyClick(Qt.Key_Return);
            verify(card.renameError.indexOf("already") >= 0, card.renameError);
            compare(note.fileName, "list.md");
            card.renameError = "";
            NoteStore.renameNote("list.md", "list " + Date.now()); // free the name for later runs
        }

        function test_picker_new_note() {
            const before = note.fileName;
            mouseClick(find(card, "notesButton"));
            const list = find(card, "noteList");
            tryVerify(() => list.count >= 1);
            mouseClick(find(card, "newNoteButton"));
            tryVerify(() => note.fileName !== before);
            tryVerify(() => editor.activeFocus);
            typeText("hi");
            saved("hi");
        }

        function test_picker_opens_other_note() {
            const first = note.fileName;
            show("other", "blue");
            mouseClick(find(card, "notesButton"));
            const list = find(card, "noteList");
            tryVerify(() => list.count >= 2);
            const row = list.model.indexOf(first);
            verify(row >= 0);
            list.positionViewAtIndex(row, ListView.Contain);
            mouseClick(list.itemAtIndex(row));
            tryCompare(note, "fileName", first);
            tryCompare(note, "color", "yellow");
            tryCompare(editor, "text", "Groceries\nmilk\nbread\n\nCall mom");
        }
    }
}
