#include "DesktopFrameMeter.h"

#include <QScreen>
#include <rhi/qrhi.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <utility>

namespace {
double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

qint64 missed(double ms, double hz) {
    return hz > 0 ? std::max<qint64>(0, qRound64(ms * hz / 1000.) - 1) : 0;
}
} // namespace

void DesktopFrameSamples::Mean::add(double value) {
    if (value > 0 && std::isfinite(value)) {
        sum += value;
        ++count;
    }
}

void DesktopFrameSamples::History::append(double elapsed, double cpuMs, double gpuMs) {
    if (!(elapsed > 0) || !std::isfinite(elapsed)) return;
    samples[next] = {float(elapsed), float(cpuMs), float(gpuMs)};
    next = (next + 1) % capacity;
    count = (std::min)(count + 1, capacity);
}

QVariantMap DesktopFrameSamples::History::summary() const {
    if (!count) return {};
    std::array<float, capacity> ordered;
    QVariantList peaks;
    peaks.reserve((count + bucket - 1) / bucket);
    Mean recording, rendering;
    float peak = 0;
    // Fill from the right so each bar, except the oldest, spans eight
    // consecutive active frame intervals even after the buffer wraps.
    for (int i = 0; i < count; ++i) {
        const auto &entry = samples[(next + capacity - count + i) % capacity];
        ordered[i] = entry.elapsed;
        peak = (std::max)(peak, entry.elapsed);
        recording.add(entry.cpu);
        rendering.add(entry.gpu);
        if ((count - i - 1) % bucket == 0) {
            peaks.append(peak);
            peak = 0;
        }
    }
    std::sort(ordered.begin(), ordered.begin() + count);
    return {{"count", count}, {"peaks", peaks}, {"p95", ordered[(95 * count - 1) / 100]},
            {"p99", ordered[(99 * count - 1) / 100]}, {"peak", ordered[count - 1]},
            {"cpu", recording.value()}, {"gpu", rendering.value()}};
}

void DesktopFrameSamples::clearInterval() {
    interval = {};
    cpu = {};
    gpu = {};
    worst = 0;
}

void DesktopFrameSamples::beginMove(double now) {
    // An explicit click supersedes a pending destination. Its first frame
    // must have synced after this click, even during an existing animation.
    const bool navigating = moving && !finishOnSwap;
    move = {};
    move.start = now;
    demandStart = finalDemandSync = -1;
    previous = -1; // Do not count the wait for the user's click.
    clearInterval();
    moving = true;
    move.animated = continuous;
    // A tab or unanimated jump can complete in a single frame. If a pan
    // starts during this event, setActivity extends the same measurement.
    finishOnSwap = !navigating;
    finishAfter = now;
}

void DesktopFrameSamples::setActivity(bool demand, bool navigation, double now) {
    if (navigation && !moving) beginMove(now);
    // Profile loading and instantaneous tabs have measurable latency, but
    // only animations and benchmarks expect a frame at every refresh.
    if (moving && demand) move.animated = true;
    // QML stops the animation *before* rendering the destination. Keep that
    // submission in the summary, including a synchronous one-frame switch.
    if (moving && !navigation && !finishOnSwap) finishAfter = now;
    finishOnSwap = moving && !navigation;
    if (!moving && demand != continuous) {
        if (demand) {
            if (finalDemandSync < 0) {
                previous = -1;
                demandStart = now;
            }
            finalDemandSync = -1;
        } else {
            // A wheel step can start and stop before its first submission.
            // Keep it separate from page-move history.
            finalDemandSync = now;
        }
    }
    continuous = demand;
    measured |= demand;
}

void DesktopFrameSamples::submitted(double now, double cpuMs, double gpuMs, double syncStart) {
    ++frames;
    // The render thread can be submitting the previous tab just as the
    // GUI starts a switch. Only a new sync can contain the requested change.
    if (moving && syncStart >= 0 && syncStart < move.start) return;
    if (demandStart >= 0 && syncStart >= 0 && syncStart < demandStart) return;
    const bool finishingDemand = finalDemandSync >= 0;
    if (finishingDemand && previous < 0) previous = demandStart;
    else if (demandStart >= 0) {
        // Include a stall before the first frame of a continuous gesture.
        // FPS still measures only the time between actual submissions.
        worst = (std::max)(worst, now - demandStart);
        misses += missed(now - demandStart, hz);
    }
    demandStart = -1;
    const double dt = now - previous;
    // Long passive gaps are normal on a board which only redraws on demand.
    // During a benchmark or a move retain even multi-second stalls.
    if (previous >= 0 && dt > 0 && (continuous || finishingDemand || moving || dt <= 100)) {
        interval.add(dt);
        worst = (std::max)(worst, dt);
        if (moving) move.worst = (std::max)(move.worst, dt);
        if (continuous || finishingDemand || (moving && move.animated)) {
            history.append(dt, cpuMs, gpuMs);
            const auto lost = missed(dt, hz);
            misses += lost;
            if (moving) move.misses += lost;
        }
    }
    if (moving && move.frames == 0) {
        move.first = (std::max)(0., now - move.start);
        move.misses = move.animated ? missed(move.first, hz) : 0;
        misses += move.misses;
    }
    if (moving) {
        ++move.frames;
        move.cpu.add(cpuMs);
        move.gpu.add(gpuMs);
    }
    cpu.add(cpuMs);
    gpu.add(gpuMs);
    previous = now;
    if (finishingDemand && (syncStart < 0 || syncStart >= finalDemandSync)) {
        finalDemandSync = -1;
        previous = -1;
    }
    if (finishOnSwap && (syncStart < 0 || syncStart >= finishAfter)) {
        move.duration = now - move.start;
        move.fps = move.animated && move.frames > 1 && move.duration > 0
                       ? 1000 * move.frames / move.duration : 0;
        lastMove = move;
        moving = finishOnSwap = false;
        if (!continuous) previous = -1;
    }
}

// Only the render thread touches the in-flight frame. No item access, queued
// signals per frame, GPU waits or allocation in the sampling hot path.
struct DesktopFrameMeter::Capture {
    double start = 0;
    double cpuMs = 0;
    double gpuMs = 0;
    std::mutex lock;
    DesktopFrameSamples readings;
};

DesktopFrameMeter::DesktopFrameMeter(QObject *parent) : QObject(parent) {
    timer_.setInterval(250);
    connect(&timer_, &QTimer::timeout, this, &DesktopFrameMeter::publish);
}

DesktopFrameMeter::~DesktopFrameMeter() {
    detach();
}

void DesktopFrameMeter::detach() {
    timer_.stop();
    for (const auto &connection : std::as_const(connections_)) disconnect(connection);
    connections_.clear();
    disconnect(refreshConnection_);
    capture_.reset();
    target_.clear();
}

void DesktopFrameMeter::setTarget(QQuickWindow *window) {
    if (window == target_ && bool(capture_) == bool(window)) return;
    detach();
    if (window) {
        target_ = window;
        auto state = capture_ = std::make_shared<Capture>();
        // Direct callbacks retain only their capture until the current frame ends,
        // even if the GUI closes a profile or removes the widget mid-frame.
        connections_ << connect(window, &QQuickWindow::beforeSynchronizing, window, [state] {
            state->start = nowMs();
        }, Qt::DirectConnection);
        connections_ << connect(window, &QQuickWindow::afterRendering, window, [state, window] {
            state->cpuMs = state->start > 0 ? nowMs() - state->start : 0;
            state->gpuMs = 0;
            // QRhi returns seconds for the last completed GPU frame, or zero
            // when unavailable. Never stall rendering to read a pending query.
            if (auto *chain = window->swapChain()) {
                if (auto *cb = chain->currentFrameCommandBuffer())
                    state->gpuMs = cb->lastCompletedGpuTime() * 1000;
            }
        }, Qt::DirectConnection);
        connections_ << connect(window, &QQuickWindow::frameSwapped, window, [state] {
            const auto now = nowMs();
            std::lock_guard guard(state->lock);
            state->readings.submitted(now, state->cpuMs, state->gpuMs, state->start);
            state->start = state->cpuMs = state->gpuMs = 0;
        }, Qt::DirectConnection);
        connections_ << connect(window, &QWindow::screenChanged, this, &DesktopFrameMeter::setScreen);
        connections_ << connect(window, &QObject::destroyed, this, [this] { setTarget(nullptr); });
        setScreen(window->screen());
        timer_.start();
    } else {
        reset();
    }
    emit targetChanged();
}

void DesktopFrameMeter::setScreen(QScreen *screen) {
    disconnect(refreshConnection_);
    if (screen)
        refreshConnection_ = connect(screen, &QScreen::refreshRateChanged, this, &DesktopFrameMeter::reset);
    reset();
}

void DesktopFrameMeter::beginMove() {
    if (!capture_ || !target_) return;
    {
        std::lock_guard guard(capture_->lock);
        capture_->readings.beginMove(nowMs());
    }
    target_->update();
}

void DesktopFrameMeter::setNavigating(bool value) {
    if (navigating_ == value) return;
    navigating_ = value;
    updateActivity();
    if (target_ && !value) target_->update();
}

void DesktopFrameMeter::setContinuous(bool value) {
    if (continuous_ == value) return;
    continuous_ = value;
    updateActivity();
    if (target_ && !value) target_->update();
}

void DesktopFrameMeter::updateActivity() {
    if (capture_) {
        std::lock_guard guard(capture_->lock);
        capture_->readings.setActivity(continuous_, navigating_, nowMs());
    }
    emit activityChanged();
}

void DesktopFrameMeter::reset() {
    const auto *screen = target_ ? target_->screen() : nullptr;
    const auto hz = screen ? screen->refreshRate() : 0.;
    if (capture_) {
        std::lock_guard guard(capture_->lock);
        auto &data = capture_->readings;
        data = {};
        data.hz = hz;
        data.setActivity(continuous_, navigating_, nowMs());
    }
    sample_ = {{"hz", hz}};
    emit sampleChanged();
}

void DesktopFrameMeter::publish() {
    if (!capture_) return;
    DesktopFrameSamples data;
    {
        std::lock_guard guard(capture_->lock);
        data = capture_->readings;
        capture_->readings.clearInterval();
    }
    const bool idle = !data.continuous && !data.moving && !data.interval.count;
    // Do not turn our own idle readout into a periodic source of redraws.
    if (idle && sample_.value("idle").toBool()
        && sample_.value("frames").toLongLong() > 0
        && sample_.value("lastStart").toDouble() == data.lastMove.start
        && sample_.value("misses").toLongLong() == data.misses)
        return;

    const auto ms = data.interval.value();
    QVariantMap next{
        {"hz", data.hz}, {"idle", idle}, {"frames", data.frames},
        {"fps", ms > 0 ? 1000 / ms : 0.}, {"frameMs", ms}, {"worstMs", data.worst},
        {"history", data.history.summary()},
        {"cpuMs", idle ? 0. : data.cpu.value()}, {"gpuMs", idle ? 0. : data.gpu.value()},
        {"hasEstimate", data.hz > 0 && data.measured}, {"misses", data.misses},
        {"lastStart", data.lastMove.start}, {"lastFps", data.lastMove.fps},
        {"lastDurationMs", data.lastMove.duration},
        {"lastFirstMs", data.lastMove.first}, {"lastWorstMs", data.lastMove.worst},
        {"lastMisses", data.lastMove.misses}, {"lastFrames", data.lastMove.frames},
        {"lastCpuMs", data.lastMove.cpu.value()}, {"lastGpuMs", data.lastMove.gpu.value()}
    };
    if (next == sample_) return;
    sample_ = std::move(next);
    emit sampleChanged();
}
