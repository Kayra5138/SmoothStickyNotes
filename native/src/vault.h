#pragma once

#include <QObject>
#include <QSize>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// Attachments the way Obsidian keeps them. The vault is the nearest folder
// above the notes that has a ".obsidian" folder; new attachments go where its
// settings say (attachmentFolderPath), and "![[name]]" finds a file by name
// anywhere in the vault.
class Vault : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // The vault folder for a notes folder, or an empty string
    static QString rootOf(const QString &notesFolder);
    // Where new attachments go
    Q_INVOKABLE static QString attachmentFolder(const QString &notesFolder);
    // The file an embed target ("photo.png", "sub/photo.png") points to, or ""
    Q_INVOKABLE static QString resolve(const QString &target, const QString &notesFolder);
    Q_INVOKABLE static QUrl urlOf(const QString &path) { return QUrl::fromLocalFile(path); }
    // A picture's size from its header (cheap), or an invalid size
    Q_INVOKABLE static QSize imageSize(const QString &path);
    // Where a note link ("Note", "Note#Heading") opens: in Obsidian when
    // Obsidian on this computer knows the vault, otherwise the note file itself
    // (in the default app); an empty url if the note isn't there
    Q_INVOKABLE static QUrl noteUrl(const QString &target, const QString &notesFolder);
    // The vault folders Obsidian on this computer knows
    static QStringList obsidianVaults();
    // For tests: Obsidian's settings file (obsidian.json)
    static void setObsidianConfig(const QString &path);
    // "image", "audio" or "file", from the name
    Q_INVOKABLE static QString kindOf(const QString &name);

    // Copies local files into the attachment folder (files already in the
    // vault are only linked). Returns {"embeds": ["![[name]]", …], "error": ""}.
    Q_INVOKABLE static QVariantMap importFiles(const QVariantList &urls, const QString &notesFolder);
    // True when Ctrl+V would paste an image or files rather than text
    Q_INVOKABLE static bool clipboardHasAttachment();
    // Saves a clipboard image as "Pasted image <time>.png" (Obsidian's name)
    // or imports copied files; same result as importFiles
    Q_INVOKABLE static QVariantMap pasteFromClipboard(const QString &notesFolder);

    // A free name in folder: "name.ext", then "name 1.ext", "name 2.ext"…
    static QString freeName(const QString &folder, const QString &fileName);
};
