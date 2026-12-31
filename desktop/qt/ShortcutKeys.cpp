#include "ShortcutKeys.h"

#include <QKeySequence>
#include <QSet>

QVariantMap ShortcutKeys::defaults()
{
    static const QVariantMap bindings{
        {"play", QStringLiteral("Space")},
        {"stop", QStringLiteral("")},
        {"previous", QStringLiteral("Ctrl+Left")},
        {"next", QStringLiteral("Ctrl+Right")},
        {"back", QStringLiteral("Left")},
        {"forward", QStringLiteral("Right")},
        {"jump", QStringLiteral("Ctrl+G")},
        {"slower", QStringLiteral("[")},
        {"faster", QStringLiteral("]")},
        {"normal", QStringLiteral("=")},
        {"stepBack", QStringLiteral(",")},
        {"stepForward", QStringLiteral(".")},
        {"shuffle", QStringLiteral("S")},
        {"mute", QStringLiteral("M")},
        {"audio", QStringLiteral("Ctrl+Shift+A")},
        {"fullscreen", QStringLiteral("F")},
        {"pip", QStringLiteral("")},
        {"zoomIn", QStringLiteral("Ctrl+=")},
        {"zoomOut", QStringLiteral("Ctrl+-")},
        {"resetZoom", QStringLiteral("Ctrl+0")},
        {"screenshot", QStringLiteral("Ctrl+Alt+S")},
        {"openSubs", QStringLiteral("Ctrl+Shift+S")},
        {"subtitles", QStringLiteral("V")},
        {"subtitleSettings", QStringLiteral("Ctrl+Shift+T")},
        {"open", QStringLiteral("Ctrl+O")},
        {"enqueue", QStringLiteral("Ctrl+Shift+O")},
        {"folder", QStringLiteral("Ctrl+Shift+F")},
        {"playlist", QStringLiteral("Ctrl+L")},
        {"savedLists", QStringLiteral("Ctrl+Shift+L")},
        {"bookmark", QStringLiteral("Ctrl+B")},
        {"bookmarks", QStringLiteral("Ctrl+Shift+B")},
        {"details", QStringLiteral("Ctrl+I")},
        {"statistics", QStringLiteral("Ctrl+J")},
        {"preferences", QStringLiteral("Ctrl+,")}
    };
    return bindings;
}

namespace {
#ifdef Q_OS_MACOS
// Portable Ctrl maps to Command on macOS. Settings validation also runs
// without a GUI, where platform StandardKey lookups are unavailable.
constexpr QKeyCombination quitKey(Qt::ControlModifier, Qt::Key_Q);
#endif

QString portableShortcut(QKeyCombination combination)
{
    const auto modifiers = combination.keyboardModifiers();
    switch (combination.key()) {
    case Qt::Key_unknown:
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
    case Qt::Key_Escape:
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return {};
    case Qt::Key_Up:
    case Qt::Key_Down:
        if (modifiers == Qt::AltModifier)
            return {};
        [[fallthrough]];
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (!modifiers)
            return {};
        break;
    default:
        break;
    }
    const QKeySequence sequence(combination);
#ifdef Q_OS_MACOS
    if (combination == quitKey)
        return {};
#endif
    const auto text = sequence.toString(QKeySequence::PortableText);
    return QKeySequence::fromString(text, QKeySequence::PortableText) == sequence ? text : QString{};
}
}

QString ShortcutKeys::capture(int key, int modifiers) const
{
    return portableShortcut(QKeyCombination(Qt::KeyboardModifiers::fromInt(modifiers), Qt::Key(key)));
}

QString ShortcutKeys::display(const QString &sequence) const
{
    return QKeySequence::fromString(sequence, QKeySequence::PortableText).toString(QKeySequence::NativeText);
}

QVariantMap ShortcutKeys::validated(const QVariantMap &overrides)
{
    // Validate the complete result so swapping two keys is independent of iteration order.
    const auto bindings = defaults();
    QVariantMap result;
    QSet<QString> assigned;
    for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) {
        const auto value = overrides.value(it.key(), it.value());
        if (value.metaType().id() != QMetaType::QString)
            return {};
        QString text = value.toString();
        if (!text.isEmpty()) {
            auto sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
#ifdef Q_OS_MACOS
            // Discard just the old conflicting override, preserving unrelated edits.
            if (sequence.count() == 1 && sequence[0] == quitKey) {
                sequence = QKeySequence::fromString(it.value().toString(), QKeySequence::PortableText);
                if (sequence.isEmpty())
                    continue;
            }
#endif
            if (sequence.count() != 1)
                return {};
            text = portableShortcut(sequence[0]);
            if (text.isEmpty() || assigned.contains(text))
                return {};
            assigned.insert(text);
        }
        if (text != it.value().toString())
            result.insert(it.key(), text);
    }
    return result;
}
