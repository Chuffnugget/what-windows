#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QtCore/qt_windows.h>
#include <array>

// Voicemeeter posts its button events to a window on the mixer worker's event loop.
class VoicemeeterButtons final {
public:
    using Set = long(WINAPI *)(long, long, long, WCHAR *, HWND, long);
    VoicemeeterButtons() = default;
    ~VoicemeeterButtons();
    Q_DISABLE_COPY_MOVE(VoicemeeterButtons)

    QJsonObject execute(Set set, const QJsonObject &args);
    void disconnect(Set set);

private:
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    bool createReceiver();
    HWND receiver = nullptr;
    std::array<LONG, 2> commandIds{};
    LONG nextCommandId = 1;
    QJsonArray events;
    int dropped = 0;
};
