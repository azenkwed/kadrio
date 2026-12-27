#include <QQmlContext>
#include <QFileInfo>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QtQuickTest/quicktest.h>

class WindowSetup : public QObject
{
    Q_OBJECT
    QTemporaryDir m_directory;

public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        // A second test process must never recover an active export from the first.
        QStandardPaths::setTestModeEnabled(true);
        const auto args = QCoreApplication::arguments();
        const auto input = args.value(args.indexOf("-input") + 1);
        QCoreApplication::setApplicationName("Kadrio UI Tests " + QFileInfo(input).fileName());
        engine->rootContext()->setContextProperty("entryPoint", QStringLiteral(KADRIO_ENTRY));
        const auto output = QUrl::fromLocalFile(m_directory.filePath("result.webm"));
        engine->rootContext()->setContextProperty("testOutput", output);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(window, WindowSetup)
#include "test_window.moc"
