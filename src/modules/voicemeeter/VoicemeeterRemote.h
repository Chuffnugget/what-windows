#pragma once

#include <QJsonObject>
#include <QJsonArray>
#include <QtCore/qt_windows.h>
#include <functional>
#include <atomic>
#include <memory>
#include "VoicemeeterButtons.h"

// Called serially on the mixer worker. One login survives mixer stop/start.
class VoicemeeterRemote {
public:
    struct Api {
        using Callback = long(WINAPI *)(void *, long, void *, long);
        using DeviceDescription = long(WINAPI *)(long, long *, unsigned short *, unsigned short *);
        long(WINAPI *login)() = nullptr;
        long(WINAPI *logout)() = nullptr;
        long(WINAPI *dirty)() = nullptr;
        long(WINAPI *type)(long *) = nullptr;
        long(WINAPI *version)(long *) = nullptr;
        long(WINAPI *getFloat)(char *, float *) = nullptr;
        long(WINAPI *getString)(char *, unsigned short *) = nullptr;
        long(WINAPI *setFloat)(char *, float) = nullptr;
        long(WINAPI *setString)(char *, unsigned short *) = nullptr;
        long(WINAPI *script)(unsigned short *) = nullptr;
        long(WINAPI *launch)(long) = nullptr;
        long(WINAPI *level)(long, long, float *) = nullptr;
        long(WINAPI *midi)(unsigned char *, long) = nullptr;
        long(WINAPI *midiSend)(unsigned char *, long) = nullptr;
        long(WINAPI *inputCount)() = nullptr;
        long(WINAPI *outputCount)() = nullptr;
        DeviceDescription inputDescription = nullptr, outputDescription = nullptr;
        long(WINAPI *macroDirty)() = nullptr;
        long(WINAPI *macroGet)(long, float *, long) = nullptr;
        long(WINAPI *macroSet)(long, float, long) = nullptr;
        long(WINAPI *audioRegister)(long, Callback, void *, char *) = nullptr;
        long(WINAPI *audioStart)() = nullptr;
        long(WINAPI *audioStop)() = nullptr;
        long(WINAPI *audioUnregister)() = nullptr;
        VoicemeeterButtons::Set customButton = nullptr;
    };

    VoicemeeterRemote() = default;

    explicit VoicemeeterRemote(Api api) : api_(api) {}

    ~VoicemeeterRemote();
    Q_DISABLE_COPY_MOVE(VoicemeeterRemote)

    QJsonObject read();
    QJsonObject sampleMeter(const QString &channelId) const;
    void disconnect();
    QString set(const QJsonObject &args, const std::function<bool()> &cancelled);
    QJsonObject execute(const QJsonObject &args, const std::function<bool()> &cancelled, bool local = false);
    static QJsonArray readings(const QJsonObject &state);

private:
    struct AudioState {
        std::atomic<long> rate{0}, samples{0}, buffers{0}, inputs{0}, outputs{0};
        std::atomic<float> gain{1.0f};
        std::atomic_bool changed{false}, streaming{false};
        long mode = 0;
        double gainDb = 0;
        bool restartFailed = false;
    };

    static long WINAPI processAudio(void *user, long command, void *data, long);
    QJsonObject audioOperation(const QJsonObject &args);
    QString stopAudio();
    QJsonArray capabilities(bool supportsCustomButtons = false) const;
    void updateLevels();
    std::unique_ptr<AudioState> audio_;
    VoicemeeterButtons buttons_;
    QString connectApi();
    Api api_;
    HMODULE library_ = nullptr;
    bool loggedIn_ = false;
    QJsonObject cached_;
};
