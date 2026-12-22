#include <QGuiApplication>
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
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/kadrio.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQmlApplicationEngine engine;
    engine.loadFromModule("Kadrio", KADRIO_ENTRY);
    if (engine.rootObjects().isEmpty()) {
        return EXIT_FAILURE;
    }
    QList<QUrl> files;
    for (const auto &argument : app.arguments().mid(1)) {
        files.append(QUrl::fromLocalFile(QFileInfo(argument).absoluteFilePath()));
    }
    if (!files.isEmpty()) {
        auto *player = engine.rootObjects().first()->findChild<QObject *>("player");
        if (player) {
            QMetaObject::invokeMethod(player, "openFiles", Q_ARG(QList<QUrl>, files));
        }
    }
    return app.exec();
}
