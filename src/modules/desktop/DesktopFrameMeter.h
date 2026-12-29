#pragma once

#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <array>
#include <memory>

// All times are monotonic milliseconds. One accumulator per measuring view
// keeps Pause, Reset and the optional floating readout independent.
struct DesktopFrameSamples {
    struct Mean {
        double sum = 0;
        int count = 0;
        void add(double value);
        double value() const { return count ? sum / count : 0; }
    };
    struct Motion {
        double start = 0;
        double first = 0;
        double worst = 0;
        qint64 frames = 0;
        qint64 misses = 0;
        double fps = 0;
        double duration = 0;
        bool animated = false;
        Mean cpu;
        Mean gpu;
    };
    // Fixed storage on the render thread. Only the GUI timer computes
    // percentiles and the chart, after releasing the capture lock.
    struct History {
        struct Timing { float elapsed = 0, cpu = 0, gpu = 0; };
        static constexpr int capacity = 256;
        static constexpr int bucket = 8;
        std::array<Timing, capacity> samples{};
        int next = 0;
        int count = 0;
        void append(double elapsed, double cpuMs, double gpuMs);
        QVariantMap summary() const;
    };

    double hz = 0;
    double previous = -1;
    qint64 frames = 0;
    qint64 misses = 0;
    bool continuous = false;
    double demandStart = -1;
    double finalDemandSync = -1;
    bool moving = false;
    bool finishOnSwap = false;
    double finishAfter = 0;
    bool measured = false;
    Motion move;
    Motion lastMove;
    History history;
    Mean interval;
    Mean cpu;
    Mean gpu;
    double worst = 0;

    void beginMove(double now);
    void setActivity(bool demand, bool navigation, double now);
    void submitted(double now, double cpuMs, double gpuMs, double syncStart = -1);
    void clearInterval();
};

class DesktopFrameMeter : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(bool continuous READ continuous WRITE setContinuous NOTIFY activityChanged)
    Q_PROPERTY(bool navigating READ navigating WRITE setNavigating NOTIFY activityChanged)
    Q_PROPERTY(QVariantMap sample READ sample NOTIFY sampleChanged)
public:
    explicit DesktopFrameMeter(QObject *parent = nullptr);
    ~DesktopFrameMeter() override;
    QQuickWindow *target() const { return target_; }
    void setTarget(QQuickWindow *window);
    bool continuous() const { return continuous_; }
    void setContinuous(bool value);
    bool navigating() const { return navigating_; }
    void setNavigating(bool value);
    QVariantMap sample() const { return sample_; }
    Q_INVOKABLE void reset();
    Q_INVOKABLE void beginMove();
signals:
    void targetChanged();
    void activityChanged();
    void sampleChanged();
private:
    struct Capture;
    void detach();
    void updateActivity();
    void publish();
    void setScreen(QScreen *screen);
    QPointer<QQuickWindow> target_;
    QTimer timer_;
    std::shared_ptr<Capture> capture_;
    QList<QMetaObject::Connection> connections_;
    QMetaObject::Connection refreshConnection_;
    bool continuous_ = false;
    bool navigating_ = false;
    QVariantMap sample_;
};
