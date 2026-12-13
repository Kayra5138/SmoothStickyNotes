#pragma once

#include "frontmatter.h"

#include <QByteArray>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// One note file on disk, as one widget sees it.
//
// Edits are saved a moment after typing stops, atomically (QSaveFile). The
// file and its folder are watched, so a change made elsewhere (Obsidian,
// Syncthing from the phone) shows up live. We remember the SHA-1 of what we
// last read or wrote: our own saves are recognised and ignored, and a change
// from elsewhere while we hold unsaved edits becomes a Conflict instead of
// either side being overwritten. Nothing is written while in Conflict or
// Missing; the user decides (keepMine / useFile / recreate).
class NoteFile : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QString fileName READ fileName WRITE setFileName NOTIFY fileNameChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString body READ body WRITE setBody NOTIFY bodyChanged)
    Q_PROPERTY(QString color READ color WRITE setColor NOTIFY colorChanged)
    // The drawing over the note: an attachment's name ("drawing: \"[[name]]\"",
    // a link Obsidian follows when the file is renamed); "" for none
    Q_PROPERTY(QString drawing READ drawing WRITE setDrawing NOTIFY drawingChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(QStringList syncConflicts READ syncConflicts NOTIFY syncConflictsChanged)
    Q_PROPERTY(int saveDelay READ saveDelay WRITE setSaveDelay NOTIFY saveDelayChanged)

public:
    enum Status {
        Idle,     // no file set
        Ready,    // loaded; edits are being saved
        Missing,  // the file (or its folder) is not there
        Conflict, // changed elsewhere while we had unsaved edits
        Error     // could not read or write; see errorString
    };
    Q_ENUM(Status)

    explicit NoteFile(QObject *parent = nullptr);
    ~NoteFile() override;

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    QString fileName() const { return m_fileName; }
    void setFileName(const QString &fileName);
    QString path() const;

    QString body() const { return m_note.body; }
    void setBody(const QString &body);
    QString color() const { return m_note.value(QStringLiteral("color")); }
    void setColor(const QString &color);
    QString drawing() const;
    void setDrawing(const QString &name);

    Status status() const { return m_status; }
    QString errorString() const { return m_error; }
    bool dirty() const { return m_dirty; }
    QStringList syncConflicts() const { return m_syncConflicts; }
    int saveDelay() const { return m_saveTimer.interval(); }
    void setSaveDelay(int ms);

    // Writes unsaved edits now (only when Ready); false if nothing was written
    Q_INVOKABLE bool save();
    // Conflict/Missing: write our version over whatever is on disk
    Q_INVOKABLE bool keepMine();
    // Conflict: drop our edits and take the file's version
    Q_INVOKABLE void useFile();
    // Re-read from disk (after an error, or a folder change)
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void folderChanged();
    void fileNameChanged();
    void pathChanged();
    void bodyChanged();
    void colorChanged();
    void drawingChanged();
    void statusChanged();
    void dirtyChanged();
    void syncConflictsChanged();
    void saveDelayChanged();
    // The body was replaced other than by setBody (from disk)
    void reloaded();

private:
    void flushBeforeSwitch();
    void scheduleLoad();
    void load();
    void check();
    void apply(const QByteArray &bytes);
    bool writeOut();
    void writeRecoveryCopy();
    void watch();
    void refreshSyncConflicts();
    void setStatus(Status s, const QString &error = {});
    void setDirty(bool d);

    QString m_folder;
    QString m_fileName;
    NoteText m_note;
    QByteArray m_diskHash;    // SHA-1 of the file as we last read or wrote it
    QByteArray m_pendingDisk; // the other side of a Conflict
    Status m_status = Idle;
    QString m_error;
    bool m_dirty = false;
    QStringList m_syncConflicts;

    QFileSystemWatcher m_watcher;
    QTimer m_saveTimer;
    QTimer m_checkTimer;
    QTimer m_loadTimer;
};
