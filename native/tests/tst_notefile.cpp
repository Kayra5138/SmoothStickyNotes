#include "frontmatter.h"
#include "markdown.h"
#include "notelistmodel.h"
#include "notefile.h"
#include "notestore.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

void writeInPlace(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(bytes);
}

// What Syncthing and Obsidian do: write elsewhere, rename over the file
void writeAtomically(const QString &path, const QByteArray &bytes)
{
    QSaveFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
    QVERIFY(f.commit());
}

} // namespace

class TestNoteFile : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir *m_dir = nullptr;
    QString file(const QString &name) const { return QDir(m_dir->path()).filePath(name); }

    // A note bound to <tmp>/name, loaded and Ready
    NoteFile *open(const QString &name, const QByteArray &content)
    {
        writeInPlace(file(name), content);
        auto *n = new NoteFile(this);
        n->setSaveDelay(50);
        n->setFolder(m_dir->path());
        n->setFileName(name);
        [&] { QTRY_COMPARE(n->status(), NoteFile::Ready); }();
        return n;
    }

private Q_SLOTS:
    void init()
    {
        m_dir = new QTemporaryDir;
        QVERIFY(m_dir->isValid());
    }
    void cleanup()
    {
        qDeleteAll(findChildren<NoteFile *>(Qt::FindDirectChildrenOnly));
        delete m_dir;
        m_dir = nullptr;
    }

    void roundTrip_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("plain") << "just text\n- [ ] item\n";
        QTest::newRow("empty") << "";
        QTest::newRow("frontmatter") << "---\ncolor: yellow\ntags:\n  - a\n  - b\naliases: [x, y]\n---\nbody\n\nmore";
        QTest::newRow("crlf") << "---\r\ncolor: blue\r\n---\r\nline\r\nline2\r\n";
        QTest::newRow("bom") << QStringLiteral("﻿---\ncolor: pink\n---\nhi");
        QTest::newRow("no closing marker") << "---\ncolor: x\nbody without end";
        QTest::newRow("closing at end") << "---\ncolor: green\n---";
        QTest::newRow("empty frontmatter") << "---\n---\nbody";
        QTest::newRow("horizontal rule later") << "text\n---\nmore";
    }
    void roundTrip()
    {
        QFETCH(QString, text);
        QCOMPARE(NoteText::parse(text).serialize(), text);
    }

    void frontmatterValues()
    {
        NoteText n = NoteText::parse(QStringLiteral("---\ntags:\n  - color: nested\ncolor: \"yellow\"\n---\nbody"));
        QCOMPARE(n.value(QStringLiteral("color")), QStringLiteral("yellow"));
        QCOMPARE(n.body, QStringLiteral("body"));
        n.setValue(QStringLiteral("color"), QStringLiteral("blue"));
        QCOMPARE(n.serialize(), QStringLiteral("---\ntags:\n  - color: nested\ncolor: blue\n---\nbody"));

        NoteText plain = NoteText::parse(QStringLiteral("hello"));
        plain.setValue(QStringLiteral("color"), QStringLiteral("glass"));
        QCOMPARE(plain.serialize(), QStringLiteral("---\ncolor: glass\n---\nhello"));
    }

    void loadsBodyAndColor()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "---\ncolor: pink\n---\nHello");
        QCOMPARE(n->body(), QStringLiteral("Hello"));
        QCOMPARE(n->color(), QStringLiteral("pink"));
        QVERIFY(!n->dirty());
    }

    void savesAfterTyping()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "---\ncolor: pink\ntags: [x]\n---\nHello");
        QSignalSpy reloaded(n, &NoteFile::reloaded);
        n->setBody(QStringLiteral("Hello world"));
        QVERIFY(n->dirty());
        QTRY_VERIFY(!n->dirty());
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("---\ncolor: pink\ntags: [x]\n---\nHello world"));
        // our own save must not come back as an external change
        QTest::qWait(400);
        QCOMPARE(reloaded.count(), 0);
        QCOMPARE(n->status(), NoteFile::Ready);
    }

    void colorIsSavedAndKeepsOtherKeys()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "---\naliases: [q]\ncolor: pink\n---\nx");
        n->setColor(QStringLiteral("green"));
        QVERIFY(!n->dirty()); // saved right away
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("---\naliases: [q]\ncolor: green\n---\nx"));
    }

    void externalChangeReloads_data()
    {
        QTest::addColumn<bool>("atomic");
        QTest::newRow("in place") << false;
        QTest::newRow("rename over") << true;
    }
    void externalChangeReloads()
    {
        QFETCH(bool, atomic);
        NoteFile *n = open(QStringLiteral("a.md"), "---\ncolor: pink\n---\none");
        for (const char *text : {"---\ncolor: blue\n---\ntwo", "---\ncolor: blue\n---\nthree"}) {
            if (atomic)
                writeAtomically(file(QStringLiteral("a.md")), text);
            else
                writeInPlace(file(QStringLiteral("a.md")), text);
            QTRY_COMPARE(n->body(), QString::fromUtf8(text).section(u'\n', 3));
        }
        QCOMPARE(n->color(), QStringLiteral("blue"));
        QCOMPARE(n->status(), NoteFile::Ready);
        // still watched after the replace: our next edit saves normally
        n->setBody(QStringLiteral("four"));
        QTRY_VERIFY(!n->dirty());
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("---\ncolor: blue\n---\nfour"));
    }

    void conflictKeepMine()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000); // hold our edit unsaved
        n->setBody(QStringLiteral("mine"));
        writeAtomically(file(QStringLiteral("a.md")), "theirs");
        QTRY_COMPARE(n->status(), NoteFile::Conflict);
        QCOMPARE(n->body(), QStringLiteral("mine"));
        QVERIFY(!n->save());
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("theirs"));
        QVERIFY(n->keepMine());
        QCOMPARE(n->status(), NoteFile::Ready);
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("mine"));
    }

    void conflictUseFile()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000);
        n->setBody(QStringLiteral("mine"));
        writeAtomically(file(QStringLiteral("a.md")), "theirs");
        QTRY_COMPARE(n->status(), NoteFile::Conflict);
        n->useFile();
        QCOMPARE(n->status(), NoteFile::Ready);
        QCOMPARE(n->body(), QStringLiteral("theirs"));
        QVERIFY(!n->dirty());
    }

    // A change lands between the watcher check and our save: the save sees it
    void saveRechecksDisk()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000);
        n->setBody(QStringLiteral("mine"));
        writeInPlace(file(QStringLiteral("a.md")), "theirs");
        QVERIFY(!n->save()); // before the watcher had a chance to run
        QCOMPARE(n->status(), NoteFile::Conflict);
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("theirs"));
    }

    void conflictResolvesWhenFileGoesBack()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000);
        n->setBody(QStringLiteral("mine"));
        writeAtomically(file(QStringLiteral("a.md")), "theirs");
        QTRY_COMPARE(n->status(), NoteFile::Conflict);
        n->setSaveDelay(50);
        writeAtomically(file(QStringLiteral("a.md")), "one");
        QTRY_COMPARE(n->status(), NoteFile::Ready);
        QTRY_COMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("mine"));
    }

    void deletedFileIsMissing()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        QFile::remove(file(QStringLiteral("a.md")));
        QTRY_COMPARE(n->status(), NoteFile::Missing);
        n->setBody(QStringLiteral("typed after delete"));
        QTest::qWait(200);
        QVERIFY(!QFile::exists(file(QStringLiteral("a.md")))); // not resurrected behind the user's back
        QVERIFY(n->keepMine());
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("typed after delete"));
        QCOMPARE(n->status(), NoteFile::Ready);
    }

    void missingFileAppears()
    {
        auto *n = new NoteFile(this);
        n->setFolder(m_dir->path());
        n->setFileName(QStringLiteral("later.md"));
        QTRY_COMPARE(n->status(), NoteFile::Missing);
        writeAtomically(file(QStringLiteral("later.md")), "arrived");
        QTRY_COMPARE(n->status(), NoteFile::Ready);
        QCOMPARE(n->body(), QStringLiteral("arrived"));
    }

    void syncConflictsAreNoticed()
    {
        NoteFile *n = open(QStringLiteral("Note 1.md"), "one");
        QVERIFY(n->syncConflicts().isEmpty());
        writeInPlace(file(QStringLiteral("Note 1.sync-conflict-20261203-181500-ABCDEFG.md")), "x");
        writeInPlace(file(QStringLiteral("Note 10.sync-conflict-20261203-181500-ABCDEFG.md")), "x"); // another note
        QTRY_COMPARE(n->syncConflicts(), QStringList{QStringLiteral("Note 1.sync-conflict-20261203-181500-ABCDEFG.md")});
    }

    void destructorSaves()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000);
        n->setBody(QStringLiteral("last words"));
        delete n;
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("last words"));
    }

    void destructorInConflictKeepsACopy()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "one");
        n->setSaveDelay(100000);
        n->setBody(QStringLiteral("mine"));
        writeAtomically(file(QStringLiteral("a.md")), "theirs");
        QTRY_COMPARE(n->status(), NoteFile::Conflict);
        delete n;
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("theirs"));
        const QStringList copies = QDir(m_dir->path()).entryList({QStringLiteral("a (unsaved *).md")});
        QCOMPARE(copies.size(), 1);
        QCOMPARE(readAll(file(copies.first())), QByteArray("mine"));
    }

    void storeCreatesUniqueNotes()
    {
        NoteStore::setConfigPath(file(QStringLiteral("stickynotesrc")));
        NoteStore store;
        QSignalSpy changed(&store, &NoteStore::folderChanged);
        const QString notes = file(QStringLiteral("sub/notes"));
        store.setFolder(QStringLiteral("file://") + notes + QLatin1Char('/'));
        QCOMPARE(store.folder(), notes);
        QCOMPARE(changed.count(), 1);

        const QString a = store.createNote(QStringLiteral("glass"));
        const QString b = store.createNote(QStringLiteral("glass"));
        QVERIFY(a.startsWith(QLatin1String("Note ")) && a.endsWith(QLatin1String(".md")));
        QVERIFY(!a.contains(u':'));
        QVERIFY(a != b);
        NoteText t = NoteText::parse(QString::fromUtf8(readAll(QDir(notes).filePath(a))));
        QCOMPARE(t.value(QStringLiteral("color")), QStringLiteral("glass"));
        QVERIFY(!t.value(QStringLiteral("created")).isEmpty());
        QCOMPARE(t.body, QString());

        // persisted, and shared with a fresh instance
        NoteStore::setConfigPath(file(QStringLiteral("stickynotesrc")));
        NoteStore other;
        QCOMPARE(other.folder(), notes);
        QVERIFY(readAll(file(QStringLiteral("stickynotesrc"))).startsWith("[General]\nFolder="));
        store.setFolder(QString());
        QCOMPARE(other.folder(), NoteStore::defaultFolder());
    }

    // The file is plain KConfig style, so it can be written by hand too
    void storeReadsHandWrittenConfig()
    {
        writeInPlace(file(QStringLiteral("rc")), "[General]\nFolder=/somewhere/notes\n");
        NoteStore::setConfigPath(file(QStringLiteral("rc")));
        NoteStore store;
        QCOMPARE(store.folder(), QStringLiteral("/somewhere/notes"));
    }
    void markdownBlocks()
    {
        const QString body = QStringLiteral(
            "# Shopping list\n"            // 0
            "- [ ] milk\n"                 // 1
            "- [x] bread\n"                // 2
            "\t- [ ] nested **bold**\n"    // 3
            "  continued\n"                // 4
            "\n"                           // 5
            "Some *text*\n"                // 6
            "more text\n"                  // 7
            "```\n"                        // 8
            "- [ ] not a task\n"           // 9
            "\n"                           // 10
            "```\n"                        // 11
            "1. first\n"                   // 12
            "2) second\n"                  // 13
            "> quote [[Target|Alias]] and [[Plain]] and [[Note#Part]] ![[img.png]]");
        const QVariantList b = Markdown::blocks(body);
        QStringList types;
        for (const QVariant &v : b)
            types << v.toMap().value(QStringLiteral("type")).toString();
        QCOMPARE(types, (QStringList{"heading", "task", "task", "task", "text", "bullet", "bullet", "quote"}));

        auto at = [&](int i, const char *key) { return b[i].toMap().value(QString::fromLatin1(key)); };
        QCOMPARE(at(0, "level").toInt(), 1);
        QCOMPARE(at(0, "markdown").toString(), QStringLiteral("Shopping list"));
        QCOMPARE(at(1, "markdown").toString(), QStringLiteral("milk"));
        QCOMPARE(at(1, "checked").toBool(), false);
        QCOMPARE(at(1, "line").toInt(), 1);
        QCOMPARE(at(1, "endOffset").toInt(), body.indexOf(QStringLiteral("milk")) + 4);
        QCOMPARE(at(2, "checked").toBool(), true);
        QCOMPARE(at(3, "indent").toInt(), 1);
        QCOMPARE(at(3, "markdown").toString(), QStringLiteral("nested **bold** continued"));
        QCOMPARE(at(3, "endLine").toInt(), 4);
        QCOMPARE(at(4, "gap").toBool(), true);
        QCOMPARE(at(4, "line").toInt(), 6);
        QCOMPARE(at(4, "endLine").toInt(), 11); // the fence stays whole, blank line and all
        QCOMPARE(at(4, "markdown").toString(), QStringLiteral("Some *text*  \nmore text\n```\n- [ ] not a task\n\n```"));
        QCOMPARE(at(5, "marker").toString(), QStringLiteral("1."));
        QCOMPARE(at(5, "gap").toBool(), false);
        QCOMPARE(at(6, "marker").toString(), QStringLiteral("2)"));
        QCOMPARE(at(7, "markdown").toString(), QStringLiteral("quote Alias and Plain and Note ![[img.png]]"));
        QCOMPARE(at(7, "endOffset").toInt(), body.size());

        const QVariantList q = Markdown::blocks(QStringLiteral("> one\n> two\n\n> three"));
        QCOMPARE(q.size(), 2);
        QCOMPARE(q[0].toMap().value(QStringLiteral("markdown")).toString(), QStringLiteral("one  \ntwo"));
        QCOMPARE(q[0].toMap().value(QStringLiteral("endLine")).toInt(), 1);
        QCOMPARE(q[1].toMap().value(QStringLiteral("gap")).toBool(), true);

        QVERIFY(Markdown::blocks(QString()).isEmpty());
        QCOMPARE(Markdown::blocks(QStringLiteral("#tag is not a heading")).first().toMap().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
        QCOMPARE(Markdown::blocks(QStringLiteral("---")).first().toMap().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    }

    void markdownEditing()
    {
        QCOMPARE(Markdown::cycleTask(QStringLiteral("buy milk")), QStringLiteral("- [ ] buy milk"));
        QCOMPARE(Markdown::cycleTask(QStringLiteral("  buy milk")), QStringLiteral("  - [ ] buy milk"));
        QCOMPARE(Markdown::cycleTask(QStringLiteral("  - item")), QStringLiteral("  - [ ] item"));
        QCOMPARE(Markdown::cycleTask(QStringLiteral("- [ ] a")), QStringLiteral("- [x] a"));
        QCOMPARE(Markdown::cycleTask(QStringLiteral("- [x] a")), QStringLiteral("- [ ] a"));
        QCOMPARE(Markdown::cycleTask(QString()), QStringLiteral("- [ ] "));

        auto cont = [](const char *line) { return Markdown::continuation(QString::fromUtf8(line)); };
        QCOMPARE(cont("- [x] done").value("insert").toString(), QStringLiteral("\n- [ ] "));
        QCOMPARE(cont("\t1. a").value("insert").toString(), QStringLiteral("\n\t2. "));
        QCOMPARE(cont("9) a").value("insert").toString(), QStringLiteral("\n10) "));
        QCOMPARE(cont("* a").value("insert").toString(), QStringLiteral("\n* "));
        QCOMPARE(cont("- ").value("remove").toInt(), 2);
        QCOMPARE(cont("  - [ ] ").value("remove").toInt(), 8);
        QCOMPARE(cont("> q").value("insert").toString(), QStringLiteral("\n> "));
        QCOMPARE(cont("> ").value("remove").toInt(), 2);
        QVERIFY(cont("plain").isEmpty());
        QVERIFY(cont("**bold**").isEmpty());

        bool ok = false;
        QCOMPARE(Markdown::toggleTask(QStringLiteral("a\r\n- [ ] b\r\n"), 1, &ok), QStringLiteral("a\r\n- [x] b\r\n"));
        QVERIFY(ok);
        Markdown::toggleTask(QStringLiteral("a\n- [ ] b"), 0, &ok);
        QVERIFY(!ok);
        Markdown::toggleTask(QStringLiteral("a"), 5, &ok);
        QVERIFY(!ok);
    }

    void toggleTaskSaves()
    {
        NoteFile *n = open(QStringLiteral("a.md"), "---\ncolor: blue\n---\n- [ ] a\n- [ ] b");
        QSignalSpy reloaded(n, &NoteFile::reloaded);
        QVERIFY(n->toggleTask(1));
        QCOMPARE(reloaded.count(), 1);
        QVERIFY(!n->dirty());
        QCOMPARE(readAll(file(QStringLiteral("a.md"))), QByteArray("---\ncolor: blue\n---\n- [ ] a\n- [x] b"));
        QVERIFY(!n->toggleTask(7));
    }

    void storeRenamesNotes()
    {
        NoteStore::setConfigPath(file(QStringLiteral("rc")));
        NoteStore store;
        NoteStore other;
        store.setFolder(m_dir->path());
        writeInPlace(file(QStringLiteral("a.md")), "x");
        writeInPlace(file(QStringLiteral("b.md")), "y");
        QSignalSpy renamed(&other, &NoteStore::noteRenamed);

        QCOMPARE(store.renameNote(QStringLiteral("a.md"), QStringLiteral("  Shopping list ")), QStringLiteral("Shopping list.md"));
        QVERIFY(!QFile::exists(file(QStringLiteral("a.md"))));
        QCOMPARE(readAll(file(QStringLiteral("Shopping list.md"))), QByteArray("x"));
        QCOMPARE(renamed.count(), 1);
        QCOMPARE(renamed.first(), (QVariantList{QStringLiteral("a.md"), QStringLiteral("Shopping list.md")}));

        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral("b")), QString()); // taken
        QVERIFY(store.lastError().contains(QLatin1String("already")));
        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral("a/b")), QString());
        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral("10:30")), QString());
        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral(".hidden")), QString());
        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral("  ")), QString());
        QCOMPARE(renamed.count(), 1);
        QCOMPARE(store.renameNote(QStringLiteral("Shopping list.md"), QStringLiteral("shopping List")), QStringLiteral("shopping List.md"));
        QVERIFY(QFile::exists(file(QStringLiteral("shopping List.md"))));
        QCOMPARE(NoteStore::titleOf(QStringLiteral("x.y.md")), QStringLiteral("x.y"));
    }

    void noteList()
    {
        writeInPlace(file(QStringLiteral("old.md")), "---\ncolor: pink\n---\n# Groceries\n- [ ] milk\n\n**Call** mom");
        writeInPlace(file(QStringLiteral("new.md")), "# New\nA *very* ~~old~~ `new` [link](http://x) and [[Target|alias]] snake_case_name");
        writeInPlace(file(QStringLiteral("old.sync-conflict-20261203-1-ABC.md")), "x");
        writeInPlace(file(QStringLiteral("not a note.txt")), "x");
        const QDateTime now = QDateTime::currentDateTime();
        QFile o(file(QStringLiteral("old.md")));
        QVERIFY(o.open(QIODevice::ReadWrite));
        QVERIFY(o.setFileTime(now.addDays(-3), QFileDevice::FileModificationTime));
        o.close();

        NoteListModel model;
        model.setFolder(m_dir->path());
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.fileNameAt(0), QStringLiteral("new.md"));
        const QModelIndex old = model.index(1);
        QCOMPARE(old.data(NoteListModel::TitleRole).toString(), QStringLiteral("old"));
        QCOMPARE(old.data(NoteListModel::ColorRole).toString(), QStringLiteral("pink"));
        QCOMPARE(old.data(NoteListModel::PreviewRole).toString(), QStringLiteral("Groceries · milk · Call mom"));
        QCOMPARE(model.indexOf(QStringLiteral("old.md")), 1);
        // the heading repeating the title is left out, marks are dropped
        QCOMPARE(model.index(0).data(NoteListModel::PreviewRole).toString(), QStringLiteral("A very old new link and alias snake_case_name"));

        model.setFilter(QStringLiteral("MILK"));
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.fileNameAt(0), QStringLiteral("old.md"));
        model.setFilter(QString());

        writeAtomically(file(QStringLiteral("third.md")), "3");
        QTRY_COMPARE(model.count(), 3);
    }

    void ages()
    {
        const QDateTime now(QDate(2026, 12, 3), QTime(18, 0));
        QCOMPARE(NoteListModel::age(now.addSecs(-20), now), QStringLiteral("now"));
        QCOMPARE(NoteListModel::age(now.addSecs(-5 * 60), now), QStringLiteral("5 min"));
        QCOMPARE(NoteListModel::age(now.addSecs(-3 * 3600), now), QStringLiteral("3 h"));
        QCOMPARE(NoteListModel::age(now.addDays(-1), now), QStringLiteral("Yesterday"));
        QCOMPARE(NoteListModel::age(now.addDays(-3), now), QStringLiteral("Mon"));
        QCOMPARE(NoteListModel::age(now.addDays(-30), now), QStringLiteral("3 Nov"));
        QCOMPARE(NoteListModel::age(now.addYears(-1), now), QStringLiteral("3 Dec 2025"));
    }
};

QTEST_MAIN(TestNoteFile)
#include "tst_notefile.moc"
