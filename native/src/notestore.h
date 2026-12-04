#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Settings shared by every note widget: the notes folder (in
// ~/.config/stickynotesrc; "Sticky Notes" in Documents by default), and
// making new note files in it.
class NoteStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QString defaultFolder READ defaultFolder CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit NoteStore(QObject *parent = nullptr);
    ~NoteStore() override;

    QString folder() const;
    // Accepts a path or a file:// URL; an empty string means the default
    void setFolder(const QString &folder);
    static QString defaultFolder();
    QString lastError() const { return m_lastError; }

    // Creates "Note <date> <time>.md" (made unique) with the given color and
    // returns its file name, or an empty string (see lastError)
    Q_INVOKABLE QString createNote(const QString &color);
    // Renames a note file in the folder to "<title>.md" and tells every widget
    // (noteRenamed). Returns the new file name, or an empty string (lastError).
    Q_INVOKABLE QString renameNote(const QString &fileName, const QString &title);
    // The title shown for a note file: its name without ".md"
    Q_INVOKABLE static QString titleOf(const QString &fileName);

    // Turns a file:// URL from a dialog into a local path
    Q_INVOKABLE static QString toLocalPath(const QString &urlOrPath);

    // For tests: read/write the settings from another file
    static void setConfigPath(const QString &path);

Q_SIGNALS:
    void folderChanged();
    void lastErrorChanged();
    void noteRenamed(const QString &oldFileName, const QString &newFileName);

private:
    void setLastError(const QString &e);
    QString m_lastError;
};
