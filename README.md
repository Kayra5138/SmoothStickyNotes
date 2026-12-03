# Smooth Sticky Notes

Sticky notes for the KDE Plasma 6 desktop. Each note is a desktop widget (not a
window), so it stays put across restarts and stays visible on "Peek at Desktop".
Each note is a plain Markdown file in a notes folder, so Obsidian, Syncthing and
the phone see the same notes.

## Install

```bash
scripts/install.sh
scripts/reload-plasma.sh
```

Then right-click the desktop → **Add Widgets…** → **Smooth Sticky Note**.

## Using it

- The note shows formatted Markdown. Click the text to edit the raw Markdown
  there; Esc or clicking elsewhere shows it formatted again.
- Checkboxes (`- [ ]`) tick with a click, right in the formatted view.
- While editing: Enter continues a list, a checklist or a quote; Enter on an
  empty item ends it; Shift+Enter is a plain new line; Ctrl+Enter turns the
  line into a checkbox, or ticks it.
- Hover the note for its top strip: the note's name (click to rename it), the
  note list (search, open another note here, or start a new one) and the color.
- Line breaks show as line breaks, as in Obsidian. `[[links]]` show as their
  text.
- Attachments, as in Obsidian: drop files on a note, or paste a picture or
  copied files with Ctrl+V while editing. They are copied into the vault's
  attachment folder (Obsidian's "attachmentFolderPath", `_ekler` in Emporio)
  and linked as `![[name]]` on a line of their own. Pictures show in the note
  (click to open), sound gets a small player, other files a chip that opens
  them. A link to a file that isn't there (yet: Syncthing may still be
  bringing it) says so and looks again every few seconds.
- The microphone on the top strip records a voice note (`Voice note <date>
  <time>.mp3`, mono MP3); stop attaches it, the bin discards it.

Needs: cmake, ninja (optional), Qt 6 (Core, Gui, Qml, Quick, Test), Plasma 6,
PipeWire (`pw-record`, `pw-play`); ffmpeg for playing any format and seeking.

## How it works

- `applet/`: the widget (QML). It remembers only which file it shows
  (`noteFile`); Plasma keeps its position and size.
- `native/`: the `StickyNotes.Core` QML plugin (Qt Core only, small on purpose,
  it runs inside plasmashell).
  - `NoteFile` loads one note, saves edits 600 ms after typing stops and when
    the note loses focus, writes atomically (`QSaveFile`), and watches the file
    and its folder. A change made elsewhere reloads the note; if it arrives
    while there are unsaved edits, the note shows a conflict and writes nothing
    until you pick **Keep Mine** or **Use Theirs**.
  - `MarkdownTools` splits the text into blocks for the formatted view
    (headings, checkboxes, bullets, quotes, other Markdown) and does the list
    editing; `MarkdownHighlighter` colors the raw text while editing.
  - `NoteListModel` lists the folder's notes for the note list.
  - `Vault` finds the Obsidian vault, its attachment folder and the file an
    embed points to, and copies dropped or pasted files in.
  - `Recorder` and `AudioPlayer` run `pw-record`, and `ffmpeg` piped into
    `pw-play`, as separate processes: no audio code runs inside plasmashell.
    `ffprobe` gives the length. Without ffmpeg, `pw-play` plays the file
    itself (no seeking, fewer formats).
  - `NoteStore` holds the notes folder shared by all notes
    (`~/.config/stickynotesrc`, key `Folder`, default
    `~/Desktop/Emporio/stickynotes`) and creates new note files.

## Note files

```markdown
---
color: yellow
created: 2026-12-03T18:15
---
The note text, as Markdown.
```

`color` is one of `glass` (default, follows the Plasma theme), `yellow`,
`orange`, `pink`, `purple`, `blue`, `green`, or `"#rrggbb"`. Other frontmatter
keys are kept as they are. New notes are named `Note <date> <time>.md` and are
never renamed automatically. Renaming from the widget renames the file (links
to the old name in other notes are not updated). Removing a widget does not
delete its file.

If unsaved edits cannot be written when a widget goes away (conflict, missing
file), they are kept as `<name> (unsaved <time>).md` next to the note.

## Tests

`scripts/install.sh` runs both before installing.

```bash
QT_QPA_PLATFORM=offscreen build/tst_notefile
```

```bash
native/tests/run-qml-tests.sh
```

The QML tests drive the note card with real clicks and keys, on a throwaway
config and vault. Neither suite records or plays real sound: they swap in fake
programs that behave like pw-record and pw-play.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
