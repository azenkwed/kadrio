#pragma once

#include "AudioOutput.h"
#include "PlayerLibrary.h"
#include "Subtitles.h"
#include "media/reader.h"
#include "media/session.h"

#include <QElapsedTimer>
#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

class MediaPlayback;

class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(PlayerLibrary *library READ library CONSTANT)
    Q_PROPERTY(bool canSavePlaylist READ canSavePlaylist NOTIFY playlistChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(RepeatMode repeatMode READ repeatMode WRITE setRepeatMode NOTIFY navigationChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY navigationChanged)
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY navigationChanged)
    Q_PROPERTY(bool hasPrevious READ hasPrevious NOTIFY navigationChanged)
    Q_PROPERTY(bool canStep READ canStep NOTIFY playbackChanged)
    Q_PROPERTY(Subtitles *subtitles READ subtitles CONSTANT)
    Q_PROPERTY(bool addingFolder READ addingFolder NOTIFY addingFolderChanged)
    Q_PROPERTY(int folderCount READ folderCount NOTIFY folderProgressChanged)
    Q_PROPERTY(QString folderError READ folderError NOTIFY folderProgressChanged)
    Q_PROPERTY(QAbstractItemModel *playlistModel READ playlistModel CONSTANT)
    Q_PROPERTY(int playlistCount READ playlistCount NOTIFY playlistChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY currentIndexChanged)
    Q_PROPERTY(QStringList playlist READ playlist NOTIFY playlistChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playbackChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY playbackChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY playbackChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY playbackChanged)
    Q_PROPERTY(qint64 loopStartMs READ loopStartMs NOTIFY loopChanged)
    Q_PROPERTY(qint64 loopEndMs READ loopEndMs NOTIFY loopChanged)
    Q_PROPERTY(bool seeking READ seeking NOTIFY playbackChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY playbackChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool opening READ opening NOTIFY mediaChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY mediaChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY mediaChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY mediaChanged)
    Q_PROPERTY(bool currentSourceLocal READ currentSourceLocal NOTIFY mediaChanged)
    Q_PROPERTY(bool canBookmark READ canBookmark NOTIFY playbackChanged)
    Q_PROPERTY(bool hardwareDecoding READ hardwareDecoding WRITE setHardwareDecoding NOTIFY hardwareDecodingChanged)
    Q_PROPERTY(QString videoDecoder READ videoDecoder NOTIFY mediaChanged)
    Q_PROPERTY(bool nativeVideo MEMBER m_nativeVideo)
    Q_PROPERTY(bool audioUnavailable READ audioUnavailable NOTIFY mediaChanged)
    Q_PROPERTY(QStringList audioDevices READ audioDevices NOTIFY audioDevicesChanged)
    Q_PROPERTY(int audioDeviceIndex READ audioDeviceIndex NOTIFY audioDevicesChanged)
    Q_PROPERTY(int audioDelayMs READ audioDelayMs WRITE setAudioDelayMs NOTIFY audioDelayChanged)
    Q_PROPERTY(QString details READ details NOTIFY mediaChanged)
    Q_PROPERTY(QVariantMap fileDetails READ fileDetails NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY mediaChanged)
    Q_PROPERTY(QVariantList videoTracks READ videoTracks NOTIFY mediaChanged)
    Q_PROPERTY(int audioIndex READ audioIndex NOTIFY mediaChanged)
    Q_PROPERTY(int videoIndex READ videoIndex NOTIFY mediaChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY pictureControlsChanged)
    Q_PROPERTY(int contrast READ contrast WRITE setContrast NOTIFY pictureControlsChanged)
    Q_PROPERTY(int saturation READ saturation WRITE setSaturation NOTIFY pictureControlsChanged)
    Q_PROPERTY(bool surroundEnabled READ surroundEnabled WRITE setSurroundEnabled NOTIFY surroundEnabledChanged)
    Q_PROPERTY(int equalizerBass READ equalizerBass WRITE setEqualizerBass NOTIFY equalizerChanged)
    Q_PROPERTY(int equalizerMid READ equalizerMid WRITE setEqualizerMid NOTIFY equalizerChanged)
    Q_PROPERTY(int equalizerTreble READ equalizerTreble WRITE setEqualizerTreble NOTIFY equalizerChanged)

public:
    enum RepeatMode { RepeatOff, RepeatOne, RepeatAll };
    Q_ENUM(RepeatMode)
    double speed() const { return m_speed; }
    void setSpeed(double speed);
    RepeatMode repeatMode() const { return m_repeat; }
    void setRepeatMode(RepeatMode mode);
    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool enabled);
    bool hasNext() const { return adjacentIndex(1) >= 0; }
    bool hasPrevious() const { return adjacentIndex(-1) >= 0; }
    bool canStep() const;
    Q_INVOKABLE void stepFrame(int direction);
    Q_INVOKABLE bool saveScreenshot(const QString &path) const;
    Q_INVOKABLE void next() { select(adjacentIndex(1)); }
    Q_INVOKABLE void previous() { select(adjacentIndex(-1)); }

    explicit PlayerController(QObject *parent = nullptr);
    PlayerController(std::unique_ptr<AudioOutput> audio, QObject *parent);
    ~PlayerController() override;
    void loadSettings(const QString &path);
    PlayerLibrary *library() { return &m_library; }
    bool canSavePlaylist() const;
    Q_INVOKABLE bool savePlaylist(const QString &name);
    Q_INVOKABLE void addPlaylist(const QString &name);
    Q_INVOKABLE void openRecent(const QString &path);

    Subtitles *subtitles() { return &m_subtitles; }
    bool addingFolder() const { return bool(m_folderScan); }
    int folderCount() const { return m_folderCount; }
    QString folderError() const { return m_folderError; }
    QAbstractItemModel *playlistModel() { return &m_visibleRows; }
    Q_INVOKABLE void filterPlaylist(const QString &query, const QString &kind);
    Q_INVOKABLE int visiblePlaylistRow(int row) const;
    Q_INVOKABLE void sortPlaylist(bool descending);
    int playlistCount() const { return int(m_playlist.size()); }
    QString currentName() const { return m_playlist.value(currentIndex()).name; }
    QStringList playlist() const;
    int currentIndex() const;
    bool playing() const { return !m_opening && m_playback.state == KADRIO_PLAYING; }
    bool paused() const { return m_playback.state == KADRIO_PAUSED; }
    bool ended() const { return m_playback.state == KADRIO_ENDED; }
    qint64 positionMs() const { return m_playback.position_us / 1000; }
    bool seeking() const { return m_seeking; }
    qint64 durationMs() const { return m_playback.duration_us / 1000; }
    QString error() const { return m_error; }
    bool opening() const { return m_opening; }
    bool failed() const { return m_failed; }
    bool loaded() const { return m_loaded; }
    bool hasVideo() const { return m_hasVideo; }
    bool currentSourceLocal() const;
    bool hardwareDecoding() const { return m_hardwareDecoding; }
    void setHardwareDecoding(bool enabled);
    QString videoDecoder() const { return m_videoDecoder; }
    bool audioUnavailable() const { return m_audioUnavailable; }
    QStringList audioDevices() const;
    int audioDeviceIndex() const;
    int audioDelayMs() const { return m_audioDelayMs; }
    void setAudioDelayMs(int delay);
    Q_INVOKABLE void selectAudioDevice(int index);
    QString details() const { return m_details; }
    QVariantMap fileDetails() const;
    QVariantList audioTracks() const;
    QVariantList chapters() const { return m_loaded ? m_chapters : QVariantList{}; }
    QVariantList videoTracks() const;
    int audioIndex() const { return m_loaded ? m_info.audio_index : -1; }
    int videoIndex() const { return m_loaded ? m_info.video_index : -1; }
    QVideoSink *videoSink() const { return m_videoSink; }
    void setVideoSink(QVideoSink *sink);
    qreal volume() const { return m_volume; }
    void setVolume(qreal volume);
    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    int brightness() const { return m_brightness; }
    int contrast() const { return m_contrast; }
    int saturation() const { return m_saturation; }
    void setBrightness(int value);
    void setContrast(int value);
    void setSaturation(int value);
    bool surroundEnabled() const { return m_surroundEnabled; }
    void setSurroundEnabled(bool enabled);
    int equalizerBass() const { return m_equalizerBass; }
    int equalizerMid() const { return m_equalizerMid; }
    int equalizerTreble() const { return m_equalizerTreble; }
    void setEqualizerBass(int value);
    void setEqualizerMid(int value);
    void setEqualizerTreble(int value);

    Q_INVOKABLE void openFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void openNetworkUrl(const QString &url);
    Q_INVOKABLE void enqueueFolder(const QUrl &folder, bool disc = false);
    Q_INVOKABLE void cancelFolderScan();
    Q_INVOKABLE void requestPlaylistDetails(int row);
    Q_INVOKABLE void enqueueFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void moveItem(int from, int to);
    Q_INVOKABLE void removeItem(int index);
    Q_INVOKABLE void clearPlaylist();
    Q_INVOKABLE void playDemo();
    Q_INVOKABLE void playSilently();
    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void selectAudio(int streamIndex);
    Q_INVOKABLE void selectVideo(int streamIndex);
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void stop();
    Q_INVOKABLE int bufferProgress() const;
    Q_INVOKABLE QString playbackStatistics() const;
    Q_INVOKABLE void seek(qint64 positionMs);
    qint64 loopStartMs() const { return m_loopStartMs; }
    qint64 loopEndMs() const { return m_loopEndMs; }
    Q_INVOKABLE void setLoopStart();
    Q_INVOKABLE void setLoopEnd();
    Q_INVOKABLE void clearLoop();
    bool canBookmark() const { return m_loaded && m_info.track_count && durationMs() > 0 && currentSourceLocal(); }
    Q_INVOKABLE bool addBookmark(const QString &name = {});
    Q_INVOKABLE bool addBookmarkAt(qint64 positionMs);
    Q_INVOKABLE void jumpToBookmark(int index);
    Q_INVOKABLE void removeBookmark(int index);
    Q_INVOKABLE void previewFrame(qint64 positionMs);
    Q_INVOKABLE void dismissError();

signals:
    void hardwareDecodingChanged();
    void speedChanged();
    void navigationChanged();
    void audioDevicesChanged();
    void audioDelayChanged();
    void addingFolderChanged();
    void folderProgressChanged();
    void playlistChanged();
    void currentIndexChanged();
    void playbackChanged();
    void loopChanged();
    void mediaChanged();
    void errorChanged();
    void videoSinkChanged();
    void volumeChanged();
    void mutedChanged();
    void pictureControlsChanged();
    void surroundEnabledChanged();
    void equalizerChanged();

private:
    QVariantList streamTracks(kadrio_track_kind kind) const;
    void selectStream(kadrio_track_kind kind, int index);
    int adjacentIndex(int direction) const;
    void shuffleFrom(quint64 firstId);
    void rememberPosition();
    void finishAppend(int first, bool play);
    enum class Sources { LocalFiles, Network, Saved };
    void appendFiles(const QList<QUrl> &urls, bool play, Sources sources);
    void setCurrentItem(int index, bool play);
    void tick();
    void publish();
    void startStreams(bool keepPicture = false, bool seeking = false, bool fresh = false);
    void refreshAudioDevices();
    QByteArray outputId() const;
    void reconnectAudio();
    void clearOutput(bool keepPicture = false);
    void fail(const QString &reason);

    std::unique_ptr<kadrio_session, decltype(&kadrio_session_destroy)> m_session{
        kadrio_session_create(), kadrio_session_destroy};
    kadrio_snapshot m_playback{};
    PlayerLibrary m_library;
    Subtitles m_subtitles;
    QElapsedTimer m_clock;
    QTimer m_timer;
    std::unique_ptr<AudioOutput> m_audio;
    QList<AudioOutput::Device> m_devices;
    QByteArray m_selectedDevice;
    QString m_selectedName;
    bool m_resumeOnReconnect = false;
    int m_audioDelayMs = 0;
    std::unique_ptr<MediaPlayback> m_streams;
    QPointer<QVideoSink> m_videoSink;
    struct PlaylistItem {
        quint64 id = 0;
        QString name;
        QString path; // Empty for the built-in demo.
        QString summary;
        bool inspected = false;
    };
    QList<PlaylistItem> m_playlist;
    // Expose new rows without resetting the ListView or copying every filename.
    class PlaylistRows : public QAbstractListModel {
    public:
        explicit PlaylistRows(const QList<PlaylistItem> &items) : m_items(items) {}
        enum Role { Summary = Qt::UserRole + 1, Inspected, QueueRow };
        QHash<int, QByteArray> roleNames() const override {
            return {{Qt::DisplayRole, "fileName"}, {Summary, "summary"},
                    {Inspected, "inspected"}, {QueueRow, "queueRow"}};
        }
        int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_count; }
        QVariant data(const QModelIndex &index, int role) const override;
        void sync();
    private:
        const QList<PlaylistItem> &m_items;
        int m_count = 0;
    } m_rows{m_playlist};
    QSortFilterProxyModel m_visibleRows;
    QList<quint64> m_order;
    RepeatMode m_repeat = RepeatOff;
    bool m_shuffle = false;
    double m_speed = 1.0;
    qint64 m_frameStart = -1;
    qint64 m_frameEnd = -1;
    int m_videoRecoveries = 0;
    bool m_recoveringVideo = false;
    QElapsedTimer m_recoveryClock;
    bool m_snapToFrame = false;
    quint64 m_currentId = 0;
    quint64 m_nextId = 1;
    std::shared_ptr<std::atomic_bool> m_inspection;
    std::shared_ptr<std::atomic_bool> m_rowInspection;
    struct FolderScan;
    std::shared_ptr<FolderScan> m_folderScan;
    QTimer m_folderTimer;
    int m_folderCount = 0;
    QString m_folderError;
    void drainFolder();
    quint64 m_request = 0;
    quint64 m_outputGeneration = 0;
    bool m_opening = false;
    bool m_failed = false;
    bool m_loaded = false;
    kadrio_media_info m_info{};
    QVariantList m_chapters;
    int m_pendingAudio = -1;
    int m_pendingVideo = -1;
    bool m_hasVideo = false;
    bool m_hardwareDecoding = true;
    bool m_hardwareFailed = false;
    bool m_nativeVideo = true;
    QString m_videoDecoder;
    bool m_audioUnavailable = false;
    bool m_silent = false;
    bool m_waitingForFrame = false;
    bool m_seeking = false;
    qint64 m_loopStartMs = -1;
    qint64 m_loopEndMs = -1;
    qint64 m_pendingPreviewMs = -1;
    bool m_muted = false;
    int m_brightness = 100;
    int m_contrast = 100;
    int m_saturation = 100;
    bool m_surroundEnabled = false;
    int m_equalizerBass = 0;
    int m_equalizerMid = 0;
    int m_equalizerTreble = 0;
    qreal m_volume = 0.75;
    QString m_details;
    QString m_error;
};
