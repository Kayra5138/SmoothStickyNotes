#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Settings shared by every note widget: the notes folder (in
// ~/.config/stickynotesrc), and making new note files in it.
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
    // Turns a file:// URL from a dialog into a local path
    Q_INVOKABLE static QString toLocalPath(const QString &urlOrPath);

    // For tests: read/write the settings from another file
    static void setConfigPath(const QString &path);

Q_SIGNALS:
    void folderChanged();
    void lastErrorChanged();

private:
    void setLastError(const QString &e);
    QString m_lastError;
};
