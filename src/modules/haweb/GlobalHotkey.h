#pragma once
#include <QKeySequence>
#include <windows.h>

// Shared by the Web and Desktop shortcuts. Both register thread messages,
// so their identifiers must stay distinct even when a canvas is closed.
namespace GlobalHotkey {
inline constexpr int webOverlay = 0x5748;
inline constexpr int webPip = 0x5749;
inline constexpr int desktop = 0x574a;
inline constexpr int desktopAlternate = 0x574b;

inline bool parts(const QString &text, UINT &modifiers, UINT &key) {
    if (text.isEmpty()) {
        modifiers = key = 0;
        return true;
    }
    const QKeySequence sequence(text, QKeySequence::PortableText);
    if (sequence.count() != 1 || sequence[0].key() == Qt::Key_unknown)
        return false;
    const auto combination = sequence[0];
    const auto flags = combination.keyboardModifiers();
    modifiers = MOD_NOREPEAT;
    if (flags & Qt::ControlModifier)
        modifiers |= MOD_CONTROL;
    if (flags & Qt::AltModifier)
        modifiers |= MOD_ALT;
    if (flags & Qt::ShiftModifier)
        modifiers |= MOD_SHIFT;
    if (flags & Qt::MetaModifier)
        modifiers |= MOD_WIN;
    if (!(modifiers & (MOD_CONTROL | MOD_ALT | MOD_WIN)))
        return false;
    const int qtKey = combination.key();
    if ((qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) || (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9))
        key = UINT(qtKey);
    else if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24)
        key = VK_F1 + qtKey - Qt::Key_F1;
    else if (qtKey == Qt::Key_Space)
        key = VK_SPACE;
    else
        return false;
    return true;
}
} // namespace GlobalHotkey
