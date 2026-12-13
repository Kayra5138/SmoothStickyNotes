import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import StickyNotes.Core
import "Time.js" as Time

// The note itself: a sheet of paper with a thin top strip (title, note
// picker, color), messages when something needs a decision, and the text,
// always shown as it looks and edited right there. Formats come from the
// format bar or shortcuts, never from typed markers.
Item {
    id: card

    property NoteFile note
    property string createError
    property string renameError
    // Trouble attaching or recording, until dismissed
    property string attachError
    signal retryCreate()
    signal openNote(string fileName)
    signal newNote()
    signal rename(string title)
    signal dismissRenameError()
    // the pin: keep the note in front of the windows, or back on the desktop
    signal togglePin()
    // a move or resize of a note kept in front has ended
    signal placed()

    // This card is the note kept in front: it moves within its window (one
    // over the whole screen) instead of moving a desktop box
    property bool floating: false
    // where it can be moved and resized from: on the desktop, or kept in front
    readonly property bool canPlace: floating || onDesktop

    // Paper colors by name; "glass" (the default) follows the Plasma theme.
    // A note may also say "color: '#rrggbb'".
    readonly property var paperColors: ({
        "yellow": "#f6e7a1",
        "orange": "#f7cfa4",
        "pink": "#f4c2d0",
        "purple": "#d9cbf0",
        "blue": "#bfd8f2",
        "green": "#c9e5c3"
    })
    readonly property var colorOrder: ["glass", "yellow", "orange", "pink", "purple", "blue", "green"]

    readonly property string colorName: note && note.color !== "" ? note.color : "glass"
    readonly property bool glass: !(colorName in paperColors) && !/^#[0-9a-fA-F]{6}$/.test(colorName)
    readonly property color themeBackground: Kirigami.Theme.backgroundColor
    readonly property color paper: glass ? Qt.rgba(themeBackground.r, themeBackground.g, themeBackground.b, 0.82)
                                         : (paperColors[colorName] ?? colorName)
    readonly property bool lightPaper: !glass && Kirigami.ColorUtils.brightnessForColor(paper) === Kirigami.ColorUtils.Light
    readonly property color ink: glass ? Kirigami.Theme.textColor : (lightPaper ? "#262626" : "#f2f2f2")
    readonly property color accent: glass ? Kirigami.Theme.linkColor : (lightPaper ? "#1f5fa6" : "#9cc4ff")
    readonly property int radius: Kirigami.Units.cornerRadius * 2
    readonly property real textMargin: Math.round(Kirigami.Units.gridUnit * 0.75)

    // The next note that loads gets the cursor (a new note)
    property bool editOnLoad: false
    // Drawing over the note instead of writing in it
    property bool drawMode: false
    // The note the editor holds; its changes go back only to that one
    property string loadedPath: ""
    // While writing: the format bar shows. It outlives a moment without focus,
    // so a click on it that briefly takes the focus still lands.
    readonly property bool writing: editor.activeFocus || focusGrace.running || linkEditor.opened || formatBar.menuOpen
    readonly property bool active: hover.hovered || colorPopup.opened || picker.opened || titleField.activeFocus || recorder.recording
    // Formats where the cursor is, for the format bar
    // (revision: asked again after every change)
    readonly property var looks: noteEditor.revision >= 0 ? noteEditor.stateAt(editor.cursorPosition) : ({})
    // The link the cursor is on, if any (for the link card)
    readonly property var linkHere: {
        if (noteEditor.revision < 0 || !editor.activeFocus || editor.selectionStart !== editor.selectionEnd)
            return null;
        const l = noteEditor.linkAt(editor.cursorPosition);
        return l.url !== undefined ? l : null;
    }

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    function swatchColor(name) {
        if (name in paperColors)
            return paperColors[name];
        if (/^#[0-9a-fA-F]{6}$/.test(name))
            return name;
        return Qt.rgba(themeBackground.r, themeBackground.g, themeBackground.b, 1);
    }

    onVisibleChanged: {
        if (visible)
            loadNote();
    }

    // The note into the editor: when it opens, and when its file changed
    // elsewhere (not for our own saves coming back)
    function loadNote() {
        if (!note)
            return;
        if (loadedPath === note.path && note.body === noteEditor.markdown())
            return;
        const keep = editor.cursorPosition;
        noteEditor.load(note.body);
        loadedPath = note.path;
        editor.cursorPosition = Math.min(keep, editor.length);
        if (editOnLoad) {
            editOnLoad = false;
            editor.forceActiveFocus();
            editor.cursorPosition = editor.length;
        }
    }

    // Attachments ("![[…]]") on lines of their own: under the cursor's line
    // while writing, otherwise at the end
    function insertEmbeds(embeds) {
        if (!note || !embeds || embeds.length === 0)
            return;
        const at = editor.activeFocus ? editor.cursorPosition : editor.length;
        editor.cursorPosition = noteEditor.insertEmbeds(at, embeds);
        note.save();
    }

    // The recording goes into the note at once ("![[Voice note ….mp3]]"),
    // so it stays linked whatever happens to this widget while recording
    property string recordingEmbed: ""
    function startRecording() {
        if (!recorder.start(NoteStore.folder))
            return;
        recordingEmbed = "![[" + recorder.targetName + "]]";
        insertEmbeds([recordingEmbed]);
    }

    // --- moving and resizing on the desktop -------------------------------------
    // The desktop keeps each widget in a box (its ItemContainer); the note moves
    // and sizes that box itself, by its strip and its corner, then hands the
    // place back to the desktop's layout, which saves it.
    property bool onDesktop: false
    property var box: null
    property point pressAt
    property point grab
    property size startSize
    property bool moving: false
    property bool resizing: false
    property bool didMove: false

    function desktopBox() {
        for (let p = card.parent; p; p = p.parent) {
            if (p.layout !== undefined && p.layout && p.layout.positionItem !== undefined && p.layout.releaseSpace !== undefined)
                return p;
        }
        return null;
    }
    function findDesktop() {
        Qt.callLater(() => card.onDesktop = card.desktopBox() !== null);
    }
    onParentChanged: findDesktop()

    // What moves: the desktop's box, or (kept in front) the card itself
    function placeTarget() {
        return floating ? card : desktopBox();
    }

    function moveStart(item, mouse) {
        didMove = false;
        moving = resizing = false;
        box = placeTarget();
        if (!box)
            return;
        const at = item.mapToItem(box.parent, mouse.x, mouse.y);
        pressAt = at;
        grab = Qt.point(at.x - box.x, at.y - box.y);
    }
    function moveTo(item, mouse) {
        if (!box || resizing)
            return;
        const at = item.mapToItem(box.parent, mouse.x, mouse.y);
        if (!moving) {
            // a click is a click until the mouse really goes somewhere
            if (Math.hypot(at.x - pressAt.x, at.y - pressAt.y) < Qt.styleHints.startDragDistance)
                return;
            moving = didMove = true;
            if (!floating)
                box.layout.releaseSpace(box);
        }
        const x = Math.max(0, Math.min(box.parent.width - box.width, at.x - grab.x));
        const y = Math.max(0, Math.min(box.parent.height - box.height, at.y - grab.y));
        Placement.move(box, x, y);
    }
    function settle() {
        const done = box && (moving || resizing);
        if (done && !floating) {
            box.layout.positionItem(box);
            box.layout.save();
        }
        moving = resizing = false;
        box = null;
        if (done && floating)
            placed();
    }

    // Back on the desktop where the note kept in front was: x, y in screen
    // (scene) coordinates, the card's own size
    function placeAt(x, y, w, h) {
        const b = desktopBox();
        if (!b)
            return;
        const cardAt = card.mapToItem(null, 0, 0);
        const boxAt = b.mapToItem(null, 0, 0);
        const to = b.parent.mapFromItem(null, x - (cardAt.x - boxAt.x), y - (cardAt.y - boxAt.y));
        b.layout.releaseSpace(b);
        Placement.setGeometry(b, Math.round(to.x), Math.round(to.y), Math.round(w + b.width - card.width), Math.round(h + b.height - card.height));
        b.layout.positionItem(b);
        b.layout.save();
    }

    // Where a note kept in front takes the mouse: itself, and its popups while
    // they are open (in its window's coordinates)
    readonly property var inputRects: {
        const rects = [Qt.rect(card.x, card.y, card.width, card.height)];
        for (const p of [colorPopup, picker, linkCard, linkEditor, formatBar.headingMenu, drawBar.inkPopup, drawBar.thicknessPopup, drawBar.clearPopup]) {
            if (p.visible && p.parent) {
                const at = p.parent.mapToItem(null, p.x, p.y);
                rects.push(Qt.rect(at.x, at.y, p.width, p.height));
            }
        }
        return rects;
    }

    // Which sides a pull moves
    readonly property int edgeLeft: 1
    readonly property int edgeRight: 2
    readonly property int edgeTop: 4
    readonly property int edgeBottom: 8
    property int edges: 0
    property rect startRect

    function resizeStart(item, mouse, edges) {
        box = placeTarget();
        if (!box)
            return;
        pressAt = item.mapToItem(box.parent, mouse.x, mouse.y);
        startRect = Qt.rect(box.x, box.y, box.width, box.height);
        card.edges = edges;
        resizing = true;
        if (!floating)
            box.layout.releaseSpace(box);
    }
    function resizeTo(item, mouse) {
        if (!box || !resizing)
            return;
        const at = item.mapToItem(box.parent, mouse.x, mouse.y);
        const dx = at.x - pressAt.x, dy = at.y - pressAt.y;
        const s = startRect;
        // never smaller than the note can be, never past the desktop's edge
        const minW = Math.max(floating ? 0 : box.Layout.minimumWidth || 0, Kirigami.Units.gridUnit * 7);
        const minH = Math.max(floating ? 0 : box.Layout.minimumHeight || 0, Kirigami.Units.gridUnit * 5);
        let x = s.x, y = s.y, w = s.width, h = s.height;
        if (edges & edgeRight)
            w = Math.max(minW, Math.min(box.parent.width - s.x, s.width + dx));
        if (edges & edgeBottom)
            h = Math.max(minH, Math.min(box.parent.height - s.y, s.height + dy));
        if (edges & edgeLeft) {
            x = Math.max(0, Math.min(s.x + s.width - minW, s.x + dx));
            w = s.width + s.x - x;
        }
        if (edges & edgeTop) {
            y = Math.max(0, Math.min(s.y + s.height - minH, s.y + dy));
            h = s.height + s.y - y;
        }
        Placement.setGeometry(box, Math.round(x), Math.round(y), Math.round(w), Math.round(h));
    }

    function applyFormat(format) {
        noteEditor.toggleFormat(editor.selectionStart, editor.selectionEnd, format);
    }

    function applyBlockType(type) {
        noteEditor.setBlockType(editor.selectionStart, editor.selectionEnd, type);
    }

    function editLink() {
        const l = noteEditor.linkAt(editor.cursorPosition);
        const hasLink = l.url !== undefined && editor.selectionStart === editor.selectionEnd;
        linkEditor.start = hasLink ? l.start : editor.selectionStart;
        linkEditor.end = hasLink ? l.end : editor.selectionEnd;
        linkEditor.initial = hasLink ? l.href : "";
        linkEditor.open();
    }

    // Keys the editor handles itself; the rest go to the text edit
    function handleKey(event) {
        const ctrl = event.modifiers & Qt.ControlModifier;
        const shift = event.modifiers & Qt.ShiftModifier;
        const s = editor.selectionStart, e = editor.selectionEnd, pos = editor.cursorPosition;
        let to = -1;
        if (event.matches(StandardKey.Paste) && Vault.clipboardHasAttachment()) {
            attach(Vault.pasteFromClipboard(NoteStore.folder));
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (ctrl) {
                noteEditor.toggleTasks(s, e);
            } else {
                to = noteEditor.returnPressed(s, e, shift);
                if (to < 0)
                    return;
            }
        } else if (event.key === Qt.Key_Backspace && !ctrl) {
            to = noteEditor.backspacePressed(s, e);
            if (to < 0)
                return;
        } else if (event.key === Qt.Key_Delete && !ctrl) {
            to = noteEditor.deletePressed(s, e);
            if (to < 0)
                return;
        } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            noteEditor.indent(s, e, event.key === Qt.Key_Backtab || shift ? -1 : 1);
        } else if (event.key === Qt.Key_Escape) {
            editor.focus = false;
        } else if (ctrl && !shift && event.key === Qt.Key_B) {
            applyFormat(NoteEditor.Bold);
        } else if (ctrl && !shift && event.key === Qt.Key_I) {
            applyFormat(NoteEditor.Italic);
        } else if (ctrl && !shift && event.key === Qt.Key_E) {
            applyFormat(NoteEditor.Code);
        } else if (ctrl && shift && event.key === Qt.Key_X) {
            applyFormat(NoteEditor.Strike);
        } else if (ctrl && shift && event.key === Qt.Key_H) {
            applyFormat(NoteEditor.Highlight);
        } else if (ctrl && !shift && event.key === Qt.Key_K) {
            editLink();
        } else if (ctrl && !shift && event.key >= Qt.Key_1 && event.key <= Qt.Key_3) {
            applyBlockType("h" + (event.key - Qt.Key_0));
        } else if (ctrl && !shift && event.key === Qt.Key_0) {
            applyBlockType("paragraph");
        } else if (!ctrl && event.text.length > 0 && event.text.charCodeAt(0) >= 32 && event.text.charCodeAt(0) !== 127) {
            // typing: never into an attachment's line, never stretching a link
            if (s === e && noteEditor.isEmbedLine(pos)) {
                editor.cursorPosition = noteEditor.lineAfterEmbed(pos);
                return;
            }
            if (s !== e || !noteEditor.ownsTyping(pos))
                return;
            to = noteEditor.insertText(pos, pos, event.text);
        } else {
            return;
        }
        if (to >= 0)
            editor.cursorPosition = to;
        event.accepted = true;
    }

    function attach(result) {
        insertEmbeds(result.embeds);
        attachError = result.error;
    }

    function startDrawing() {
        editor.deselect();
        drawMode = true;
        drawLayer.forceActiveFocus();
    }

    function stopDrawing() {
        if (!drawMode)
            return;
        drawMode = false;
        drawLayer.save();
        editor.forceActiveFocus();
    }

    function startRename() {
        if (!note || note.status !== NoteFile.Ready)
            return;
        titleField.text = NoteStore.titleOf(note.fileName);
        titleField.visible = true;
        titleField.forceActiveFocus();
        titleField.selectAll();
    }

    HoverHandler {
        id: hover
    }

    Timer {
        id: focusGrace
        interval: 400
    }

    Recorder {
        id: recorder
        objectName: "recorder"
        onFinished: embed => {
            if (embed !== card.recordingEmbed) // its name was taken meanwhile
                card.insertEmbeds([embed]);
            card.recordingEmbed = "";
            noteEditor.refreshAttachments();
        }
        onDiscarded: {
            if (card.recordingEmbed !== "")
                noteEditor.removeEmbeds(targetName);
            card.recordingEmbed = "";
        }
        onErrorChanged: {
            if (error !== "")
                card.attachError = error;
        }
    }

    // Files dropped on the note are attached to it
    DropArea {
        id: drop
        anchors.fill: parent
        z: 1 // above the editor, which would take a drop as text
        enabled: card.note !== null && card.note.status === NoteFile.Ready
        onEntered: drag => {
            let local = false;
            for (let i = 0; i < drag.urls.length; ++i)
                local = local || String(drag.urls[i]).startsWith("file:");
            drag.accepted = local;
        }
        onDropped: drop => {
            card.attach(Vault.importFiles(drop.urls, NoteStore.folder));
            drop.accept(Qt.CopyAction);
        }
    }

    Kirigami.ShadowedRectangle {
        id: sheet
        anchors.fill: parent
        anchors.margins: Kirigami.Units.smallSpacing
        radius: card.radius
        color: card.paper
        border.width: 1
        border.color: card.glass ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08)
        // A shadow would show through translucent glass as a dark smudge
        shadow.size: card.glass ? 0 : Kirigami.Units.gridUnit * 0.7
        shadow.yOffset: 2
        shadow.color: Qt.rgba(0, 0, 0, 0.30)

        Behavior on color {
            ColorAnimation { duration: Kirigami.Units.longDuration }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // --- top strip ------------------------------------------------
            Rectangle {
                id: strip
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 1.3)
                topLeftRadius: card.radius - 1
                topRightRadius: card.radius - 1
                color: card.glass ? Qt.rgba(1, 1, 1, 0.035) : Qt.rgba(0, 0, 0, 0.045)

                // the strip is the note's handle: drag it to move the note
                MouseArea {
                    objectName: "stripHandle"
                    anchors.fill: parent
                    enabled: card.canPlace
                    cursorShape: card.moving ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onPressed: mouse => card.moveStart(this, mouse)
                    onPositionChanged: mouse => card.moveTo(this, mouse)
                    onReleased: card.settle()
                    onCanceled: card.settle()
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: card.textMargin
                    anchors.rightMargin: Kirigami.Units.smallSpacing * 2
                    spacing: Kirigami.Units.smallSpacing

                    // Syncthing left a conflict copy of this note next to it
                    Kirigami.Icon {
                        visible: card.note && card.note.syncConflicts.length > 0
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: "data-warning"
                        isMask: true
                        color: card.glass ? Kirigami.Theme.neutralTextColor : "#a35a00"

                        HoverHandler {
                            id: warningHover
                        }
                        QQC2.ToolTip.visible: warningHover.hovered
                        QQC2.ToolTip.text: card.note ? "Syncthing made a conflict copy of this note:\n" + card.note.syncConflicts.join("\n") : ""
                    }

                    // Recording: the strip becomes the recorder's controls
                    RowLayout {
                        visible: recorder.recording
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing * 2

                        Rectangle {
                            readonly property real d: Math.round(Kirigami.Units.gridUnit * 0.5)
                            Layout.preferredWidth: d
                            Layout.preferredHeight: d
                            radius: d / 2
                            color: "#e5484d"
                            SequentialAnimation on opacity {
                                running: recorder.recording
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.35; duration: 700; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 1; duration: 700; easing.type: Easing.InOutSine }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: Time.format(recorder.elapsed)
                            font.family: Kirigami.Theme.smallFont.family
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            font.features: { "tnum": 1 }
                            color: card.ink
                        }
                        StripButton {
                            objectName: "discardRecording"
                            iconName: "edit-delete"
                            ink: card.ink
                            shown: true
                            toolTip: "Discard"
                            onClicked: recorder.cancel()
                        }
                        StripButton {
                            objectName: "stopRecording"
                            iconName: "media-playback-stop"
                            ink: card.ink
                            shown: true
                            toolTip: "Stop and attach"
                            onClicked: recorder.stop()
                        }
                    }

                    // The note's name: click to rename
                    Item {
                        visible: !recorder.recording
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        QQC2.Label {
                            id: titleLabel
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width)
                            visible: !titleField.visible
                            text: card.note ? NoteStore.titleOf(card.note.fileName) : ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font: Kirigami.Theme.smallFont
                            color: card.ink
                            opacity: card.active ? (titleArea.containsMouse ? 0.9 : 0.6) : 0

                            Behavior on opacity {
                                NumberAnimation { duration: Kirigami.Units.shortDuration }
                            }

                            // a click renames, a drag moves the note like the rest of the strip
                            MouseArea {
                                id: titleArea
                                objectName: "titleArea"
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: card.moving ? Qt.ClosedHandCursor : Qt.IBeamCursor
                                onPressed: mouse => card.moveStart(this, mouse)
                                onPositionChanged: mouse => {
                                    if (pressed)
                                        card.moveTo(this, mouse);
                                }
                                onReleased: card.settle()
                                onCanceled: card.settle()
                                onClicked: {
                                    if (!card.didMove)
                                        card.startRename();
                                }
                            }
                            QQC2.ToolTip.visible: titleArea.containsMouse
                            QQC2.ToolTip.text: "Rename (links to the old name are not updated)"
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay * 2
                        }

                        QQC2.TextField {
                            id: titleField
                            objectName: "titleField"
                            visible: false
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: parent.height - 2
                            topPadding: 0
                            bottomPadding: 0
                            leftPadding: Kirigami.Units.smallSpacing
                            rightPadding: Kirigami.Units.smallSpacing
                            font: Kirigami.Theme.smallFont
                            color: card.ink
                            selectionColor: card.glass ? Kirigami.Theme.highlightColor : card.withAlpha(card.ink, 0.22)
                            selectedTextColor: card.glass ? Kirigami.Theme.highlightedTextColor : card.ink
                            background: Rectangle {
                                radius: Kirigami.Units.cornerRadius
                                color: card.withAlpha(card.ink, 0.08)
                                border.width: 1
                                border.color: card.withAlpha(card.ink, 0.25)
                            }

                            property bool cancelled: false
                            function finish() {
                                if (!visible)
                                    return;
                                visible = false;
                                if (!cancelled && card.note && text.trim() !== NoteStore.titleOf(card.note.fileName))
                                    card.rename(text);
                                cancelled = false;
                            }
                            Keys.onReturnPressed: finish()
                            Keys.onEnterPressed: finish()
                            Keys.onEscapePressed: {
                                cancelled = true;
                                finish();
                            }
                            onActiveFocusChanged: {
                                if (!activeFocus)
                                    finish();
                            }
                        }
                    }

                    StripButton {
                        objectName: "pinButton"
                        visible: !recorder.recording && card.canPlace
                        iconName: "pin"
                        ink: card.ink
                        on: card.floating
                        shown: card.active || card.floating
                        toolTip: card.floating ? "Back to the desktop" : "Keep in front of windows"
                        onClicked: card.togglePin()
                    }

                    StripButton {
                        objectName: "recordButton"
                        visible: !recorder.recording
                        iconName: "audio-input-microphone"
                        ink: card.ink
                        shown: card.active
                        enabled: card.note !== null && card.note.status === NoteFile.Ready
                        toolTip: "Record a voice note"
                        onClicked: card.startRecording()
                    }

                    StripButton {
                        objectName: "notesButton"
                        visible: !recorder.recording
                        iconName: "view-list-details"
                        ink: card.ink
                        shown: card.active
                        enabled: card.note !== null
                        toolTip: "Notes"
                        onClicked: picker.opened ? picker.close() : picker.open()

                        NotePicker {
                            id: picker
                            y: parent.height + Kirigami.Units.smallSpacing
                            // Left-aligned with the note; kept on screen by the popup margins
                            onAboutToShow: x = -parent.mapToItem(sheet, 0, 0).x
                            width: Math.min(Math.max(sheet.width, Kirigami.Units.gridUnit * 18), Kirigami.Units.gridUnit * 24)
                            height: Math.min(implicitHeight, Kirigami.Units.gridUnit * 20)
                            folder: NoteStore.folder
                            currentFile: card.note ? card.note.fileName : ""
                            swatchColor: card.swatchColor
                            onPicked: name => {
                                close();
                                drawLayer.save(); // still the old note's
                                card.openNote(name);
                            }
                            onNewNote: {
                                close();
                                drawLayer.save();
                                card.editOnLoad = true;
                                card.newNote();
                            }
                        }
                    }

                    QQC2.AbstractButton {
                        id: colorButton
                        visible: !recorder.recording
                        Layout.preferredWidth: Kirigami.Units.gridUnit
                        Layout.preferredHeight: Kirigami.Units.gridUnit
                        opacity: card.active ? 1 : 0
                        enabled: card.note && card.note.status !== NoteFile.Idle
                        hoverEnabled: true
                        onClicked: colorPopup.opened ? colorPopup.close() : colorPopup.open()

                        Behavior on opacity {
                            NumberAnimation { duration: Kirigami.Units.shortDuration }
                        }

                        QQC2.ToolTip.visible: hovered && !colorPopup.opened
                        QQC2.ToolTip.text: "Note color"
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                readonly property real size: colorButton.hovered ? Kirigami.Units.gridUnit * 0.8 : Kirigami.Units.gridUnit * 0.65
                                width: size
                                height: size
                                radius: size / 2
                                color: card.swatchColor(card.colorName)
                                border.width: 1
                                border.color: card.withAlpha(card.ink, 0.45)

                                Behavior on width {
                                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                                }
                                Behavior on height {
                                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                                }
                            }
                        }

                        ColorPopup {
                            id: colorPopup
                            y: parent.height + Kirigami.Units.smallSpacing
                            x: parent.width - width
                            names: card.colorOrder
                            current: card.glass ? "glass" : card.colorName
                            swatchColor: card.swatchColor
                            onPicked: name => {
                                card.note.color = name;
                                close();
                            }
                        }
                    }
                }
            }

            // --- things that need a decision ---------------------------------
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.attachError !== ""
                type: Kirigami.MessageType.Error
                text: card.attachError
                showCloseButton: true
                onVisibleChanged: {
                    if (!visible)
                        card.attachError = "";
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.createError !== "" && (!card.note || card.note.status === NoteFile.Idle)
                type: Kirigami.MessageType.Error
                text: "Could not create a note file. " + card.createError
                actions: Kirigami.Action {
                    text: "Try Again"
                    icon.name: "view-refresh"
                    onTriggered: card.retryCreate()
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.renameError !== ""
                type: Kirigami.MessageType.Error
                text: card.renameError
                showCloseButton: true
                onVisibleChanged: {
                    if (!visible)
                        card.dismissRenameError();
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Conflict
                type: Kirigami.MessageType.Warning
                text: "This note was changed somewhere else while you were typing."
                actions: [
                    Kirigami.Action {
                        text: "Keep Mine"
                        onTriggered: card.note.keepMine()
                    },
                    Kirigami.Action {
                        text: "Use Theirs"
                        onTriggered: card.note.useFile()
                    }
                ]
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Missing
                type: Kirigami.MessageType.Warning
                text: card.note ? "The note file is gone: " + card.note.path : ""
                actions: Kirigami.Action {
                    text: "Recreate"
                    icon.name: "document-new"
                    onTriggered: card.note.keepMine()
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: card.note && card.note.status === NoteFile.Error
                type: Kirigami.MessageType.Error
                text: card.note ? card.note.errorString : ""
                actions: Kirigami.Action {
                    text: "Retry"
                    icon.name: "view-refresh"
                    onTriggered: card.note.dirty ? card.note.save() : card.note.reload()
                }
            }

            // --- the text --------------------------------------------------
            QQC2.ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                QQC2.TextArea {
                    id: editor
                    objectName: "editor"

                    background: null
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    persistentSelection: true // the format bar acts on it
                    font: Kirigami.Theme.defaultFont
                    color: card.ink
                    placeholderText: "Write something…"
                    placeholderTextColor: card.withAlpha(card.ink, 0.45)
                    selectionColor: card.glass ? Kirigami.Theme.highlightColor : card.withAlpha(card.ink, 0.22)
                    selectedTextColor: card.glass ? Kirigami.Theme.highlightedTextColor : card.ink
                    leftPadding: card.textMargin
                    rightPadding: card.textMargin
                    topPadding: Kirigami.Units.smallSpacing * 2
                    // and room below the text for lines drawn further down
                    bottomPadding: Math.max(card.textMargin, drawLayer.extentBottom + card.textMargin - topPadding - contentHeight)
                    enabled: card.note && card.note.status !== NoteFile.Idle

                    NoteEditor {
                        id: noteEditor
                        objectName: "noteEditor"
                        document: editor.textDocument
                        notesFolder: NoteStore.folder
                        textWidth: Math.max(1, editor.width - editor.leftPadding - editor.rightPadding)
                        unit: Kirigami.Units.gridUnit
                        ink: card.ink
                        accent: card.accent
                        onEdited: body => {
                            if (card.note && card.loadedPath === card.note.path)
                                card.note.body = body;
                        }
                    }

                    onActiveFocusChanged: {
                        if (activeFocus)
                            return;
                        focusGrace.restart();
                        if (card.note)
                            card.note.save();
                    }
                    Keys.onPressed: event => card.handleKey(event)

                    // checkboxes, bullets, numbers, quote bars, code backgrounds
                    Repeater {
                        model: noteEditor.decorations
                        delegate: Decoration {
                            ink: card.ink
                            paper: card.glass ? Kirigami.Theme.backgroundColor : card.paper
                            offsetX: editor.leftPadding
                            offsetY: editor.topPadding
                            onToggle: block => noteEditor.toggleCheck(block)
                        }
                    }

                    // attachments, in the space their lines make
                    Repeater {
                        model: noteEditor.attachments
                        delegate: Loader {
                            id: att
                            required property var model
                            x: editor.leftPadding + model.x
                            y: editor.topPadding + model.y
                            width: model.width
                            height: model.height
                            z: 1
                            readonly property bool selected: editor.activeFocus && editor.selectionStart === editor.selectionEnd
                                && (editor.cursorPosition === model.position || editor.cursorPosition === model.position + 1)
                            sourceComponent: model.embedKind === "image" ? imageEmbed : model.embedKind === "audio" ? audioEmbed : fileEmbed

                            Component {
                                id: imageEmbed
                                EmbedImage {
                                    target: att.model.target
                                    path: att.model.path
                                    ink: card.ink
                                }
                            }
                            Component {
                                id: audioEmbed
                                EmbedAudio {
                                    target: att.model.target
                                    path: att.model.path
                                    ink: card.ink
                                    recording: recorder.recording && att.model.target === recorder.targetName
                                    elapsed: recorder.elapsed
                                }
                            }
                            Component {
                                id: fileEmbed
                                EmbedFile {
                                    target: att.model.target
                                    path: att.model.path
                                    ink: card.ink
                                }
                            }

                            // the attachment is selected: Backspace or Delete removes it
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -2
                                visible: att.selected
                                color: "transparent"
                                radius: Kirigami.Units.cornerRadius
                                border.width: 2
                                border.color: card.accent
                            }
                        }
                    }

                    // the drawing, over the text and everything in it
                    Drawing {
                        id: drawLayer
                        objectName: "drawing"
                        width: editor.width
                        height: Math.max(editor.height, scroll.height)
                        z: 2
                        visible: !empty || editing
                        editing: card.drawMode
                        notesFolder: NoteStore.folder
                        target: card.note ? card.note.drawing : ""
                        newName: card.note ? NoteStore.titleOf(card.note.fileName) + " drawing.svg" : "Drawing.svg"
                        ink: card.ink
                        accent: card.accent
                        onCreated: name => {
                            if (card.note)
                                card.note.drawing = name;
                        }
                        onRemoved: {
                            if (card.note)
                                card.note.drawing = "";
                        }
                        onExitRequested: card.stopDrawing()
                        onErrorStringChanged: {
                            if (errorString !== "")
                                card.attachError = errorString;
                        }
                    }

                    Component.onCompleted: {
                        card.loadNote();
                        // recordings a shell left behind when it went away
                        if (recorder.recoverLeftovers(NoteStore.folder).length > 0)
                            noteEditor.refreshAttachments();
                    }

                    Connections {
                        target: card.note
                        function onReloaded() {
                            card.loadNote();
                        }
                    }
                }
            }

            // --- formats, while writing ------------------------------------
            FormatBar {
                id: formatBar
                objectName: "formatBar"
                Layout.fillWidth: true
                Layout.preferredHeight: card.writing && !card.drawMode ? implicitHeight : 0
                Layout.rightMargin: card.canPlace ? grip.width : 0
                visible: Layout.preferredHeight > 0
                looks: card.looks
                ink: card.ink
                onFormat: f => card.applyFormat(f)
                onBlockType: t => card.applyBlockType(t)
                onLink: card.editLink()
                onDraw: card.startDrawing()
                onMenuClosed: editor.forceActiveFocus()
                onTouched: editor.forceActiveFocus()

                Behavior on Layout.preferredHeight {
                    NumberAnimation { duration: Kirigami.Units.shortDuration; easing.type: Easing.OutCubic }
                }
            }

            // --- tools, while drawing --------------------------------------
            DrawBar {
                id: drawBar
                objectName: "drawBar"
                Layout.fillWidth: true
                Layout.preferredHeight: card.drawMode ? implicitHeight : 0
                Layout.rightMargin: card.canPlace ? grip.width : 0
                visible: Layout.preferredHeight > 0
                drawing: drawLayer
                ink: card.ink
                onDone: card.stopDrawing()
                onTouched: drawLayer.forceActiveFocus()

                Behavior on Layout.preferredHeight {
                    NumberAnimation { duration: Kirigami.Units.shortDuration; easing.type: Easing.OutCubic }
                }
            }
        }
    }

    // --- links ------------------------------------------------------------------
    // On a link: where it goes, and what to do with it
    QQC2.Popup {
        id: linkCard
        objectName: "linkCard"
        readonly property rect caret: editor.cursorRectangle
        visible: card.linkHere !== null && !linkEditor.opened
        x: Math.max(0, Math.min(card.width - width, editor.mapToItem(card, caret.x, 0).x - width / 2))
        y: editor.mapToItem(card, 0, caret.y + caret.height).y + Kirigami.Units.smallSpacing
        closePolicy: QQC2.Popup.NoAutoClose
        focus: false
        padding: Kirigami.Units.smallSpacing
        width: Math.min(card.width - Kirigami.Units.gridUnit, linkRow.implicitWidth + padding * 2)

        background: Kirigami.ShadowedRectangle {
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            color: Kirigami.Theme.backgroundColor
            radius: Kirigami.Units.cornerRadius * 2
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)
            shadow.size: Kirigami.Units.gridUnit * 0.5
            shadow.yOffset: 2
            shadow.color: Qt.rgba(0, 0, 0, 0.35)
        }

        contentItem: RowLayout {
            id: linkRow
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 10
                Layout.leftMargin: Kirigami.Units.smallSpacing
                text: !card.linkHere ? "" : card.linkHere.kind === "note" && card.linkHere.url === "" ? card.linkHere.href + " (not found)" : card.linkHere.href
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font: Kirigami.Theme.smallFont
                opacity: 0.8
            }
            QQC2.ToolButton {
                objectName: "openLink"
                focusPolicy: Qt.NoFocus
                icon.name: card.linkHere && card.linkHere.kind === "note" ? "go-jump" : "globe"
                text: "Open"
                enabled: card.linkHere !== null && card.linkHere.url !== ""
                onClicked: Qt.openUrlExternally(card.linkHere.url)
            }
            QQC2.ToolButton {
                focusPolicy: Qt.NoFocus
                icon.name: "document-edit"
                display: QQC2.AbstractButton.IconOnly
                text: "Edit"
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: text
                onClicked: card.editLink()
            }
            QQC2.ToolButton {
                objectName: "removeLink"
                focusPolicy: Qt.NoFocus
                icon.name: "edit-delete-remove"
                display: QQC2.AbstractButton.IconOnly
                text: "Remove link"
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: text
                onClicked: noteEditor.setLink(editor.cursorPosition, editor.cursorPosition, "")
            }
        }
    }

    // Making or changing a link: a web address or a note's name
    QQC2.Popup {
        id: linkEditor
        objectName: "linkEditor"
        property int start
        property int end
        property string initial
        x: Kirigami.Units.smallSpacing * 2
        y: Math.max(0, Math.min(card.height - height, editor.mapToItem(card, 0, editor.cursorRectangle.y + editor.cursorRectangle.height).y + Kirigami.Units.smallSpacing))
        width: card.width - Kirigami.Units.smallSpacing * 4
        padding: Kirigami.Units.smallSpacing * 2
        focus: true
        onOpened: {
            linkField.text = initial;
            linkField.selectAll();
            linkField.forceActiveFocus();
        }
        onClosed: editor.forceActiveFocus()

        background: Kirigami.ShadowedRectangle {
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            color: Kirigami.Theme.backgroundColor
            radius: Kirigami.Units.cornerRadius * 2
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)
            shadow.size: Kirigami.Units.gridUnit * 0.5
            shadow.yOffset: 2
            shadow.color: Qt.rgba(0, 0, 0, 0.35)
        }

        contentItem: QQC2.TextField {
            id: linkField
            objectName: "linkField"
            placeholderText: "Web address or note name"
            onAccepted: {
                const to = noteEditor.setLink(linkEditor.start, linkEditor.end, text);
                linkEditor.close();
                editor.cursorPosition = to;
            }
            Keys.onEscapePressed: linkEditor.close()
        }
    }

    // The corner: drag it to resize the note
    Item {
        id: grip
        objectName: "resizeGrip"
        visible: card.canPlace && (card.active || card.resizing)
        anchors.right: sheet.right
        anchors.bottom: sheet.bottom
        width: Math.round(Kirigami.Units.gridUnit * 0.9)
        height: width
        z: 3
        opacity: gripArea.containsMouse || card.resizing ? 0.9 : 0.45

        Behavior on opacity {
            NumberAnimation { duration: Kirigami.Units.shortDuration }
        }

        // two short diagonal strokes, like a sheet's corner
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: card.ink
                strokeWidth: 1.2
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                startX: grip.width * 0.85
                startY: grip.height * 0.35
                PathLine { x: grip.width * 0.35; y: grip.height * 0.85 }
                PathMove { x: grip.width * 0.85; y: grip.height * 0.6 }
                PathLine { x: grip.width * 0.6; y: grip.height * 0.85 }
            }
        }
        MouseArea {
            id: gripArea
            anchors.fill: parent
            anchors.margins: -Kirigami.Units.smallSpacing // easier to catch
            hoverEnabled: true
            cursorShape: Qt.SizeFDiagCursor
            onPressed: mouse => card.resizeStart(this, mouse, card.edgeRight | card.edgeBottom)
            onPositionChanged: mouse => card.resizeTo(this, mouse)
            onReleased: card.settle()
            onCanceled: card.settle()
        }
    }

    // Every side and corner resizes too: thin bands around the paper, felt by
    // the mouse's shape rather than seen
    Repeater {
        // the sides a band pulls; where it sits follows from them (kept out of
        // the model, so a band isn't rebuilt under the mouse while it resizes)
        model: card.canPlace ? [card.edgeLeft, card.edgeRight, card.edgeTop, card.edgeBottom,
                                 card.edgeLeft | card.edgeTop, card.edgeRight | card.edgeTop, card.edgeLeft | card.edgeBottom] : []
        delegate: MouseArea {
            required property int modelData
            readonly property bool pullsLeft: modelData & card.edgeLeft
            readonly property bool pullsRight: modelData & card.edgeRight
            readonly property bool pullsTop: modelData & card.edgeTop
            readonly property bool pullsBottom: modelData & card.edgeBottom
            readonly property bool corner: (pullsLeft || pullsRight) && (pullsTop || pullsBottom)
            objectName: "edge" + modelData
            x: pullsRight ? card.width - width : pullsLeft ? 0 : card.cornerSize
            y: pullsBottom ? card.height - height : pullsTop ? 0 : card.cornerSize
            width: corner ? card.cornerSize : (pullsLeft || pullsRight) ? card.edgeSize : card.width - 2 * card.cornerSize
            height: corner ? card.cornerSize : (pullsTop || pullsBottom) ? card.edgeSize : card.height - 2 * card.cornerSize
            z: 3
            hoverEnabled: true
            cursorShape: !corner ? (pullsLeft || pullsRight ? Qt.SizeHorCursor : Qt.SizeVerCursor)
                                 : ((pullsLeft && pullsTop) || (pullsRight && pullsBottom) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor)
            onPressed: mouse => card.resizeStart(this, mouse, modelData)
            onPositionChanged: mouse => card.resizeTo(this, mouse)
            onReleased: card.settle()
            onCanceled: card.settle()
            Component.onDestruction: {
                if (pressed)
                    card.settle();
            }
        }
    }
    // the outer band: the card's margin around the paper and a little of it
    readonly property real edgeSize: Kirigami.Units.smallSpacing + 3
    readonly property real cornerSize: Math.round(Kirigami.Units.gridUnit * 0.8)

    // Where dropped files will land
    Rectangle {
        anchors.fill: sheet
        visible: drop.containsDrag
        radius: card.radius
        color: card.withAlpha(card.accent, 0.12)
        border.width: 2
        border.color: card.accent

        Text {
            anchors.centerIn: parent
            text: "Drop to attach"
            font: Kirigami.Theme.defaultFont
            color: card.ink
        }
    }
}
