#include "PlayerController.h"

#include <QGuiApplication>
#include <QStandardPaths>
#include <QIcon>
#include <QFileInfo>
#include <QUrl>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include <cstdlib>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral(KADRIO_PRODUCT));
    app.setApplicationVersion(QStringLiteral(KADRIO_RELEASE_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/kadrio.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQmlApplicationEngine engine;
    engine.loadFromModule("Kadrio", KADRIO_ENTRY);
    if (engine.rootObjects().isEmpty()) {
        return EXIT_FAILURE;
    }
    auto *player = engine.rootObjects().first()->findChild<PlayerController *>("player");
    if (!player) {
        return EXIT_FAILURE;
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
