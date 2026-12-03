#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Plays an audio attachment in its own processes (no audio code in
// plasmashell): ffmpeg decodes from any position, pw-play outputs. Without
// ffmpeg, pw-play plays the file itself (from the start only). One player
// plays at a time.
class AudioPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(int position READ position NOTIFY positionChanged)
    // In ms; -1 while unknown
    Q_PROPERTY(int duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // For tests
    Q_PROPERTY(QString decoder MEMBER m_decoder NOTIFY programsChanged)
    Q_PROPERTY(QString output MEMBER m_output NOTIFY programsChanged)
    Q_PROPERTY(QString prober MEMBER m_prober NOTIFY programsChanged)

public:
    explicit AudioPlayer(QObject *parent = nullptr);
    ~AudioPlayer() override;

    QString source() const { return m_source; }
    void setSource(const QString &path);
    bool playing() const { return m_playing; }
    int position() const { return m_position; }
    int duration() const { return m_duration; }
    QString error() const { return m_error; }

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle() { m_playing ? pause() : play(); }
    Q_INVOKABLE void seek(int ms);

Q_SIGNALS:
    void sourceChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    void errorChanged();
    void programsChanged();

private:
    void startAt(int ms);
    void halt();
    void probe();
    void onOutputExited(int exitCode, QProcess::ExitStatus status);
    void setPlaying(bool p);
    void setPosition(int ms);
    void setError(const QString &e);
    bool haveDecoder() const;

    QString m_source;
    bool m_playing = false;
    int m_position = 0;
    int m_duration = -1;
    int m_startedAt = 0; // position the current run started from
    bool m_halting = false;
    QString m_error;
    QString m_decoder = QStringLiteral("ffmpeg");
    QString m_output = QStringLiteral("pw-play");
    QString m_prober = QStringLiteral("ffprobe");

    QProcess m_decode;
    QProcess m_play;
    QProcess m_probe;
    QElapsedTimer m_clock;
    QTimer m_tick;
};
