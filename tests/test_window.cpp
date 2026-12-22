#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtQuickTest/quicktest.h>

class WindowSetup : public QObject
{
    Q_OBJECT
    QTemporaryDir m_directory;

public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty("entryPoint", QStringLiteral(KADRIO_ENTRY));
        const auto output = QUrl::fromLocalFile(m_directory.filePath("result.webm"));
        engine->rootContext()->setContextProperty("testOutput", output);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(window, WindowSetup)
#include "test_window.moc"
