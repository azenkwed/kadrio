#include "PlayerController.h"

#include <QGuiApplication>
#include <QStandardPaths>
#include <QIcon>
#include <QFileInfo>
#include <QUrl>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>
#include <QVideoFrame>

#include <cstdlib>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral(KADRIO_PRODUCT));
    app.setApplicationVersion(QStringLiteral(KADRIO_RELEASE_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/kadrio.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    const bool probe = qEnvironmentVariableIsSet("KADRIO_CHECK_VIDEO");
    if (probe) {
        QStandardPaths::setTestModeEnabled(true);
        app.setApplicationName("Kadrio playback check");
    }

    QQmlApplicationEngine engine;
    engine.loadFromModule("Kadrio", KADRIO_ENTRY);
    if (engine.rootObjects().isEmpty()) {
        return EXIT_FAILURE;
    }
    auto *player = engine.rootObjects().first()->findChild<PlayerController *>("player");
    if (!player) {
        return EXIT_FAILURE;
    }
    if (probe) {
        if (app.arguments().size() != 2)
            return EXIT_FAILURE;
        QTimer poll;
        const auto check = qgetenv("KADRIO_CHECK_VIDEO");
        qint64 switchPosition = -1;
        QObject::connect(&poll, &QTimer::timeout, player, [player, check, &switchPosition] {
            if (player->audioUnavailable() && !player->error().isEmpty()) {
                player->playSilently();
            } else if (!player->error().isEmpty()) {
                qWarning() << player->error();
                QCoreApplication::exit(2);
            } else if (player->positionMs() >= 100) {
                if (check.startsWith("audio-")) {
                    if (player->hasVideo() || player->audioIndex() != 0)
                        return;
                    const auto tracks = player->fileDetails().value("tracks").toList();
                    const auto description = tracks.value(0).toMap().value("description").toString();
                    qInfo() << player->details() << description;
                    const int channels = check.mid(6).toInt();
                    const bool matches = !channels || description.contains(
                        QStringLiteral("%1 channels").arg(channels));
                    QCoreApplication::exit(matches ? 0 : 1);
                    return;
                }
                if (!player->videoSink())
                    return;
                const auto frame = player->videoSink()->videoFrame();
                if (frame.toImage().isNull())
                    return;
                if (check == "angles" || check == "tracks") {
                    const bool video = check == "angles";
                    const int index = video ? player->videoIndex() : player->audioIndex();
                    if (switchPosition < 0) {
                        if (index != 1) {
                            QCoreApplication::exit(1);
                            return;
                        }
                        switchPosition = player->positionMs();
                        if (video)
                            player->selectVideo(0);
                        else
                            player->selectAudio(2);
                        return;
                    }
                    if (player->positionMs() < switchPosition + 100 || index != (video ? 0 : 2))
                        return;
                    if (video ? frame.size() != QSize(64, 48) : !player->details().contains("DEU"))
                        return;
                }
                qInfo() << player->videoDecoder() << player->details();
                QCoreApplication::exit(0);
            }
        });
        poll.start(50);
        QTimer::singleShot(15000, player, [] { QCoreApplication::exit(3); });
        player->openFiles({QUrl::fromLocalFile(QFileInfo(app.arguments().at(1)).absoluteFilePath())});
        return app.exec();
    }
    player->loadSettings(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                         + "/player.ini");
    QList<QUrl> files;
    for (const auto &argument : app.arguments().mid(1)) {
        files.append(QUrl::fromLocalFile(QFileInfo(argument).absoluteFilePath()));
    }
    if (!files.isEmpty()) {
        player->openFiles(files);
    }
    return app.exec();
}
