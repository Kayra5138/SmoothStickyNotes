import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import StickyNotes.Core
import "Time.js" as Time

// The note itself: a sheet of paper with a thin top strip (title, note
// picker, color), messages when something needs a decision, and the text.
// The text is shown formatted; clicking it switches to the raw Markdown, and
// leaving the editor (Esc, or clicking elsewhere) switches back.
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

    // Raw Markdown in the editor, or the formatted view
    property bool editing: false
    // The next note that loads opens in the editor (a new note)
    property bool editOnLoad: false
    readonly property var blocks: !editing && note ? MarkdownTools.blocks(note.body) : []
    readonly property bool active: hover.hovered || colorPopup.opened || picker.opened || titleField.activeFocus || recorder.recording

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

    function editAt(position) {
        if (!note || note.status === NoteFile.Idle)
            return;
        editing = true;
        editor.pull();
        editor.forceActiveFocus();
        editor.cursorPosition = Math.max(0, Math.min(position, editor.length));
    }

    // Puts "![[…]]" lines into the note: under the cursor's line while
    // editing, otherwise at the end
    function insertEmbeds(embeds) {
        if (!note || !embeds || embeds.length === 0)
            return;
        const lines = embeds.join("\n");
        if (editing) {
            const pos = editor.cursorPosition;
            const end = editor.lineEnd(pos);
            const text = (editor.lineStart(pos) === end ? "" : "\n") + lines;
            editor.insert(end, text);
            editor.cursorPosition = end + text.length;
            return;
        }
        const body = note.body;
        note.body = body + (body === "" || body.endsWith("\n") ? "" : "\n") + lines;
        note.save();
    }

    function attach(result) {
        insertEmbeds(result.embeds);
        attachError = result.error;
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

    Recorder {
        id: recorder
        objectName: "recorder"
        onFinished: embed => card.insertEmbeds([embed])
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

                            MouseArea {
                                id: titleArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.IBeamCursor
                                onClicked: card.startRename()
                            }
                            QQC2.ToolTip.visible: titleArea.containsMouse
                            QQC2.ToolTip.text: "Rename (links to the old name are not updated)"
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay * 2
                        }

                        QQC2.TextField {
                            id: titleField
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
                        objectName: "recordButton"
                        visible: !recorder.recording
                        iconName: "audio-input-microphone"
                        ink: card.ink
                        shown: card.active
                        enabled: card.note !== null && card.note.status === NoteFile.Ready
                        toolTip: "Record a voice note"
                        onClicked: recorder.start(NoteStore.folder)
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
                                card.openNote(name);
                            }
                            onNewNote: {
                                close();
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

            // --- the text, formatted ------------------------------------------
            QQC2.ScrollView {
                id: viewScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !card.editing
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff
                contentWidth: availableWidth

                Item {
                    width: viewScroll.availableWidth
                    // The scrolled size is the text's; the item also covers the
                    // empty space below it, for clicks (not via implicitHeight:
                    // that would loop through the scrollbar's width)
                    implicitHeight: blockColumn.implicitHeight + blockColumn.y + card.textMargin
                    height: Math.max(implicitHeight, viewScroll.availableHeight)

                    // Empty space below the text: edit at the end
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.IBeamCursor
                        onClicked: card.editAt(card.note ? card.note.body.length : 0)
                    }

                    Text {
                        x: card.textMargin
                        y: blockColumn.y
                        visible: card.blocks.length === 0
                        text: "Write something…"
                        font: Kirigami.Theme.defaultFont
                        color: card.withAlpha(card.ink, 0.45)
                    }

                    Column {
                        id: blockColumn
                        x: card.textMargin
                        y: Kirigami.Units.smallSpacing * 2
                        width: parent.width - card.textMargin * 2
                        spacing: Math.round(Kirigami.Units.smallSpacing / 2)

                        Repeater {
                            model: card.blocks

                            delegate: NoteBlock {
                                width: blockColumn.width
                                ink: card.ink
                                accent: card.accent
                                checkInk: card.glass ? Kirigami.Theme.backgroundColor : card.paper
                                onToggle: line => card.note.toggleTask(line)
                                onEdit: offset => card.editAt(offset)
                            }
                        }
                    }
                }
            }

            // --- the text, raw ------------------------------------------------
            QQC2.ScrollView {
                id: editScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: card.editing
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                QQC2.TextArea {
                    id: editor
                    objectName: "editor"

                    property bool syncing: false

                    background: null
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    font: Kirigami.Theme.defaultFont
                    color: card.ink
                    placeholderText: "Write something…"
                    placeholderTextColor: card.withAlpha(card.ink, 0.45)
                    selectionColor: card.glass ? Kirigami.Theme.highlightColor : card.withAlpha(card.ink, 0.22)
                    selectedTextColor: card.glass ? Kirigami.Theme.highlightedTextColor : card.ink
                    leftPadding: card.textMargin
                    rightPadding: card.textMargin
                    topPadding: Kirigami.Units.smallSpacing * 2
                    bottomPadding: card.textMargin
                    enabled: card.note && card.note.status !== NoteFile.Idle

                    MarkdownHighlighter {
                        document: editor.textDocument
                        ink: card.ink
                        accent: card.accent
                    }

                    // Only typing changes the note: the document also reports
                    // "changes" when it is merely recolored (highlighter), and
                    // then this text may be stale
                    onTextChanged: {
                        if (!syncing && card.editing && card.note)
                            card.note.body = text;
                    }
                    onActiveFocusChanged: {
                        if (activeFocus)
                            return;
                        if (card.note)
                            card.note.save();
                        card.editing = false;
                    }
                    Keys.onEscapePressed: focus = false
                    // Ctrl+V with a picture or copied files attaches them
                    Keys.onPressed: event => {
                        if (event.matches(StandardKey.Paste) && Vault.clipboardHasAttachment()) {
                            card.attach(Vault.pasteFromClipboard(NoteStore.folder));
                            event.accepted = true;
                        }
                    }
                    Keys.onReturnPressed: event => onReturn(event)
                    Keys.onEnterPressed: event => onReturn(event)

                    function lineStart(pos) {
                        return text.lastIndexOf("\n", pos - 1) + 1;
                    }
                    function lineEnd(pos) {
                        const e = text.indexOf("\n", pos);
                        return e < 0 ? text.length : e;
                    }

                    // Enter continues a list or quote, Enter on an empty item
                    // ends it; Ctrl+Enter turns the line into a task or ticks it
                    function onReturn(event) {
                        if (event.modifiers & Qt.ControlModifier) {
                            cycleTask();
                            return;
                        }
                        if ((event.modifiers & Qt.ShiftModifier) || selectedText !== "") {
                            event.accepted = false;
                            return;
                        }
                        const pos = cursorPosition;
                        const c = MarkdownTools.continuation(text.slice(lineStart(pos), pos));
                        if (c.insert !== undefined) {
                            insert(pos, c.insert);
                            cursorPosition = pos + c.insert.length;
                        } else if (c.remove !== undefined) {
                            remove(pos - c.remove, pos);
                        } else {
                            event.accepted = false;
                        }
                    }
                    function cycleTask() {
                        const pos = cursorPosition;
                        const s = lineStart(pos);
                        const e = lineEnd(pos);
                        const line = text.slice(s, e);
                        const changed = MarkdownTools.cycleTask(line);
                        if (changed === line)
                            return;
                        remove(s, e);
                        insert(s, changed);
                        cursorPosition = Math.max(s, Math.min(s + changed.length, pos + changed.length - line.length));
                    }

                    function pull() {
                        if (!card.note || text === card.note.body)
                            return;
                        syncing = true;
                        const pos = cursorPosition;
                        text = card.note.body;
                        cursorPosition = Math.min(pos, length);
                        syncing = false;
                    }
                    Component.onCompleted: pull()

                    Connections {
                        target: card.note
                        function onReloaded() {
                            editor.pull();
                            if (card.editOnLoad) {
                                card.editOnLoad = false;
                                card.editAt(editor.length);
                            }
                        }
                    }
                }
            }
        }
    }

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
