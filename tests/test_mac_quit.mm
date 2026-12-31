#import <AppKit/AppKit.h>

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

// Exercise the actual AppKit menu. The offscreen Quick tests cannot see it.
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QQuickStyle::setStyle("Basic");
    QQmlApplicationEngine engine;
    engine.loadFromModule("Kadrio", KADRIO_ENTRY);
    if (engine.rootObjects().isEmpty())
        return 1;

    bool invoked = false;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
        NSMenuItem *applicationItem = NSApp.mainMenu.itemArray.firstObject;
        NSMenu *menu = applicationItem.submenu;
        for (NSMenuItem *item in menu.itemArray) {
            if (![item.keyEquivalent isEqualToString:@"q"]
                || item.keyEquivalentModifierMask != NSEventModifierFlagCommand
                || item.hidden || !item.enabled)
                continue;
            poll.stop();
            invoked = true;
            [menu performActionForItemAtIndex:[menu indexOfItem:item]];
            break;
        }
    });
    poll.start(100);
    QTimer::singleShot(10000, &app, [] {
        qCritical("The native Command-Q menu item was unavailable or did not quit");
        QCoreApplication::exit(2);
    });
    const int result = app.exec();
    return invoked ? result : 1;
}
