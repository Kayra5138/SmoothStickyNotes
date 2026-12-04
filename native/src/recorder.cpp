#include "recorder.h"
#include "vault.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

namespace {
// Scratch files being recorded right now, in any widget
QSet<QString> &activeScratch()
{
    static QSet<QString> files;
    return files;
}
} // namespace

Recorder::Recorder(QObject *parent)
    : QObject(parent)
{
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_elapsedMs = int(m_clock.elapsed());
        Q_EMIT elapsedChanged();
    });
    connect(&m_process, &QProcess::finished, this, &Recorder::onExited);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setError(tr("Could not start %1 (is PipeWire installed?).").arg(m_program));
            m_tick.stop();
            Q_EMIT recordingChanged();
        }
    });
}

Recorder::~Recorder()
{
    // Going away mid-recording (widget removed, shell quitting): keep it
    if (m_process.state() != QProcess::NotRunning) {
        m_process.disconnect(this);
        m_process.terminate();
        if (!m_process.waitForFinished(3000))
            m_process.kill();
        activeScratch().remove(QFileInfo(m_scratchFile).absoluteFilePath());
        if (!m_cancelled)
            keep(); // the note already links to it
    }
}

QString Recorder::scratchFolder() const
{
    if (!m_scratchFolder.isEmpty())
        return m_scratchFolder;
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QLatin1String("/stickynotes");
}

QStringList Recorder::recoverLeftovers(const QString &notesFolder)
{
    QStringList moved;
    const QString target = Vault::attachmentFolder(notesFolder);
    const QFileInfoList files = QDir(scratchFolder()).entryInfoList({QStringLiteral("Voice note *.mp3")}, QDir::Files);
    for (const QFileInfo &fi : files) {
        if (activeScratch().contains(fi.absoluteFilePath()) || fi.size() == 0)
            continue;
        if (!QDir().mkpath(target))
            break;
        const QString name = Vault::freeName(target, fi.fileName());
        const QString to = QDir(target).filePath(name);
        if (QFile::rename(fi.absoluteFilePath(), to) || (QFile::copy(fi.absoluteFilePath(), to) && QFile::remove(fi.absoluteFilePath())))
            moved << name;
    }
    return moved;
}

bool Recorder::start(const QString &notesFolder)
{
    if (m_process.state() != QProcess::NotRunning)
        return false;
    setError({});
    m_targetFolder = Vault::attachmentFolder(notesFolder);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    m_targetName = QStringLiteral("Voice note %1.mp3").arg(stamp);

    m_targetName = Vault::freeName(m_targetFolder, m_targetName);
    const QString scratch = scratchFolder();
    if (!QDir().mkpath(scratch)) {
        setError(tr("Could not create the folder %1.").arg(scratch));
        return false;
    }
    m_scratchFile = QDir(scratch).filePath(m_targetName);
    QFile::remove(m_scratchFile);
    activeScratch().insert(QFileInfo(m_scratchFile).absoluteFilePath());

    m_stopping = false;
    m_cancelled = false;
    m_elapsedMs = 0;
    Q_EMIT elapsedChanged();
    // Mono 48 kHz MP3: plays in Obsidian everywhere, small enough to sync
    m_process.start(m_program, {QStringLiteral("--rate"), QStringLiteral("48000"), QStringLiteral("--channels"), QStringLiteral("1"),
                                QStringLiteral("--format"), QStringLiteral("mp3"), QStringLiteral("--media-role"), QStringLiteral("Communication"),
                                m_scratchFile});
    if (!m_process.waitForStarted(3000)) {
        activeScratch().remove(QFileInfo(m_scratchFile).absoluteFilePath());
        return false;
    }
    m_clock.start();
    m_tick.start();
    Q_EMIT recordingChanged();
    return true;
}

void Recorder::stop()
{
    if (m_process.state() == QProcess::NotRunning || m_stopping)
        return;
    m_stopping = true;
    Q_EMIT recordingChanged();
    m_process.terminate(); // pw-record finishes the file on SIGTERM
    QTimer::singleShot(3000, this, [this] {
        if (m_process.state() != QProcess::NotRunning)
            m_process.kill();
    });
}

void Recorder::cancel()
{
    m_cancelled = true;
    stop();
}

void Recorder::onExited()
{
    m_tick.stop();
    m_elapsedMs = int(m_clock.isValid() ? m_clock.elapsed() : 0);
    Q_EMIT elapsedChanged();
    const bool asked = m_stopping;
    m_stopping = false;
    Q_EMIT recordingChanged();

    activeScratch().remove(QFileInfo(m_scratchFile).absoluteFilePath());
    if (m_cancelled) {
        QFile::remove(m_scratchFile);
        m_cancelled = false;
        Q_EMIT discarded();
        return;
    }
    if (!asked) {
        const QString why = QString::fromLocal8Bit(m_process.readAllStandardError()).trimmed();
        setError(tr("Recording stopped by itself%1").arg(why.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + why));
    }
    const QString embed = keep();
    if (!embed.isEmpty())
        Q_EMIT finished(embed);
    else
        Q_EMIT discarded();
}

// Moves the scratch recording into the attachment folder
QString Recorder::keep()
{
    const QFileInfo scratch(m_scratchFile);
    if (!scratch.isFile() || scratch.size() == 0) {
        QFile::remove(m_scratchFile);
        if (m_error.isEmpty())
            setError(tr("Nothing was recorded."));
        return {};
    }
    if (!QDir().mkpath(m_targetFolder)) {
        setError(tr("Could not create the folder %1; the recording stays in %2.").arg(m_targetFolder, m_scratchFile));
        return {};
    }
    // the name the note already links to, unless something took it meanwhile
    const QString name = Vault::freeName(m_targetFolder, m_targetName);
    const QString target = QDir(m_targetFolder).filePath(name);
    // Same file system: an atomic rename; otherwise a copy
    if (!QFile::rename(m_scratchFile, target)) {
        if (!QFile::copy(m_scratchFile, target)) {
            setError(tr("Could not move the recording to %1; it stays in %2.").arg(m_targetFolder, m_scratchFile));
            return {};
        }
        QFile::remove(m_scratchFile);
    }
    return QStringLiteral("![[%1]]").arg(name);
}

void Recorder::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    if (!e.isEmpty())
        qWarning("StickyNotes: %s", qPrintable(e));
    Q_EMIT errorChanged();
}
