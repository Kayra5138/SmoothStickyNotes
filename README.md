# Smooth Sticky Notes

Sticky notes for the KDE Plasma 6 desktop. Each note is a desktop widget (not a
window), so it stays put across restarts and stays visible on "Peek at Desktop".
Each note is a plain Markdown file in a notes folder (by default
`~/Documents/Sticky Notes`; point it into an Obsidian vault and Obsidian,
Syncthing and the phone see the same notes).

Developed on [Codeberg](https://codeberg.org/Kayra5138/SmoothStickyNotes);
[GitHub](https://github.com/Kayra5138/SmoothStickyNotes) is a mirror.

![Three notes on a desktop: a checklist with a picture, a shopping list, and a note with a link and a voice note, its format bar open](docs/screenshot.png)

## Install

On Arch Linux and its relatives (CachyOS, EndeavourOS, Manjaro…), the ready
package from the [latest release](https://codeberg.org/Kayra5138/SmoothStickyNotes/releases/latest)
(pacman brings in what it needs):

```bash
sudo pacman -U https://codeberg.org/Kayra5138/SmoothStickyNotes/releases/download/v0.3.0/plasma6-applets-smooth-sticky-notes-0.3.0-1-x86_64.pkg.tar.zst
```

An AUR package is on its way (its recipe is in `packaging/arch`).

From source (needs cmake, Qt 6, Kirigami and Plasma 6):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF
```

```bash
cmake --build build
```

```bash
sudo cmake --install build
```

Then restart Plasma (or log out and in) and right-click the desktop →
**Add Widgets…** → **Smooth Sticky Note**. Voice notes need PipeWire
(`pw-record`, `pw-play`); ffmpeg lets them play any format and seek.

For development, `scripts/install.sh` builds, runs the tests and installs into
your home folder; `scripts/reload-plasma.sh` restarts Plasma to load it.

## Using it

- The note is always shown as it looks, and you write right there: there is no
  separate editing mode. Markdown markers never show, and typing them makes no
  format: `*`, `#` or `- [ ]` typed in stay those characters (they are saved
  escaped, so Obsidian shows them the same).
- Formats come from the format bar under the text (while you write) or from
  shortcuts, on the selection or on the cursor's lines:

  | | |
  |---|---|
  | Bold, italic, code | Ctrl+B, Ctrl+I, Ctrl+E |
  | Strikethrough, highlight | Ctrl+Shift+X, Ctrl+Shift+H |
  | Link (web address or note name) | Ctrl+K |
  | Heading 1–3, back to text | Ctrl+1, 2, 3, Ctrl+0 |
  | Checklist, tick | Ctrl+Enter |
  | Indent, outdent a list item | Tab, Shift+Tab |

  With nothing selected, Ctrl+B and the like apply to what you type next.
- Enter continues a list; Enter on an empty item ends it (or moves it out a
  level); Shift+Enter starts a line inside the item. Backspace at the start of
  an item takes away its bullet or box first.
- Checkboxes tick with a click. On a link, a small card offers Open, Edit and
  Remove; a note link opens the note in Obsidian.
- Move a note by dragging its top strip; resize it from any side or corner.
- The pin keeps a note in front of your windows (in the shell's top layer:
  full-screen windows still cover it). It stays where it is, can be moved and
  resized there too, stays pinned across restarts, and goes back onto the
  desktop where it last was when you unpin it.
- Hover the note for its top strip: the note's name (click to rename it), voice
  recording, the note list (search, open another note here, or start a new
  one) and the color.
- Attachments, as in Obsidian: drop files on a note, or paste a picture or
  copied files with Ctrl+V. They are copied into the vault's attachment folder
  (Obsidian's "attachmentFolderPath", `_ekler` in Emporio) and linked as
  `![[name]]` on a line of their own. Pictures show in the note (click to open),
  sound gets a small player, other files a chip that opens them. An attachment
  is one piece: Backspace or Delete next to it selects it, again removes it;
  typing on its line starts a new line under it. A link to a file that isn't
  there (yet: Syncthing may still be bringing it) says so and looks again every
  few seconds.
- Draw over the note: the brush at the end of the format bar turns the whole
  note into a sheet to draw on, over the text and everything in it (Esc or the
  brush again goes back to writing). A pen, a brush that thickens as you slow
  down (or as you press harder with a pen tablet) and a marker, each with its
  own color (from a palette, or any color with the picker) and three
  thicknesses; an eraser that takes away only what it passes over; and a lasso
  that selects lines to move, resize by a corner, or delete (Ctrl+A selects
  everything, Del deletes). Ctrl+Z and Ctrl+Shift+Z undo and redo; erasing
  everything asks first, and can be undone too. The
  drawing scrolls with the text and keeps its place when the note is resized;
  drawing below the text makes the note longer.
- The microphone records a voice note (`Voice note <date> <time>.mp3`, mono
  MP3); stop attaches it, the bin discards it.
- Lines Markdown-wise beyond the bar (code blocks, tables, rules, html) show
  as they are written, in a fixed-width font, and are edited as such.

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
  - `Md` (mdline) reads a note line by line as Obsidian would (what is visible,
    how it looks) and writes a changed line back, escaping literal characters,
    then reads its own output again to check it says the same thing; when
    Markdown can't, it falls back to `<b>`, `<i>`, `<s>`, `<mark>`.
  - `NoteEditor` holds the note in the text document as visible text with its
    looks as character and line properties (so undo covers formats), draws
    the looks with a highlighter, keeps attachments as single object
    characters sized to the width, and tells QML where to draw checkboxes,
    bullets, quote bars and attachments. Every change goes back as Markdown:
    a line you didn't touch is written exactly as it was read, byte for byte.
  - `NoteListModel` lists the folder's notes for the note list.
  - `Vault` finds the Obsidian vault, its attachment folder and the file an
    embed points to, and copies dropped or pasted files in.
  - `Drawing` keeps the lines drawn over a note, draws them smoothed, and
    handles the pen, brush, marker, eraser and lasso, with undo. A tablet
    pen's own events reach only the window, so it takes them there, where
    nothing else (an open popup) is over it. It saves them as an
    SVG attachment half a second after a change (atomically) and watches it,
    so every widget showing the note draws the same.
  - `Recorder` and `AudioPlayer` run `pw-record`, and `ffmpeg` piped into
    `pw-play`, as separate processes: no audio code runs inside plasmashell.
    `ffprobe` gives the length. Without ffmpeg, `pw-play` plays the file
    itself (no seeking, fewer formats).
  - `NoteStore` holds the notes folder shared by all notes
    (`~/.config/stickynotesrc`, key `Folder`, default
    `~/Documents/Sticky Notes`) and creates new note files.

## Note files

```markdown
---
color: yellow
created: 2026-12-03T18:15
---
The note text, as Markdown.
```

`color` is one of `glass` (default, follows the Plasma theme), `yellow`,
`orange`, `pink`, `purple`, `blue`, `green`, or `"#rrggbb"`. A note with a
drawing links it with `drawing: "[[<note> drawing.svg]]"`: an SVG in the
attachment folder that any program shows (Obsidian too, as a link in the
note's properties, and it follows a rename there). Each line in it keeps the
points it was drawn through (`data-points`; a brush also its pressures and
width, and its outline as the path), which is what the widget reads back. When everything is erased, the file goes to the trash and the link goes
away. Other frontmatter keys are kept as they are. New notes are named `Note <date> <time>.md` and are
never renamed automatically. Renaming from the widget renames the file (links
to the old name in other notes are not updated). Removing a widget does not
delete its file.

If unsaved edits cannot be written when a widget goes away (conflict, missing
file), they are kept as `<name> (unsaved <time>).md` next to the note.

## Tests

`scripts/install.sh` runs them all before installing.

```bash
QT_QPA_PLATFORM=offscreen build/tst_mdline
```

```bash
QT_QPA_PLATFORM=offscreen build/tst_noteeditor
```

```bash
QT_QPA_PLATFORM=offscreen build/tst_notefile
```

```bash
QT_QPA_PLATFORM=offscreen build/tst_drawing
```

```bash
native/tests/run-qml-tests.sh
```

The QML tests drive the note card with real clicks and keys, on a throwaway
config and vault. Neither suite records or plays real sound: they swap in fake
programs that behave like pw-record and pw-play.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
