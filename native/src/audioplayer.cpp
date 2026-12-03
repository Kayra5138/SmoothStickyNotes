#include "audioplayer.h"

#include <QFileInfo>
#include <QPointer>
#include <QStandardPaths>

namespace {

QPointer<AudioPlayer> &current()
{
    static QPointer<AudioPlayer> p;
    return p;
}

} // namespace

AudioPlayer::AudioPlayer(QObject *parent)
    : QObject(parent)
{
    m_decode.setStandardOutputProcess(&m_play);
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        int pos = m_startedAt + int(m_clock.elapsed());
        if (m_duration > 0)
            pos = qMin(pos, m_duration);
        setPosition(pos);
    });
    connect(&m_play, &QProcess::finished, this, &AudioPlayer::onOutputExited);
    connect(&m_play, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setError(tr("Could not start %1 (is PipeWire installed?).").arg(m_output));
            halt();
            setPlaying(false);
        }
    });
    connect(&m_probe, &QProcess::finished, this, [this](int code) {
        bool ok = false;
        const double secs = m_probe.readAllStandardOutput().trimmed().toDouble(&ok);
        if (code == 0 && ok && secs > 0) {
            m_duration = int(secs * 1000);
            Q_EMIT durationChanged();
        }
    });
}

AudioPlayer::~AudioPlayer()
{
    m_play.disconnect(this);
    m_probe.disconnect(this);
    halt();
    if (m_probe.state() != QProcess::NotRunning)
        m_probe.kill();
}

void AudioPlayer::setSource(const QString &path)
{
    if (path == m_source)
        return;
    halt();
    setPlaying(false);
    m_source = path;
    setPosition(0);
    m_duration = -1;
    Q_EMIT durationChanged();
    setError({});
    Q_EMIT sourceChanged();
    probe();
}

bool AudioPlayer::haveDecoder() const
{
    return !QStandardPaths::findExecutable(m_decoder).isEmpty();
}

void AudioPlayer::probe()
{
    if (m_source.isEmpty() || QStandardPaths::findExecutable(m_prober).isEmpty())
        return;
    if (m_probe.state() != QProcess::NotRunning)
        m_probe.kill();
    m_probe.start(m_prober, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"), QStringLiteral("format=duration"),
                             QStringLiteral("-of"), QStringLiteral("csv=p=0"), m_source});
}

void AudioPlayer::play()
{
    if (m_source.isEmpty() || m_playing)
        return;
    if (!QFileInfo(m_source).isFile()) {
        setError(tr("%1 is not there any more.").arg(QFileInfo(m_source).fileName()));
        return;
    }
    // At the end: start over
    startAt(m_duration > 0 && m_position >= m_duration - 200 ? 0 : m_position);
}

void AudioPlayer::pause()
{
    if (!m_playing)
        return;
    setPosition(m_startedAt + int(m_clock.elapsed()));
    halt();
    setPlaying(false);
}

void AudioPlayer::seek(int ms)
{
    ms = qMax(0, m_duration > 0 ? qMin(ms, m_duration) : ms);
    if (m_playing && haveDecoder()) {
        halt();
        startAt(ms);
    } else {
        setPosition(ms);
    }
}

void AudioPlayer::startAt(int ms)
{
    if (current() && current() != this)
        current()->pause();
    current() = this;
    setError({});
    halt();

    if (haveDecoder()) {
        // ffmpeg → raw PCM → pw-play
        m_play.start(m_output, {QStringLiteral("--raw"), QStringLiteral("--rate"), QStringLiteral("48000"), QStringLiteral("--channels"), QStringLiteral("2"),
                                QStringLiteral("--format"), QStringLiteral("s16"), QStringLiteral("--media-role"), QStringLiteral("Music"),
                                QStringLiteral("-")});
        m_decode.start(m_decoder, {QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"),
                                   QStringLiteral("-ss"), QString::number(ms / 1000.0, 'f', 3), QStringLiteral("-i"), m_source,
                                   QStringLiteral("-f"), QStringLiteral("s16le"), QStringLiteral("-ac"), QStringLiteral("2"),
                                   QStringLiteral("-ar"), QStringLiteral("48000"), QStringLiteral("-")});
    } else {
        ms = 0;
        m_play.start(m_output, {QStringLiteral("--media-role"), QStringLiteral("Music"), m_source});
    }
    m_startedAt = ms;
    setPosition(ms);
    m_clock.start();
    m_tick.start();
    setPlaying(true);
}

void AudioPlayer::halt()
{
    m_tick.stop();
    m_halting = true;
    for (QProcess *p : {&m_decode, &m_play}) {
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(1000);
        }
    }
    m_halting = false;
}

void AudioPlayer::onOutputExited(int exitCode, QProcess::ExitStatus status)
{
    if (m_halting)
        return;
    m_tick.stop();
    if (m_decode.state() != QProcess::NotRunning)
        m_decode.kill();
    const QString decodeErrors = QString::fromLocal8Bit(m_decode.readAllStandardError()).trimmed();
    if (status != QProcess::NormalExit || exitCode != 0 || !decodeErrors.isEmpty()) {
        QString why = decodeErrors;
        if (why.isEmpty())
            why = QString::fromLocal8Bit(m_play.readAllStandardError()).trimmed();
        setError(tr("Could not play %1%2").arg(QFileInfo(m_source).fileName(), why.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + why.section(u'\n', 0, 0)));
    }
    // Played to the end: back to the start
    setPosition(0);
    setPlaying(false);
}

void AudioPlayer::setPlaying(bool p)
{
    if (p == m_playing)
        return;
    m_playing = p;
    Q_EMIT playingChanged();
}

void AudioPlayer::setPosition(int ms)
{
    if (ms == m_position)
        return;
    m_position = ms;
    Q_EMIT positionChanged();
}

void AudioPlayer::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    if (!e.isEmpty())
        qWarning("StickyNotes: %s", qPrintable(e));
    Q_EMIT errorChanged();
}
