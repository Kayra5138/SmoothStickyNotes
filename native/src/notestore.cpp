#include "notestore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace {

// Every widget (and possibly several QML engines) shares one setting
QList<NoteStore *> &instances()
{
    static QList<NoteStore *> list;
    return list;
}

QString &configPath()
{
    static QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1String("/stickynotesrc");
    return path;
}

QString &cachedFolder()
{
    static QString folder;
    return folder;
}

// A top-level key: QSettings writes it under [General], like KConfig files
const QString folderKey = QStringLiteral("Folder");

} // namespace

NoteStore::NoteStore(QObject *parent)
    : QObject(parent)
{
    instances().append(this);
}

NoteStore::~NoteStore()
{
    instances().removeAll(this);
}

void NoteStore::setConfigPath(const QString &path)
{
    configPath() = path;
    cachedFolder().clear();
}

QString NoteStore::defaultFolder()
{
    // "Sticky Notes" in the Documents folder (whatever it is called here)
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty())
        docs = QDir::homePath();
    return QDir(docs).filePath(QStringLiteral("Sticky Notes"));
}

QString NoteStore::folder() const
{
    if (cachedFolder().isEmpty()) {
        QSettings s(configPath(), QSettings::IniFormat);
        const QString f = s.value(folderKey).toString();
        cachedFolder() = f.isEmpty() ? defaultFolder() : f;
    }
    return cachedFolder();
}

QString NoteStore::toLocalPath(const QString &urlOrPath)
{
    QString p = urlOrPath.trimmed();
    if (p.startsWith(QLatin1String("file:")))
        p = QUrl(p).toLocalFile();
    if (p == QLatin1String("~") || p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    return p.isEmpty() ? QString() : QDir::cleanPath(p);
}

void NoteStore::setFolder(const QString &folder)
{
    QString f = toLocalPath(folder);
    if (f.isEmpty())
        f = defaultFolder();
    if (f == this->folder())
        return;
    QSettings s(configPath(), QSettings::IniFormat);
    if (f == defaultFolder())
        s.remove(folderKey);
    else
        s.setValue(folderKey, f);
    s.sync();
    if (s.status() != QSettings::NoError)
        setLastError(tr("Could not save the setting to %1").arg(configPath()));
    cachedFolder() = f;
    for (NoteStore *n : std::as_const(instances()))
        Q_EMIT n->folderChanged();
}

QString NoteStore::createNote(const QString &color)
{
    const QString dir = folder();
    if (!QDir().mkpath(dir)) {
        setLastError(tr("Could not create the folder %1").arg(dir));
        return {};
    }
    const QDateTime now = QDateTime::currentDateTime();
    // No ':' in file names: Android and Syncthing would choke on it
    const QString base = QStringLiteral("Note ") + now.toString(QStringLiteral("yyyy-MM-dd HH.mm"));
    const QByteArray content = QStringLiteral("---\ncolor: %1\ncreated: %2\n---\n")
                                   .arg(color, now.toString(QStringLiteral("yyyy-MM-ddTHH:mm")))
                                   .toUtf8();
    for (int i = 1; i < 1000; ++i) {
        const QString name = i == 1 ? base + QLatin1String(".md") : QStringLiteral("%1 %2.md").arg(base).arg(i);
        QFile f(QDir(dir).filePath(name));
        if (f.exists())
            continue;
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (f.exists())
                continue; // another widget took this name just now
            setLastError(tr("Could not create %1: %2").arg(f.fileName(), f.errorString()));
            return {};
        }
        if (f.write(content) != content.size()) {
            setLastError(tr("Could not write %1: %2").arg(f.fileName(), f.errorString()));
            f.close();
            f.remove();
            return {};
        }
        f.close();
        setLastError({});
        return name;
    }
    setLastError(tr("Too many notes named %1").arg(base));
    return {};
}

QString NoteStore::titleOf(const QString &fileName)
{
    return fileName.endsWith(QLatin1String(".md"), Qt::CaseInsensitive) ? fileName.chopped(3) : fileName;
}

QString NoteStore::renameNote(const QString &fileName, const QString &title)
{
    const QString t = title.trimmed();
    if (t.isEmpty()) {
        setLastError(tr("A note needs a name."));
        return {};
    }
    // Characters that break paths, Android or Syncthing
    static const QString forbidden = QStringLiteral("/\\:*?\"<>|");
    for (QChar c : t) {
        if (forbidden.contains(c) || c.unicode() < 0x20) {
            setLastError(tr("A note name can't contain / \\ : * ? \" < > |"));
            return {};
        }
    }
    if (t.startsWith(u'.')) {
        setLastError(tr("A note name can't start with a dot."));
        return {};
    }
    const QString newName = t + QLatin1String(".md");
    if (newName == fileName)
        return newName;
    const QDir dir(folder());
    // A case-only change is the same file on some file systems: QFile::rename handles it
    if (QFileInfo::exists(dir.filePath(newName)) && newName.compare(fileName, Qt::CaseInsensitive) != 0) {
        setLastError(tr("There is already a note called \"%1\".").arg(t));
        return {};
    }
    QFile f(dir.filePath(fileName));
    if (!f.rename(dir.filePath(newName))) {
        setLastError(tr("Could not rename %1: %2").arg(fileName, f.errorString()));
        return {};
    }
    setLastError({});
    for (NoteStore *n : std::as_const(instances()))
        Q_EMIT n->noteRenamed(fileName, newName);
    return newName;
}

void NoteStore::setLastError(const QString &e)
{
    if (e == m_lastError)
        return;
    m_lastError = e;
    if (!e.isEmpty())
        qWarning("StickyNotes: %s", qPrintable(e));
    Q_EMIT lastErrorChanged();
}
