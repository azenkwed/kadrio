#pragma once

#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <memory>
#include <atomic>

class WebmConverter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap folders MEMBER m_folders NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList pendingJobs READ pendingJobs NOTIFY changed)
    Q_PROPERTY(QVariantList completedJobs READ completedJobs NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantMap source READ source NOTIFY sourceChanged)
    Q_PROPERTY(QUrl destination READ destination NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(qint64 elapsedMs READ elapsedMs NOTIFY progressChanged)
    Q_PROPERTY(Profile profile READ profile NOTIFY changed)

public:
    enum Profile { WebM, MP4, MkvCopy, Mp3Audio, SrtSubtitle, SupSubtitle, MemeGif, MemeMp4 };
    Q_ENUM(Profile)

    enum State { Idle, Checking, Encoding, Verifying, Cancelling, Cancelled, Failed,
                 AwaitingDestination, Finished, Saving };
    Q_ENUM(State)

    explicit WebmConverter(QObject *parent = nullptr);
    explicit WebmConverter(const QString &tool, QObject *parent = nullptr);
    WebmConverter(const QString &tool, const QString &journalPath, QObject *parent = nullptr);
    ~WebmConverter() override;

    State state() const { return m_state; }
    bool busy() const;
    QVariantList pendingJobs() const;
    QVariantList completedJobs() const { return m_completed; }
    QVariantMap source() const { return m_source; }
    QUrl destination() const { return m_destination; }
    QString message() const { return m_message; }
    int progress() const { return m_progress; }
    qint64 elapsedMs() const { return m_elapsedUs / 1000; }
    Profile profile() const { return m_profile; }
    Q_INVOKABLE bool profileAvailable(Profile profile) const;

    Q_INVOKABLE void prepare(const QVariantMap &source);
    Q_INVOKABLE void prepareProfile(const QVariantMap &source, Profile profile);
    Q_INVOKABLE void start(int video, int audio, const QUrl &destination);
    Q_INVOKABLE void startProfile(Profile profile, int video, int audio, int subtitle,
                                  const QUrl &destination);
    Q_INVOKABLE QUrl localUrl(const QString &path) const { return QUrl::fromLocalFile(path); }
    Q_INVOKABLE QUrl suggestedDestination(const QString &path, Profile profile) const;
    Q_INVOKABLE QUrl withExtension(const QUrl &file, Profile profile) const;
    Q_INVOKABLE QUrl clipDestination(const QString &path, qint64 start, bool gif) const;
    Q_INVOKABLE QString captionImage(const QVariantMap &clip) const;
    Q_INVOKABLE void retryClip();
    Q_INVOKABLE QString reviseClip(const QUrl &destination, const QVariantMap &clip, int audio);
    Q_INVOKABLE void revealResult() const;
    Q_INVOKABLE QString enqueue(const QVariantMap &source, int video, int audio, const QUrl &destination);
    Q_INVOKABLE QString enqueueProfile(const QVariantMap &source, Profile profile, int video, int audio,
                                       int subtitle, const QUrl &destination);
    Q_INVOKABLE QVariantMap enqueueFolder(const QUrl &folder);
    Q_INVOKABLE void removePending(int index);
    Q_INVOKABLE void next();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void saveAs(const QUrl &destination);
    Q_INVOKABLE void discard();

signals:
    void foldersChanged();
    void changed();
    void sourceChanged();
    void progressChanged();

private:
    void setState(State state, const QString &message = {});
    void launch();
    void readProgress();
    void readDiagnostics();
    void processFinished(int code, QProcess::ExitStatus status);
    void publish();
    void saved();
    std::shared_ptr<std::atomic_bool> m_cancelSave;
    void loadJournal();
    void saveJournal() const;
    void discoverCapabilities();

    struct Job {
        QVariantMap source;
        int video;
        int audio;
        int subtitle;
        Profile profile;
        QUrl destination;
        QString temporaryPath;
    };
    QVariantMap m_folders;
    QList<Job> m_pending;
    QUrl outputPath(const QString &path, Profile profile, const QString &suffix, bool batch = false) const;
    Job m_active;
    bool m_hasActive = false;
    QVariantList m_completed;
    QString m_tool;
    QString m_journalPath;
    QString m_h264Encoder;
    bool m_webmAvailable = true;
    bool m_mkvAvailable = true;
    bool m_aacAvailable = true;
    bool m_mp3Available = true;
    bool m_srtAvailable = true;
    bool m_supAvailable = true;
    bool m_gifAvailable = false;
    State m_state = Idle;
    QVariantMap m_source;
    QUrl m_destination;
    int m_video = -1;
    int m_audio = -1;
    int m_subtitle = -1;
    Profile m_profile = WebM;
    qint64 m_durationUs = 0;
    qint64 m_elapsedUs = 0;
    qint64 m_recordUs = -1;
    int m_progress = 0;
    QString m_message;
    QByteArray m_lines;
    QByteArray m_diagnostics;
    std::shared_ptr<QTemporaryDir> m_directory;
    QProcess m_process;
    QTimer m_timeout;
};
