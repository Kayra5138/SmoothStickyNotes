import QtQuick
import QtTest
import StickyNotes.Core
import "../../../applet/contents/ui" as UI

// Moving and resizing a note by itself, in a stand-in for the desktop's box
// around a widget (its ItemContainer and the layout that keeps the places)
Item {
    id: desktop
    width: 900
    height: 700

    NoteFile {
        id: note
        folder: NoteStore.folder
        saveDelay: 50
    }

    Item {
        id: box
        x: 100
        y: 80
        width: 320
        height: 300
        property bool dragActive: false
        property QtObject layout: QtObject {
            property int released: 0
            property int positioned: 0
            property int saved: 0
            function releaseSpace(item) { released++; }
            function positionItem(item) { positioned++; }
            function save() { saved++; }
        }

        UI.NoteCard {
            id: card
            anchors.fill: parent
            note: note
        }
    }

    // the note kept in front: it moves within its (screen-sized) window
    Item {
        id: front
        x: 0
        y: 0
        width: desktop.width
        height: desktop.height
        visible: false
        z: -1

        UI.NoteCard {
            id: frontCard
            floating: true
            x: 500
            y: 300
            width: 260
            height: 220
            note: note
            property int placedCount: 0
            property int pinToggles: 0
            onPlaced: placedCount++
            onTogglePin: pinToggles++
        }
    }

    // a note somewhere else: no box, so no handles
    UI.NoteCard {
        id: loose
        x: 600
        y: 500
        width: 200
        height: 150
        note: note
    }

    TestCase {
        name: "Placement"
        when: windowShown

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
        function find(item, name) {
            let found = null;
            walk(item, [], i => {
                if (!found && i.objectName === name)
                    found = i;
            });
            return found;
        }

        // A real mouse drag: fixed screen points, not points that follow the item
        function drag(item, x, y, dx, dy) {
            const at = item.mapToItem(desktop, x, y);
            mousePress(desktop, at.x, at.y);
            for (let i = 1; i <= 5; ++i)
                mouseMove(desktop, at.x + dx * i / 5, at.y + dy * i / 5, -1, Qt.LeftButton);
            mouseRelease(desktop, at.x + dx, at.y + dy);
        }
        // a free spot of the strip: right of the title, left of the buttons
        function stripPoint() {
            const title = find(card, "titleArea");
            return title.mapToItem(find(card, "stripHandle"), title.width + 12, title.height / 2);
        }

        function initTestCase() {
            const name = NoteStore.createNote("yellow");
            note.fileName = name;
            note.reload();
            tryVerify(() => card.onDesktop);
            box.layout.released = box.layout.positioned = box.layout.saved = 0;
        }
        function init() {
            box.x = 100;
            box.y = 80;
            box.width = 320;
            box.height = 300;
            box.layout.released = box.layout.positioned = box.layout.saved = 0;
            mouseMove(desktop, box.x + 50, box.y + 50); // hover: the strip and grip show
            waitForRendering(card);
        }

        function test_drag_strip_moves() {
            const strip = find(card, "stripHandle");
            const p = stripPoint();
            drag(strip, p.x, p.y, 120, 70);
            compare(box.x, 220);
            compare(box.y, 150);
            compare(box.layout.released, 1);
            compare(box.layout.positioned, 1);
            compare(box.layout.saved, 1); // the place is kept
        }

        function test_click_title_renames_drag_moves() {
            const title = find(card, "titleArea");
            mouseClick(title);
            tryVerify(() => find(card, "titleField") !== null && find(card, "titleField").visible); // renaming
            compare(box.x, 100); // a click doesn't move
            compare(box.layout.saved, 0);
            keyClick(Qt.Key_Escape);
            drag(title, 5, 5, -60, 40);
            compare(box.x, 40);
            compare(box.y, 120);
            compare(box.layout.saved, 1);
        }

        function test_stays_on_the_desktop() {
            const strip = find(card, "stripHandle");
            const p = stripPoint();
            drag(strip, p.x, p.y, -500, -500);
            compare(box.x, 0);
            compare(box.y, 0);
        }

        function test_corner_resizes() {
            const grip = find(card, "resizeGrip");
            tryVerify(() => grip.visible);
            drag(grip, grip.width / 2, grip.height / 2, 80, 60);
            compare(box.width, 400);
            compare(box.height, 360);
            compare(box.layout.saved, 1);
            // not smaller than a note can be
            drag(grip, grip.width / 2, grip.height / 2, -900, -900);
            verify(box.width >= 7 * 18 - 1 && box.width < 400);
            verify(box.height >= 5 * 18 - 1 && box.height < 360);
            compare(box.x, 100); // resizing leaves the place alone
        }

        function test_every_side_resizes() {
            // the left edge: the right edge stays where it was
            const left = find(card, "edge1");
            drag(left, left.width / 2, left.height / 2, -40, 0);
            compare(box.x, 60);
            compare(box.width, 360);
            compare(box.y, 80);
            compare(box.height, 300);
            // the top-left corner, pulled in too far: stops at the smallest note
            const topLeft = find(card, "edge5");
            drag(topLeft, 2, 2, 1000, 1000);
            compare(box.x + box.width, 420);
            compare(box.y + box.height, 380);
            verify(box.width < 200 && box.height < 150);
            // the bottom edge, and the top one
            const bottom = find(card, "edge8");
            const h = box.height;
            drag(bottom, bottom.width / 2, bottom.height / 2, 0, 50);
            compare(box.height, h + 50);
            const top = find(card, "edge4");
            const y = box.y;
            drag(top, top.width / 2, top.height / 2, 0, -30);
            compare(box.y, y - 30);
            compare(box.height, h + 80);
            compare(box.layout.saved, 4);
        }

        function test_kept_in_front_moves_in_its_window() {
            front.visible = true;
            front.z = 5;
            mouseMove(desktop, frontCard.x + 40, frontCard.y + 40);
            waitForRendering(frontCard);
            verify(frontCard.canPlace);
            const title = find(frontCard, "titleArea");
            drag(title, 5, 5, -100, 50);
            compare(frontCard.x, 400);
            compare(frontCard.y, 350);
            compare(frontCard.placedCount, 1);
            // it takes the mouse where it is
            const r = frontCard.inputRects[0];
            compare(r.x, 400);
            compare(r.width, 260);
            // and resizes from a side
            drag(find(frontCard, "edge2"), 2, 20, 40, 0);
            compare(frontCard.width, 300);
            compare(frontCard.placedCount, 2);
            // the pin says so
            mouseClick(find(frontCard, "pinButton"));
            compare(frontCard.pinToggles, 1);
            // an open popup takes the mouse too
            mouseClick(find(frontCard, "notesButton"));
            tryVerify(() => frontCard.inputRects.length === 2);
            keyClick(Qt.Key_Escape);
            tryVerify(() => frontCard.inputRects.length === 1);
            front.visible = false;
            front.z = -1;
        }

        function test_back_on_the_desktop_where_it_was() {
            // the desktop card goes where the note kept in front is now
            card.placeAt(300, 200, 250, 210);
            const at = card.mapToItem(null, 0, 0);
            compare(Math.round(at.x), 300);
            compare(Math.round(at.y), 200);
            compare(card.width, 250);
            compare(card.height, 210);
            compare(box.layout.saved, 1);
        }

        function test_loose_note_has_no_handles() {
            verify(!loose.onDesktop);
            verify(!loose.canPlace);
            compare(find(loose, "pinButton").visible, false);
            compare(find(loose, "resizeGrip").visible, false);
            compare(find(loose, "edge1"), null);
        }
    }
}
