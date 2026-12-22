#include "OptionalWindowsSources.h"
#include "core/BackgroundWorker.h"
#include <algorithm>

namespace OptionalWindows {
bool reportedInUse(quint64 start, quint64 stop) {
    return start != 0 && (stop == 0 || start > stop);
}

bool activityKnown(bool observedActive, bool complete, int count, int limit) {
    return observedActive || (complete && count >= 0 && count <= limit);
}

QStringList keys() {
    return {"audio_activity",  "audio_levels", "camera_usage", "printers", "windows_updates",
            "virtual_desktop", "location",     "bluetooth_le", "bluetooth", "update_restart"};
}

QString featureForId(const QString &id) {
    // Keep existing HA entity IDs while collecting restart state independently.
    if (id == "win_opt_windows_updates_reboot") return "update_restart";
    if (!id.startsWith("win_opt_"))
        return {};
    for (const auto &key : keys())
        if (id.startsWith("win_opt_" + key + '_'))
            return key;
    return {};
}

int scopeForId(const QString &id) {
    const int index = keys().indexOf(featureForId(id));
    return index < 0 ? 0 : 8 + index;
}

bool permitted(const QString &id, const QJsonObject &options) {
    const auto key = featureForId(id);
    return !id.startsWith("win_opt_") || (!key.isEmpty() && options[key].toBool());
}
} // namespace OptionalWindows

struct OptionalWindowsSources::Job {
    // Optional native calls may be waiting for a device. Revocation must not wait on the GUI.
    BackgroundWorker worker{"Optional Windows source", nullptr, 0};
    std::shared_ptr<OptionalWindows::Backend *> backend =
        std::make_shared<OptionalWindows::Backend *>(nullptr);
    qint64 due = 0, started = 0;
    quint64 generation = 0;
    bool timedOut = false;

    ~Job() {
        // FIFO cleanup releases COM and advertisement callbacks on their owner thread.
        worker.post([slot = backend] {
            delete *slot;
            *slot = nullptr;
        });
    }
};

OptionalWindowsSources::OptionalWindowsSources(QObject *parent) : QObject(parent) {
    clock.start();
    timer.setSingleShot(true);
    timer.setTimerType(Qt::PreciseTimer);
    previewTimer.setTimerType(Qt::PreciseTimer);
    previewTimer.setInterval(33);
    connect(&timer, &QTimer::timeout, this, &OptionalWindowsSources::tick);
    connect(&previewTimer, &QTimer::timeout, this, &OptionalWindowsSources::readPreview);
}

OptionalWindowsSources::~OptionalWindowsSources() = default;

void OptionalWindowsSources::setIssue(const QString &feature, const QString &message) {
    if (issueValues.value(feature).toString() == message)
        return;
    if (message.isEmpty())
        issueValues.remove(feature);
    else
        issueValues[feature] = message;
    emit issuesChanged();
}

void OptionalWindowsSources::configure(const QJsonObject &input, bool enabled, bool testing, int interval) {
    QJsonObject next;
    for (const auto &key : OptionalWindows::keys())
        next[key] = enabled && input[key].toBool();
    const int bounded = std::clamp(interval, 200, 2000);
    if (options == next && testMode == testing && publishMs == bounded)
        return;
    const auto previous = options;
    const bool modeChanged = testMode != testing;
    const bool audioChanged = modeChanged || publishMs != bounded ||
                              previous.value("audio_levels") != next.value("audio_levels");
    options = next;
    testMode = testing;
    publishMs = bounded;
    if (audioChanged && !meterValues.isEmpty()) {
        meterValues.clear();
        emit metersChanged();
    }
    for (auto it = jobs.begin(); it != jobs.end();) {
        const auto feature = it->first;
        if (!options[feature].toBool() || modeChanged || (testMode && !testCollector)) {
            // Revocation drops pending delivery immediately. Hold this feature's
            // slot until its old native call and owner-thread cleanup really exit.
            draining.insert(feature);
            it->second->worker.notifyWhenStopped(this, [this, feature] {
                draining.remove(feature);
                tick();
            });
            it = jobs.erase(it);
        } else {
            if (feature == "audio_levels" && audioChanged) {
                ++it->second->generation;
                it->second->due = 0;
            }
            ++it;
        }
    }
    for (const auto &key : OptionalWindows::keys())
        if (!options[key].toBool() && previous.value(key) != options.value(key)) {
            setIssue(key, {});
            emit readingsReady(key, {});
        }
    updatePreviewTimer();
    tick();
}

void OptionalWindowsSources::watchMeter(const QString &id, bool visible) {
    if (!id.startsWith("win_opt_audio_levels_"))
        return;
    if (visible)
        watched.insert(id);
    else
        watched.remove(id);
    updatePreviewTimer();
}

void OptionalWindowsSources::updatePreviewTimer() {
    if (options["audio_levels"].toBool() && !watched.isEmpty() && (!testMode || testCollector)) {
        if (!previewTimer.isActive())
            previewTimer.start();
    } else {
        previewTimer.stop();
    }
}

void OptionalWindowsSources::readPreview() {
    auto it = jobs.find("audio_levels");
    if (it == jobs.end() || watched.isEmpty())
        return;
    auto &job = *it->second;
    if (job.worker.isRunning() || clock.elapsed() >= job.due)
        return;
    const auto epoch = job.generation;
    const auto ids = watched;
    job.started = clock.elapsed();
    job.timedOut = false;
    job.worker.submit(
        [slot = job.backend, ids, fake = testMeterCollector] {
            if (fake)
                return fake(ids);
            return *slot ? (*slot)->collectMeters(ids) : OptionalWindows::Result{};
        },
        [this, epoch, ids](OptionalWindows::Result result) {
            auto &job = *jobs.at("audio_levels");
            if (epoch != job.generation)
                return;
            if (job.timedOut || clock.elapsed() - job.started >= requestTimeoutMs) {
                expire("audio_levels", job);
                timer.start(0);
                return;
            }
            bool changed = false;
            for (const auto &id : ids) {
                if (!watched.contains(id))
                    continue;
                const auto it = result.meters.constFind(id);
                if (it == result.meters.cend()) {
                    changed |= meterValues.remove(id) > 0;
                } else if (!meterValues.contains(id) || meterValues.value(id) != it.value()) {
                    meterValues[id] = it.value();
                    changed = true;
                }
            }
            if (changed)
                emit metersChanged();
        });
}

void OptionalWindowsSources::refreshLocation() {
    if (auto it = jobs.find("location"); it != jobs.end())
        it->second->due = 0;
    tick();
}

void OptionalWindowsSources::expire(const QString &feature, Job &job) {
    if (job.timedOut)
        return;
    job.timedOut = true;
    // The old call still owns its slot. As soon as it returns, collect once
    // instead of waiting out the normal period (15 minutes for Windows Update).
    job.due = 0;
    setIssue(feature, "Windows has not replied for 30 seconds. Waiting for the current request.");
    emit readingsReady(feature, {});
    if (feature == "audio_levels") {
        meterValues.clear();
        emit metersChanged();
    }
}

void OptionalWindowsSources::tick() {
    timer.stop();
    if (testMode && !testCollector)
        return;
    const qint64 now = clock.elapsed();
    qint64 next = -1;
    const auto wakeAt = [&next](qint64 when) {
        if (next < 0 || when < next)
            next = when;
    };
    for (const auto &feature : OptionalWindows::keys()) {
        if (!options[feature].toBool() || draining.contains(feature))
            continue;
        auto &job = jobs[feature];
        if (!job) {
            job = std::make_unique<Job>();
            job->worker.onStatus = [this, entry = job.get()](const QString &) {
                // A preview or slow native call may have occupied the deadline.
                if (entry->due <= clock.elapsed())
                    timer.start(0);
            };
        }
        if (job->worker.isRunning()) {
            // Never queue a second native call behind an unresponsive driver.
            if (!job->timedOut && now - job->started >= requestTimeoutMs) {
                expire(feature, *job);
            } else if (!job->timedOut) {
                wakeAt(job->started + requestTimeoutMs);
            }
            if (job->due > now)
                wakeAt(job->due);
            continue;
        }
        if (now < job->due) {
            wakeAt(job->due);
            continue;
        }
        const int period = feature == "windows_updates" ? 900000
                           : feature == "update_restart" ? 60000
                           : feature == "printers"      ? 30000
                           : feature == "location"      ? 60000
                           : feature == "bluetooth"     ? 10000
                           : feature == "audio_levels"  ? publishMs
                                                        : 1000;
        job->due = now + period;
        wakeAt(qMin(job->due, now + requestTimeoutMs));
        job->started = now;
        job->timedOut = false;
        const auto epoch = job->generation;
        auto opts = options;
        if (feature == "audio_activity" || feature == "audio_levels") {
            opts["audio_activity"] = feature == "audio_activity";
            opts["audio_levels"] = feature == "audio_levels";
        }
        job->worker.submit(
            [slot = job->backend, feature, opts, fake = testCollector] {
                if (fake)
                    return fake(feature, opts);
                try {
                    if (!*slot)
                        *slot = new OptionalWindows::Backend;
                    return (*slot)->collect(feature, opts);
                } catch (...) {
                    OptionalWindows::Result failed;
                    failed.error = "Windows could not initialise this optional source.";
                    return failed;
                }
            },
            [this, epoch, feature](OptionalWindows::Result result) {
                auto &job = *jobs.at(feature);
                if (epoch != job.generation)
                    return;
                if (job.timedOut || clock.elapsed() - job.started >= requestTimeoutMs) {
                    expire(feature, job);
                    timer.start(0);
                    return;
                }
                if (feature == "audio_levels" && meterValues != result.meters) {
                    meterValues = result.meters;
                    emit metersChanged();
                }
                setIssue(feature, result.error);
                emit readingsReady(feature, result.rows);
            });
    }
    if (next >= 0)
        timer.start(int(qMax<qint64>(1, next - clock.elapsed())));
}
