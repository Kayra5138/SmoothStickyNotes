#include "frontmatter.h"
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
};

QTEST_GUILESS_MAIN(TestNoteFile)
#include "tst_notefile.moc"
