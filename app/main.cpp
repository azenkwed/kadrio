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
        QObject::connect(&poll, &QTimer::timeout, player, [player] {
            if (player->audioUnavailable() && !player->error().isEmpty()) {
                player->playSilently();
            } else if (!player->error().isEmpty()) {
                qWarning() << player->error();
                QCoreApplication::exit(2);
            } else if (player->videoSink() && player->positionMs() >= 100
                       && !player->videoSink()->videoFrame().toImage().isNull()) {
                qInfo() << player->videoDecoder();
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
