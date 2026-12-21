#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>

class WindowSetup : public QObject
{
    Q_OBJECT

public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty("entryPoint", QStringLiteral(KADRIO_ENTRY));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(window, WindowSetup)
#include "test_window.moc"
