#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ShortcutKeys : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantMap defaults READ defaults CONSTANT)

public:
    static QVariantMap defaults();
    static QVariantMap validated(const QVariantMap &overrides);
    Q_INVOKABLE QString capture(int key, int modifiers) const;
    Q_INVOKABLE QString display(const QString &sequence) const;
};
