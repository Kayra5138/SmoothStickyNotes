#include "noteeditor.h"
#include "vault.h"

#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

class TestNoteEditor : public QObject
{
    Q_OBJECT

private:
    QTextDocument *doc = nullptr;
    NoteEditor *ed = nullptr;

    // The body after pending changes are written
    QString body()
    {
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        return ed->markdown();
    }
    int posOf(const QString &needle, int offset = 0) { return int(doc->toPlainText().indexOf(needle)) + offset; }
    // What a text edit does when a key is typed: insert with the cursor's format
    void type(int pos, const QString &text)
    {
        QTextCursor c(doc);
        c.setPosition(pos);
        c.insertText(text);
    }
    void load(const QString &md) { ed->load(md); }

private Q_SLOTS:
    void init()
    {
        doc = new QTextDocument;
        doc->setTextWidth(400);
        ed = new NoteEditor;
        ed->setTextDocument(doc);
    }
    void cleanup()
    {
        delete ed;
        delete doc;
    }

    void loadWritesTheSameBytes_data()
    {
        QTest::addColumn<QString>("md");
        QTest::newRow("plain") << "hello";
        QTest::newRow("empty") << "";
        QTest::newRow("trailing newline") << "a\nb\n";
        QTest::newRow("crlf") << "a\r\n- [ ] b\r\n";
        QTest::newRow("odd markup") << "__under__ and *star*\n* star bullet\n+ plus\n1) paren\n  - two-space nest";
        QTest::newRow("raw") << "```js\nlet x = 1;\n```\n| a | b |\n|---|---|\n---\nafter";
        QTest::newRow("embeds") << "![[photo.png|300]]\n![x](a%20b.png)\n![[Note]]";
        QTest::newRow("trailing spaces") << "line  \n- [x]  spaced";
        QTest::newRow("tabs") << "- a\n\t- b\n\t\t- [ ] c";
        QTest::newRow("quotes") << "> a\n> > b\n> - [ ] c";
        QTest::newRow("obsidian") << "#tag ==mark== %%c%% $x$ [[A|B]] ^[fn] <span>h</span> &amp;";
    }
    void loadWritesTheSameBytes()
    {
        QFETCH(QString, md);
        QSignalSpy edited(ed, &NoteEditor::edited);
        load(md);
        QCOMPARE(ed->rewrite(), md);
        QCOMPARE(body(), md);
        QCOMPARE(edited.count(), 0); // loading is not an edit
    }

    // A card made after its note was read: the text comes before the document
    void loadBeforeTheDocument()
    {
        NoteEditor late;
        late.load(QStringLiteral("- [ ] early"));
        QCOMPARE(late.markdown(), QStringLiteral("- [ ] early"));
        QTextDocument d;
        late.setTextDocument(&d);
        QCOMPARE(d.toPlainText(), QStringLiteral("early"));
        QCOMPARE(late.rewrite(), QStringLiteral("- [ ] early"));
    }

    void typingKeepsMarkersLiteral()
    {
        load(QStringLiteral("**bold** text\nsecond"));
        QSignalSpy edited(ed, &NoteEditor::edited);
        type(posOf(QStringLiteral("bold"), 4), QStringLiteral("er")); // inherits bold
        QCOMPARE(body(), QStringLiteral("**bolder** text\nsecond"));
        type(doc->toPlainText().size(), QStringLiteral(" *not* # x"));
        QCOMPARE(body(), QStringLiteral("**bolder** text\nsecond \\*not\\* # x"));
        type(posOf(QStringLiteral("second")), QStringLiteral("# "));
        QCOMPARE(body(), QStringLiteral("**bolder** text\n\\# second \\*not\\* # x"));
        QVERIFY(edited.count() >= 1);
    }

    void untouchedLinesStayAsTheyWere()
    {
        load(QStringLiteral("__a__\n* b\nplain"));
        type(doc->toPlainText().size(), QStringLiteral("!"));
        QCOMPARE(body(), QStringLiteral("__a__\n* b\nplain!"));
        type(posOf(QStringLiteral("b"), 1), QStringLiteral("c"));
        QCOMPARE(body(), QStringLiteral("__a__\n* bc\nplain!")); // its own marker kept
    }

    void formats()
    {
        load(QStringLiteral("one two three"));
        const int s = posOf(QStringLiteral("two")), e = s + 3;
        ed->toggleFormat(s, e, Md::Bold);
        QCOMPARE(body(), QStringLiteral("one **two** three"));
        ed->toggleFormat(s - 2, e, Md::Italic); // "e two": the space doesn't count
        QCOMPARE(body(), QStringLiteral("on*e **two***** three").replace(QLatin1String("*e **two*****"), QLatin1String("*e **two***")));
        ed->toggleFormat(s, e, Md::Bold);
        ed->toggleFormat(s - 2, e, Md::Italic);
        QCOMPARE(body(), QStringLiteral("one two three"));
        doc->undo();
        doc->undo();
        QCOMPARE(body(), QStringLiteral("on*e **two*** three"));
    }

    void pendingFormat()
    {
        load(QStringLiteral("plain"));
        const int end = 5;
        QVERIFY(!ed->ownsTyping(end));
        ed->toggleFormat(end, end, Md::Bold);
        QVERIFY(ed->ownsTyping(end));
        QCOMPARE(ed->stateAt(end).value(QStringLiteral("bold")).toBool(), true);
        const int after = ed->insertText(end, end, QStringLiteral(" loud"));
        QCOMPARE(after, 10);
        type(after, QStringLiteral("er")); // continues bold
        QCOMPARE(body(), QStringLiteral("plain **louder**"));
    }

    void blockTypes()
    {
        load(QStringLiteral("a\nb\nc"));
        ed->setBlockType(0, posOf(QStringLiteral("c")), QStringLiteral("task"));
        QCOMPARE(body(), QStringLiteral("- [ ] a\n- [ ] b\n- [ ] c"));
        ed->setBlockType(0, posOf(QStringLiteral("c")), QStringLiteral("task")); // again: back
        QCOMPARE(body(), QStringLiteral("a\nb\nc"));
        ed->setBlockType(0, posOf(QStringLiteral("c")), QStringLiteral("ordered"));
        QCOMPARE(body(), QStringLiteral("1. a\n2. b\n3. c"));
        ed->setBlockType(0, 0, QStringLiteral("h2"));
        QCOMPARE(body(), QStringLiteral("## a\n2. b\n3. c"));
        ed->setBlockType(posOf(QStringLiteral("b")), posOf(QStringLiteral("b")), QStringLiteral("quote"));
        QCOMPARE(body(), QStringLiteral("## a\n> 2. b\n3. c"));
        ed->toggleTasks(posOf(QStringLiteral("c")), posOf(QStringLiteral("c")));
        QCOMPARE(body(), QStringLiteral("## a\n> 2. b\n- [ ] c"));
        ed->toggleTasks(posOf(QStringLiteral("c")), posOf(QStringLiteral("c")));
        QCOMPARE(body(), QStringLiteral("## a\n> 2. b\n- [x] c"));
        ed->toggleCheck(2);
        QCOMPARE(body(), QStringLiteral("## a\n> 2. b\n- [ ] c"));
        ed->indent(posOf(QStringLiteral("c")), posOf(QStringLiteral("c")), 1);
        QCOMPARE(body(), QStringLiteral("## a\n> 2. b\n\t- [ ] c"));
    }

    void enterKey()
    {
        load(QStringLiteral("- [x] milk"));
        int pos = ed->returnPressed(4, 4, false); // after "milk"
        QCOMPARE(pos, 5);
        type(pos, QStringLiteral("eggs"));
        QCOMPARE(body(), QStringLiteral("- [x] milk\n- [ ] eggs"));
        pos = ed->returnPressed(doc->toPlainText().size(), doc->toPlainText().size(), false);
        pos = ed->returnPressed(pos, pos, false); // empty item: the list ends
        QCOMPARE(body(), QStringLiteral("- [x] milk\n- [ ] eggs\n"));
        type(pos, QStringLiteral("done"));
        QCOMPARE(body(), QStringLiteral("- [x] milk\n- [ ] eggs\ndone"));

        load(QStringLiteral("3. three"));
        pos = ed->returnPressed(5, 5, false);
        type(pos, QStringLiteral("four"));
        QCOMPARE(body(), QStringLiteral("3. three\n4. four"));

        load(QStringLiteral("# Title"));
        pos = ed->returnPressed(5, 5, false);
        type(pos, QStringLiteral("text"));
        QCOMPARE(body(), QStringLiteral("# Title\ntext"));

        // Enter before an item's text: an empty item above, the text keeps its tick
        load(QStringLiteral("- [x] done"));
        pos = ed->returnPressed(0, 0, false);
        QCOMPARE(body(), QStringLiteral("- [ ] \n- [x] done"));
        QCOMPARE(pos, 1);
        load(QStringLiteral("3. three"));
        ed->returnPressed(0, 0, false);
        QCOMPARE(body(), QStringLiteral("3. \n4. three"));

        // Shift+Enter: a line that continues the item
        load(QStringLiteral("- item"));
        pos = ed->returnPressed(4, 4, true);
        type(pos, QStringLiteral("more"));
        QCOMPARE(body(), QStringLiteral("- item\n\tmore"));

        // nested empty item: out one level first
        load(QStringLiteral("- a\n\t- "));
        pos = ed->returnPressed(2, 2, false);
        QCOMPARE(body(), QStringLiteral("- a\n- "));
    }

    void backspaceKey()
    {
        load(QStringLiteral("text\n- [ ] item"));
        QCOMPARE(ed->backspacePressed(5, 5), 5);
        QCOMPARE(body(), QStringLiteral("text\nitem"));
        QCOMPARE(ed->backspacePressed(5, 5), -1); // now an ordinary join
        load(QStringLiteral("> > deep"));
        ed->backspacePressed(0, 0);
        QCOMPARE(body(), QStringLiteral("> deep"));
        ed->backspacePressed(0, 0);
        QCOMPARE(body(), QStringLiteral("deep"));
        QCOMPARE(ed->backspacePressed(2, 2), -1);
    }

    void attachments()
    {
        load(QStringLiteral("a\n![[p.png]]\nb"));
        QVERIFY(ed->isEmbedLine(2));
        const int bStart = posOf(QStringLiteral("b"));
        // Backspace after an attachment selects it, then removes it
        const int sel = ed->backspacePressed(bStart, bStart);
        QCOMPARE(sel, 3);
        QCOMPARE(body(), QStringLiteral("a\n![[p.png]]\nb"));
        const int caret = ed->backspacePressed(sel, sel);
        QCOMPARE(caret, 1);
        QCOMPARE(body(), QStringLiteral("a\nb"));

        int pos = ed->insertEmbeds(0, {QStringLiteral("![[x.png]]"), QStringLiteral("![[y.mp3]]")});
        QCOMPARE(body(), QStringLiteral("a\n![[x.png]]\n![[y.mp3]]\nb"));
        pos = ed->lineAfterEmbed(pos);
        type(pos, QStringLiteral("under"));
        QCOMPARE(body(), QStringLiteral("a\n![[x.png]]\n![[y.mp3]]\nunder\nb"));
        QCOMPARE(ed->deletePressed(2, 2), 2); // Delete on an attachment removes it
        QCOMPARE(body(), QStringLiteral("a\n![[y.mp3]]\nunder\nb"));

        load(QString()); // an empty note: the attachment takes the empty line
        ed->insertEmbeds(0, {QStringLiteral("![[x.png]]")});
        QCOMPARE(body(), QStringLiteral("![[x.png]]"));
    }

    void links()
    {
        load(QStringLiteral("see docs here"));
        const int s = posOf(QStringLiteral("docs"));
        ed->setLink(s, s + 4, QStringLiteral("https://kde.org"));
        QCOMPARE(body(), QStringLiteral("see [docs](https://kde.org) here"));
        QVariantMap l = ed->linkAt(s + 1);
        QCOMPARE(l.value(QStringLiteral("url")).toString(), QStringLiteral("https://kde.org"));
        QCOMPARE(l.value(QStringLiteral("start")).toInt(), s);
        QCOMPARE(l.value(QStringLiteral("end")).toInt(), s + 4);
        // typing at its end doesn't stretch it
        QVERIFY(ed->ownsTyping(s + 4));
        ed->insertText(s + 4, s + 4, QStringLiteral("!"));
        QCOMPARE(body(), QStringLiteral("see [docs](https://kde.org)! here"));
        // but inside it does
        QVERIFY(!ed->ownsTyping(s + 2));
        ed->setLink(s, s + 4, QStringLiteral("Other Note.md"));
        QCOMPARE(body(), QStringLiteral("see [[Other Note|docs]]! here"));
        QCOMPARE(ed->linkAt(s).value(QStringLiteral("kind")).toString(), QStringLiteral("note"));
        ed->setLink(s + 1, s + 1, QString()); // remove the whole link
        QCOMPARE(body(), QStringLiteral("see docs! here"));
        const int end = doc->toPlainText().size();
        ed->setLink(end, end, QStringLiteral("https://x.org"));
        QCOMPARE(body(), QStringLiteral("see docs! here<https://x.org>")); // bare would not read back as a link
    }

    void linkTargets()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral(".obsidian"))));
        QFile note(dir.filePath(QStringLiteral("kde.org.md")));
        QVERIFY(note.open(QIODevice::WriteOnly));
        note.close();
        ed->setNotesFolder(dir.path());
        auto linkTo = [&](const QString &target) {
            load(QStringLiteral("deneme"));
            ed->setLink(0, 6, target);
            return body();
        };
        QCOMPARE(linkTo(QStringLiteral("jukeboxandroid.github.io")), QStringLiteral("[deneme](https://jukeboxandroid.github.io)"));
        QCOMPARE(linkTo(QStringLiteral("www.kde.org")), QStringLiteral("[deneme](https://www.kde.org)"));
        QCOMPARE(linkTo(QStringLiteral("example.com/a?b=1")), QStringLiteral("[deneme](https://example.com/a?b=1)"));
        QCOMPARE(linkTo(QStringLiteral("http://x.y")), QStringLiteral("[deneme](http://x.y)"));
        QCOMPARE(linkTo(QStringLiteral("Shopping list")), QStringLiteral("[[Shopping list|deneme]]"));
        QCOMPARE(linkTo(QStringLiteral("v1.2")), QStringLiteral("[[v1.2|deneme]]"));
        QCOMPARE(linkTo(QStringLiteral("kde.org")), QStringLiteral("[[kde.org|deneme]]")); // a note goes by that name
    }

    void noteLinksOpen()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath(QStringLiteral("vault"));
        const QString notes = root + QLatin1String("/stickynotes");
        QVERIFY(QDir().mkpath(notes));
        QVERIFY(QDir().mkpath(root + QLatin1String("/.obsidian")));
        QFile f(notes + QLatin1String("/Plan.md"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        // Obsidian on this computer doesn't know the vault: the file itself
        Vault::setObsidianConfig(dir.filePath(QStringLiteral("obsidian.json")));
        QCOMPARE(Vault::noteUrl(QStringLiteral("Plan#Part"), notes), QUrl::fromLocalFile(notes + QLatin1String("/Plan.md")));
        QCOMPARE(Vault::noteUrl(QStringLiteral("Missing"), notes), QUrl());
        // it does: Obsidian
        QFile cfg(dir.filePath(QStringLiteral("obsidian.json")));
        QVERIFY(cfg.open(QIODevice::WriteOnly));
        cfg.write(QStringLiteral(R"({"vaults":{"abc":{"path":"%1","ts":1}}})").arg(root).toUtf8());
        cfg.close();
        QVERIFY(Vault::noteUrl(QStringLiteral("Plan"), notes).toString().startsWith(QLatin1String("obsidian://open?path=")));
        QVERIFY(Vault::noteUrl(QStringLiteral("Plan"), notes).toString(QUrl::FullyEncoded).contains(QLatin1String("Plan.md")));
        Vault::setObsidianConfig(QString());
    }

    void decorations()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral(".obsidian"))));
        ed->setNotesFolder(dir.path());
        ed->setUnit(20);
        ed->setTextWidth(400);
        load(QStringLiteral("- [x] a\n1. b\n2. c\n> q\n![[gone.png]]"));
        doc->documentLayout()->documentSize(); // lay it out
        QTRY_VERIFY(ed->decorations()->rowCount() >= 4);
        const QList<QVariantMap> &marks = ed->decorations()->items();
        QCOMPARE(marks[0].value(QStringLiteral("kind")).toString(), QStringLiteral("task"));
        QCOMPARE(marks[0].value(QStringLiteral("checked")).toBool(), true);
        QCOMPARE(marks[1].value(QStringLiteral("label")).toString(), QStringLiteral("1."));
        QCOMPARE(marks[2].value(QStringLiteral("label")).toString(), QStringLiteral("2."));
        QCOMPARE(marks[3].value(QStringLiteral("kind")).toString(), QStringLiteral("quote"));
        QVERIFY(marks[1].value(QStringLiteral("y")).toReal() > marks[0].value(QStringLiteral("y")).toReal());
        QCOMPARE(ed->attachments()->rowCount(), 1);
        QCOMPARE(ed->attachments()->items()[0].value(QStringLiteral("path")).toString(), QString()); // not found

        // the picture arrives: found and sized within a few seconds
        QImage img(800, 400, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(dir.filePath(QStringLiteral("gone.png"))));
        QTRY_VERIFY_WITH_TIMEOUT(!ed->attachments()->items()[0].value(QStringLiteral("path")).toString().isEmpty(), 5000);
        QTRY_COMPARE(ed->attachments()->items()[0].value(QStringLiteral("height")).toReal(), 199.0); // 398 wide → half
    }

    void undoAfterCommands()
    {
        load(QStringLiteral("- [ ] a"));
        ed->toggleCheck(0);
        ed->setBlockType(0, 0, QStringLiteral("h1"));
        QCOMPARE(body(), QStringLiteral("# a"));
        doc->undo();
        QCOMPARE(body(), QStringLiteral("- [x] a"));
        doc->undo();
        QCOMPARE(body(), QStringLiteral("- [ ] a"));
        QVERIFY(!doc->isUndoAvailable());
    }
};

QTEST_MAIN(TestNoteEditor)
#include "tst_noteeditor.moc"
