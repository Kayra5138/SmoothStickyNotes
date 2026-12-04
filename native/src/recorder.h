#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Records a voice note with pw-record, in its own process (no audio code in
// plasmashell). Records to a scratch file and moves it into the vault's
// attachment folder when stopped, so a half-written file never syncs.
class Recorder : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(int elapsed READ elapsed NOTIFY elapsedChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // The attachment's file name, from start() on ("Voice note ….mp3")
    Q_PROPERTY(QString targetName READ targetName NOTIFY recordingChanged)
    // For tests: the recording program and the scratch folder
    Q_PROPERTY(QString program MEMBER m_program NOTIFY settingsChanged)
    Q_PROPERTY(QString scratchFolder MEMBER m_scratchFolder NOTIFY settingsChanged)

public:
    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;

    bool recording() const { return m_process.state() != QProcess::NotRunning && !m_stopping; }
    int elapsed() const { return m_elapsedMs; }
    QString error() const { return m_error; }
    QString targetName() const { return m_targetName; }

    // Starts recording a voice note for a note in notesFolder
    Q_INVOKABLE bool start(const QString &notesFolder);
    // Stops and keeps it: finished("![[Voice note ….mp3]]") follows
    Q_INVOKABLE void stop();
    // Stops and throws it away
    Q_INVOKABLE void cancel();
    // Recordings left in the scratch folder by a shell that went away
    // mid-recording: moved into the attachment folder; their file names
    Q_INVOKABLE QStringList recoverLeftovers(const QString &notesFolder);

Q_SIGNALS:
    void recordingChanged();
    void elapsedChanged();
    void errorChanged();
    void settingsChanged();
    void finished(const QString &embed);
    // Cancelled, or nothing was recorded: no attachment comes
    void discarded();

private:
    void onExited();
    QString keep();
    QString scratchFolder() const;
    void setError(const QString &e);

    QProcess m_process;
    QTimer m_tick;
    QElapsedTimer m_clock;
    int m_elapsedMs = 0;
    bool m_stopping = false;
    bool m_cancelled = false;
    QString m_scratchFile;
    QString m_targetFolder;
    QString m_targetName;
    QString m_error;
    QString m_program = QStringLiteral("pw-record");
    QString m_scratchFolder;
};
