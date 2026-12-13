#include "notefile.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

QByteArray sha1(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
}

// Reads the whole file. Returns false when it does not exist; sets *error when
// it exists but cannot be read.
bool readFile(const QString &path, QByteArray *out, QString *error)
{
    QFile f(path);
    if (!f.exists())
        return false;
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return false;
    }
    *out = f.readAll();
    return true;
}

QString baseName(const QString &fileName)
{
    return fileName.endsWith(QLatin1String(".md"), Qt::CaseInsensitive) ? fileName.chopped(3) : fileName;
}

} // namespace

NoteFile::NoteFile(QObject *parent)
    : QObject(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(600);
    connect(&m_saveTimer, &QTimer::timeout, this, &NoteFile::save);

    // Coalesce bursts of watcher events (a sync writes a temp file, renames it…)
    m_checkTimer.setSingleShot(true);
    m_checkTimer.setInterval(150);
    connect(&m_checkTimer, &QTimer::timeout, this, &NoteFile::check);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_checkTimer, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_checkTimer, qOverload<>(&QTimer::start));

    // folder and fileName are usually set together: load once
    m_loadTimer.setSingleShot(true);
    m_loadTimer.setInterval(0);
    connect(&m_loadTimer, &QTimer::timeout, this, &NoteFile::load);
}

NoteFile::~NoteFile()
{
    if (!m_dirty)
        return;
    if (m_status == Ready || m_status == Error) {
        if (save())
            return;
    }
    // Conflict, Missing or a failed write: never drop what was typed
    if (m_dirty)
        writeRecoveryCopy();
}

QString NoteFile::path() const
{
    if (m_folder.isEmpty() || m_fileName.isEmpty())
        return {};
    return QDir(m_folder).filePath(m_fileName);
}

void NoteFile::setFolder(const QString &folder)
{
    const QString clean = folder.isEmpty() ? QString() : QDir::cleanPath(folder);
    if (clean == m_folder)
        return;
    flushBeforeSwitch();
    m_folder = clean;
    Q_EMIT folderChanged();
    Q_EMIT pathChanged();
    scheduleLoad();
}

void NoteFile::setFileName(const QString &fileName)
{
    if (fileName == m_fileName)
        return;
    flushBeforeSwitch();
    m_fileName = fileName;
    Q_EMIT fileNameChanged();
    Q_EMIT pathChanged();
    scheduleLoad();
}

void NoteFile::flushBeforeSwitch()
{
    if (!m_dirty)
        return;
    if ((m_status == Ready || m_status == Error) && save())
        return;
    // Could not save where it belongs: keep the text, the next load drops it
    writeRecoveryCopy();
    setDirty(false);
}

void NoteFile::setSaveDelay(int ms)
{
    if (ms == m_saveTimer.interval())
        return;
    m_saveTimer.setInterval(ms);
    Q_EMIT saveDelayChanged();
}

void NoteFile::setBody(const QString &body)
{
    if (body == m_note.body)
        return;
    m_note.body = body;
    Q_EMIT bodyChanged();
    setDirty(true);
    if (m_status == Ready || m_status == Error)
        m_saveTimer.start();
}

void NoteFile::setColor(const QString &color)
{
    if (color == this->color())
        return;
    m_note.setValue(QStringLiteral("color"), color);
    Q_EMIT colorChanged();
    setDirty(true);
    if (m_status == Ready || m_status == Error)
        save();
}

QString NoteFile::drawing() const
{
    QString name = m_note.value(QStringLiteral("drawing")).trimmed();
    if (name.startsWith(QLatin1String("[[")) && name.endsWith(QLatin1String("]]")))
        name = name.mid(2, name.size() - 4);
    return name.section(u'|', 0, 0).trimmed();
}

void NoteFile::setDrawing(const QString &name)
{
    if (name == drawing())
        return;
    if (name.isEmpty()) {
        m_note.removeValue(QStringLiteral("drawing"));
    } else {
        // quoted: YAML would read a bare [[…]] as a list
        const QChar q = name.contains(u'"') ? u'\'' : u'"';
        m_note.setValue(QStringLiteral("drawing"), q + QLatin1String("[[") + name + QLatin1String("]]") + q);
    }
    Q_EMIT drawingChanged();
    setDirty(true);
    if (m_status == Ready || m_status == Error)
        save();
}

void NoteFile::scheduleLoad()
{
    m_loadTimer.start();
}

void NoteFile::reload()
{
    m_loadTimer.stop();
    load();
}

void NoteFile::load()
{
    m_saveTimer.stop();
    m_checkTimer.stop();
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());

    const QString p = path();
    if (p.isEmpty()) {
        m_note = NoteText();
        m_diskHash.clear();
        Q_EMIT bodyChanged();
        Q_EMIT colorChanged();
        Q_EMIT drawingChanged();
        Q_EMIT reloaded();
        setDirty(false);
        setStatus(Idle);
        return;
    }

    QByteArray bytes;
    QString error;
    if (readFile(p, &bytes, &error)) {
        apply(bytes);
        setStatus(Ready);
    } else {
        m_note = NoteText();
        m_diskHash.clear();
        Q_EMIT bodyChanged();
        Q_EMIT colorChanged();
        Q_EMIT drawingChanged();
        Q_EMIT reloaded();
        setDirty(false);
        if (!error.isEmpty())
            setStatus(Error, error);
        else
            setStatus(Missing);
    }
    watch();
    refreshSyncConflicts();
}

void NoteFile::apply(const QByteArray &bytes)
{
    const QString oldColor = color();
    const QString oldDrawing = drawing();
    m_note = NoteText::parse(QString::fromUtf8(bytes));
    m_diskHash = sha1(bytes);
    m_pendingDisk.clear();
    m_saveTimer.stop();
    setDirty(false);
    Q_EMIT bodyChanged();
    // Views take the new text first; only then may other changes (a new
    // color restyles the editor) reach them
    Q_EMIT reloaded();
    if (color() != oldColor)
        Q_EMIT colorChanged();
    if (drawing() != oldDrawing)
        Q_EMIT drawingChanged();
}

void NoteFile::watch()
{
    if (!m_folder.isEmpty() && QFileInfo(m_folder).isDir() && !m_watcher.directories().contains(m_folder))
        m_watcher.addPath(m_folder);
    const QString p = path();
    // An atomic replace (ours or a sync's) swaps the inode: watch the new one
    if (!p.isEmpty() && QFileInfo::exists(p)) {
        m_watcher.removePath(p);
        m_watcher.addPath(p);
    }
}

void NoteFile::check()
{
    const QString p = path();
    if (p.isEmpty())
        return;
    watch();
    refreshSyncConflicts();

    QByteArray bytes;
    QString error;
    if (!readFile(p, &bytes, &error)) {
        if (!error.isEmpty()) {
            setStatus(Error, error);
        } else if (m_status != Missing) {
            m_saveTimer.stop();
            setStatus(Missing);
        }
        return;
    }

    if (sha1(bytes) == m_diskHash) {
        // Nothing new (our own save, or the file came back as we knew it)
        if (m_status != Ready) {
            m_pendingDisk.clear();
            setStatus(Ready);
            if (m_dirty)
                m_saveTimer.start();
        }
        return;
    }

    if (!m_dirty) {
        apply(bytes);
        setStatus(Ready);
    } else {
        m_saveTimer.stop();
        m_pendingDisk = bytes;
        setStatus(Conflict);
    }
}

bool NoteFile::save()
{
    m_saveTimer.stop();
    if (!m_dirty || (m_status != Ready && m_status != Error))
        return false;
    const QString p = path();
    if (p.isEmpty())
        return false;

    // Never write over a version we have not seen
    QByteArray current;
    QString error;
    if (!readFile(p, &current, &error)) {
        if (!error.isEmpty())
            setStatus(Error, error);
        else
            setStatus(Missing);
        return false;
    }
    if (sha1(current) != m_diskHash) {
        m_pendingDisk = current;
        setStatus(Conflict);
        return false;
    }
    return writeOut();
}

bool NoteFile::keepMine()
{
    if (m_status != Conflict && m_status != Missing)
        return save();
    if (!m_folder.isEmpty() && !QDir().mkpath(m_folder)) {
        setStatus(Error, tr("Could not create the folder %1").arg(m_folder));
        return false;
    }
    return writeOut();
}

void NoteFile::useFile()
{
    if (m_status != Conflict)
        return;
    apply(m_pendingDisk);
    setStatus(Ready);
}

bool NoteFile::writeOut()
{
    const QByteArray bytes = m_note.serialize().toUtf8();
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        setStatus(Error, f.errorString());
        return false;
    }
    m_diskHash = sha1(bytes);
    m_pendingDisk.clear();
    setDirty(false);
    setStatus(Ready);
    watch();
    return true;
}

void NoteFile::writeRecoveryCopy()
{
    QString dir = m_folder;
    if (dir.isEmpty() || !QDir().mkpath(dir))
        dir = QDir::homePath();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    const QString name = QStringLiteral("%1 (unsaved %2).md").arg(baseName(m_fileName.isEmpty() ? QStringLiteral("Note") : m_fileName), stamp);
    QSaveFile f(QDir(dir).filePath(name));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(m_note.serialize().toUtf8());
        if (f.commit())
            return;
    }
    qWarning("StickyNotes: could not save unsaved edits of %s: %s", qPrintable(path()), qPrintable(f.errorString()));
}

void NoteFile::refreshSyncConflicts()
{
    QStringList found;
    if (!m_fileName.isEmpty() && !m_folder.isEmpty()) {
        // Syncthing names them "<base>.sync-conflict-<date>-<time>-<device>.md"
        const QString prefix = baseName(m_fileName) + QLatin1String(".sync-conflict-");
        const QStringList entries = QDir(m_folder).entryList(QDir::Files | QDir::Hidden, QDir::Name);
        for (const QString &e : entries) {
            if (e.startsWith(prefix))
                found << e;
        }
    }
    if (found != m_syncConflicts) {
        m_syncConflicts = found;
        Q_EMIT syncConflictsChanged();
    }
}

void NoteFile::setStatus(Status s, const QString &error)
{
    if (s == m_status && error == m_error)
        return;
    m_status = s;
    m_error = error;
    if (s == Error)
        qWarning("StickyNotes: %s: %s", qPrintable(path()), qPrintable(error));
    Q_EMIT statusChanged();
}

void NoteFile::setDirty(bool d)
{
    if (d == m_dirty)
        return;
    m_dirty = d;
    Q_EMIT dirtyChanged();
}
