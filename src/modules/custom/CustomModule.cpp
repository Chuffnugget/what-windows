#include "CustomModule.h"
#include "CustomSources.h"
#include <QDateTime>
#include <QSet>
#include <QThread>
#include <QUuid>
#include <utility>

namespace {
QString sourceIssue(const QJsonObject &result) {
    return result["ok"].toBool() ? result["output_warning"].toString() : result["error"].toString();
}

int readBudget(const QJsonObject &definition) {
    // PDH rate counters need two samples separated by a full second.
    return qMax(definition["source"] == "counter" ? 3 : 1, definition["timeout"].toInt(10)) * 1000;
}
} // namespace

CustomModule::CustomModule(bool testing, QObject *parent) : QObject(parent), testMode(testing) {
    pollClock.start();
    timer.setInterval(500);
    connect(&timer, &QTimer::timeout, this, &CustomModule::schedule);
    previewTimeout.setSingleShot(true);
    previewTimeout.setTimerType(Qt::PreciseTimer);
    connect(&previewTimeout, &QTimer::timeout, this, [this] { stopPreview("Test timed out"); });
}

CustomModule::~CustomModule() {
    if (previewLease)
        previewLease->store(false);
    for (auto &state : states)
        state.lease->store(false);
}

QString CustomModule::newId() const {
    return QUuid::createUuid().toString(QUuid::Id128);
}

QVariantMap CustomModule::newDefinition(const QString &mode) const {
    const bool action = mode == "action";
    return QJsonObject{{"id", newId()},
                       {"name", ""},
                       {"description", ""},
                       {"mode", mode},
                       {"source", action ? "script" : "process"},
                       {"enabled", true},
                       {"ha_enabled", false},
                       {"cloud_enabled", false},
                       {"interval", 30},
                       {"timeout", 10},
                       {"shell", "powershell"},
                       {"command", ""},
                       {"format", "text"},
                       {"outputs", QJsonArray{QJsonObject{{"id", newId()},
                                                          {"name", "Reading"},
                                                          {"path", ""},
                                                          {"kind", action ? "text" : "binary"},
                                                          {"unit", ""},
                                                          {"state_class", ""}}}}}
        .toVariantMap();
}

QVariantMap CustomModule::definitionForReading(const QString &id) const {
    for (auto value : sources) {
        const auto definition = value.toObject();
        if ("custom_action_" + definition["id"].toString() == id)
            return definition.toVariantMap();
        for (auto output : definition["outputs"].toArray())
            if ("custom_" + output.toObject()["id"].toString() == id)
                return definition.toVariantMap();
    }
    return {};
}

void CustomModule::restore(QJsonArray definitions, bool enabled, bool control, bool allowCloud) {
    active = enabled;
    controls = control;
    cloud = allowCloud;
    if (active && !testMode)
        timer.start();
    QSet<QString> ids, outputIds;
    for (const auto value : definitions) {
        const auto definition = value.toObject();
        auto error = CustomSources::validate(definition);
        const auto id = definition["id"].toString();
        if (ids.contains(id))
            error = "Duplicate custom source ID";
        for (auto output : definition["outputs"].toArray())
            if (outputIds.contains(output.toObject()["id"].toString()))
                error = "Duplicate custom output ID";
        if (!error.isEmpty() || sources.size() >= 128) {
            emit diagnostic("Custom source was not loaded: " + error);
            continue;
        }
        ids.insert(id);
        for (auto output : definition["outputs"].toArray())
            outputIds.insert(output.toObject()["id"].toString());
        sources.append(definition);
        states.insert(id, State{});
    }
    emit changed();
    emit commandsChanged();
    emit readingsChanged();
}

QVariantList CustomModule::commands() const {
    return entriesForMode("action");
}

QVariantList CustomModule::sensors() const {
    return entriesForMode("sensor");
}

QStringList CustomModule::issues() const {
    QStringList result;
    if (!active)
        return result;
    for (const auto &value : sources) {
        const auto definition = value.toObject();
        const auto state = states.constFind(definition["id"].toString());
        if (!definition["enabled"].toBool() || state == states.cend())
            continue;
        const auto error = sourceIssue(state->result);
        if (!error.isEmpty())
            result.append(definition["name"].toString() + ": " + error);
    }
    return result;
}

QVariantList CustomModule::entriesForMode(const QString &mode) const {
    QVariantList entries;
    for (auto value : sources) {
        auto definition = value.toObject();
        if (definition["mode"] != mode)
            continue;
        const auto state = states.value(definition["id"].toString());
        definition["status"] = sourceIssue(state.result);
        definition["last_attempt"] = state.result["attempt"];
        definition["last_success"] = state.lastSuccess;
        definition["duration_ms"] = state.result["duration_ms"];
        definition["running"] = state.running;
        if (definition["mode"] == "action")
            definition["result"] = state.result;
        entries.append(definition.toVariantMap());
    }
    return entries;
}

QJsonArray CustomModule::readings() const {
    return captureReadings()();
}

std::function<QJsonArray()> CustomModule::captureReadings() const {
    // Qt containers share their storage until modified. Conversion and mapping
    // happen on the catalogue worker, including when many outputs are configured.
    return [definitions = sources, results = states, enabled = active] {
        QJsonArray rows;
        for (auto value : definitions) {
            auto definition = value.toObject();
            definition["enabled"] = enabled && definition["enabled"].toBool();
            for (auto row :
                 CustomSources::readings(definition, results.value(definition["id"].toString()).result))
                rows.append(row);
        }
        return rows;
    };
}

QJsonObject CustomModule::shared(bool forHomeAssistant) const {
    QJsonArray buttons, cloudActions;
    for (auto value : sources) {
        const auto definition = value.toObject();
        if (active && definition["mode"] == "action" &&
            (!forHomeAssistant || definition["ha_enabled"].toBool())) {
            const auto id = "custom_action_" + definition["id"].toString();
            if (definition["ha_enabled"].toBool() && definition["cloud_enabled"].toBool())
                cloudActions.append(id);
            buttons.append(QJsonObject{{"id", "custom_action_" + definition["id"].toString()},
                                       {"name", definition["name"]},
                                       {"local_available", definition["enabled"].toBool()},
                                       {"available", controls && definition["ha_enabled"].toBool() &&
                                                         definition["enabled"].toBool()}});
        }
    }
    return {{"enabled", active},
            {"control_enabled", active && controls},
            {"cloud", cloud},
            {"actions", buttons},
            {"_cloud_actions", cloudActions}};
}

void CustomModule::invalidate(const QString &id) {
    states[id].lease->store(false);
    states[id] = State{};
}

void CustomModule::notifyConfiguration() {
    emit configurationChanged();
    emit commandsChanged();
    emit changed();
    emit readingsChanged();
}

void CustomModule::setEnabled(bool enabled) {
    if (active == enabled)
        return;
    active = enabled;
    if (active && !testMode)
        timer.start();
    else
        timer.stop();
    for (const auto &id : states.keys())
        invalidate(id);
    notifyConfiguration();
}

void CustomModule::setControlEnabled(bool enabled) {
    if (controls == enabled)
        return;
    controls = enabled;
    // Revoke already accepted actions when permission changes.
    for (auto value : sources)
        if (value.toObject()["mode"] == "action")
            invalidate(value.toObject()["id"].toString());
    notifyConfiguration();
}

void CustomModule::setCloudEnabled(bool enabled) {
    if (cloud == enabled)
        return;
    cloud = enabled;
    for (auto value : sources)
        if (value.toObject()["mode"] == "action")
            invalidate(value.toObject()["id"].toString());
    notifyConfiguration();
}

QVariantMap CustomModule::save(const QVariantMap &input) {
    auto definition = QJsonObject::fromVariantMap(input);
    // Do not persist diagnostics or values copied from an expanded editor.
    for (const auto &key : {"status", "last_attempt", "last_success", "duration_ms", "running", "result"})
        definition.remove(key);
    const auto invalid = CustomSources::validate(definition);
    if (!invalid.isEmpty())
        return {{"error", invalid}};
    const auto id = definition["id"].toString();
    int position = -1;
    QSet<QString> used;
    for (int i = 0; i < sources.size(); ++i) {
        const auto previous = sources[i].toObject();
        if (previous["id"] == id) {
            position = i;
            if (previous["mode"] != definition["mode"])
                return {{"error", "Create a new entry to change between a sensor and an action"}};
            for (auto oldValue : previous["outputs"].toArray())
                for (auto newValue : definition["outputs"].toArray()) {
                    const auto old = oldValue.toObject(), next = newValue.toObject();
                    if (old["id"] == next["id"] &&
                        (old["kind"] != next["kind"] || old["unit"] != next["unit"] ||
                         old["state_class"] != next["state_class"]))
                        return {
                            {"error",
                             "Add a new output to change its type, unit or statistics. Existing Home Assistant history keeps its original meaning."}};
                }
        } else
            for (auto output : previous["outputs"].toArray())
                used.insert(output.toObject()["id"].toString());
    }
    for (auto output : definition["outputs"].toArray())
        if (used.contains(output.toObject()["id"].toString()))
            return {{"error", "An output ID belongs to another source"}};
    if (position < 0 && sources.size() >= 128)
        return {{"error", "Maximum 128 custom sources"}};
    if (position < 0)
        sources.append(definition);
    else
        sources[position] = definition;
    invalidate(id);
    notifyConfiguration();
    return {{"id", id}};
}

void CustomModule::remove(const QString &id) {
    for (int i = 0; i < sources.size(); ++i)
        if (sources[i].toObject()["id"] == id) {
            states[id].lease->store(false);
            states.remove(id);
            sources.removeAt(i);
            notifyConfiguration();
            return;
        }
}

void CustomModule::test(const QVariantMap &input) {
    if (testing())
        return;
    auto definition = QJsonObject::fromVariantMap(input);
    definition["enabled"] = true;
    const auto invalid = CustomSources::validate(definition);
    if (!invalid.isEmpty()) {
        lastPreview = {{"ok", false}, {"error", invalid}, {"definition_id", definition["id"]}};
        emit previewChanged();
        return;
    }
    if (!previewJob) {
        previewJob = std::make_unique<BackgroundWorker>("Custom sensor preview", nullptr, 0);
        previewJob->onStatus = [this](const QString &error) {
            if (!error.isEmpty())
                stopPreview("Test failed");
        };
    }
    // A cancelled native call may still occupy the worker. Keep editing and
    // saving available, without starting another potentially blocking call.
    if (previewJob->isRunning()) {
        lastPreview = {{"ok", false}, {"error", "The previous test is still stopping. Try again shortly."},
                       {"definition_id", definition["id"]}};
        emit previewChanged();
        return;
    }
    const auto lease = previewLease = std::make_shared<std::atomic_bool>(true);
    previewId = definition["id"].toString();
    previewTimeout.start(readBudget(definition));
    lastPreview = {};
    previewJob->submit(
        [definition, lease, fake = testReader] {
            if (fake)
                return fake(definition);
            return CustomSources::run(definition, [lease] {
                return !lease->load() || QThread::currentThread()->isInterruptionRequested();
            });
        },
        [this, lease, definition](QJsonObject result) {
            if (previewLease == lease) {
                previewTimeout.stop();
                previewLease.reset();
                result["readings"] = CustomSources::readings(definition, result);
                result["definition_id"] = definition["id"];
                lastPreview = result;
                emit previewChanged();
            }
        });
    emit previewChanged();
}

void CustomModule::cancelTest() {
    stopPreview("Test cancelled");
}

void CustomModule::stopPreview(const QString &message) {
    if (!previewLease)
        return;
    previewTimeout.stop();
    previewLease->store(false);
    previewLease.reset();
    lastPreview = {{"ok", false}, {"error", message}, {"definition_id", previewId}};
    emit previewChanged();
}

void CustomModule::schedule() {
    if (!active || (testMode && !testReader))
        return;
    const auto now = pollClock.elapsed();
    QList<qsizetype> due, wrapped;
    const auto cursorFor = [this](const QString &source) -> qsizetype & {
        if (source == "script" || source == "wmi")
            return nextCommand;
        if (source == "file" || source == "counter")
            return nextFile;
        return nextSystem;
    };
    bool expired = false;
    const auto findWorker = [](auto &pool, const QString &name) -> BackgroundWorker * {
        for (auto &worker : pool) {
            if (!worker)
                worker = std::make_unique<BackgroundWorker>(name, nullptr, 0);
            if (!worker->isRunning())
                return worker.get();
        }
        return nullptr;
    };
    for (qsizetype index = 0; index < sources.size(); ++index) {
        const auto definition = sources[index].toObject();
        const auto id = definition["id"].toString();
        auto &state = states[id];
        if (definition["mode"] != "sensor" || !definition["enabled"].toBool())
            continue;
        // The previous sample can expire while its replacement still has
        // time left. Only the running job's own budget invalidates its result.
        if (state.running && !state.timedOut && now >= state.finishBy) {
            state.timedOut = true;
            state.result = {{"ok", false}, {"error", "Reading exceeded its timeout"}};
            expired = true;
        } else if (state.deadline && now >= state.deadline && state.result.value("ok").toBool()) {
            state.result = {{"ok", false}, {"error", "Reading expired while waiting for a new sample"}};
            expired = true;
        }
        if (state.running || state.next > now)
            continue;
        const auto source = definition["source"].toString();
        // Each pool advances independently. A fast process check at the end
        // of the list must never reset the starting position for scripts.
        (index < cursorFor(source) ? wrapped : due).append(index);
    }
    due.append(wrapped);
    for (const auto index : std::as_const(due)) {
        const auto definition = sources[index].toObject();
        const auto id = definition["id"].toString();
        auto &state = states[id];
        const auto source = definition["source"].toString();
        BackgroundWorker *worker = nullptr;
        if (source == "script" || source == "wmi")
            worker = findWorker(commandReaders, "Custom command sensor");
        else if (source == "file" || source == "counter")
            worker = findWorker(fileCounterReaders, "Custom file or counter sensor");
        else
            worker = findWorker(systemReaders, "Custom process or service sensor");
        if (!worker)
            continue;
        state.running = true;
        const int budget = readBudget(definition);
        state.finishBy = pollClock.elapsed() + budget;
        state.timedOut = false;
        if (!state.result.value("ok").toBool())
            state.deadline = state.finishBy;
        // Resume after the last admitted source when a worker becomes free.
        cursorFor(source) = (index + 1) % sources.size();
        const auto lease = state.lease;
        worker->submit(
            [definition, lease, fake = testReader, clock = pollClock] {
                auto result = fake ? fake(definition)
                                   : CustomSources::run(definition, [lease] {
                                         return !lease->load() || QThread::currentThread()->isInterruptionRequested();
                                     });
                // A delayed GUI callback does not extend the actual read.
                return std::make_pair(std::move(result), clock.elapsed());
            },
            [this, id, lease, definition, budget](std::pair<QJsonObject, qint64> completion) {
                if (!states.contains(id) || states[id].lease != lease)
                    return;
                auto &[result, finished] = completion;
                auto &state = states[id];
                state.running = false;
                const auto oldIssue = sourceIssue(state.result);
                state.timedOut = finished >= state.finishBy;
                if (state.timedOut && result["ok"].toBool())
                    result = {{"ok", false}, {"error", "Reading exceeded its timeout"}};
                state.result = result;
                state.failures = result["ok"].toBool() ? 0 : qMin(6, state.failures + 1);
                if (result["ok"].toBool())
                    state.lastSuccess = result["attempt"].toString();
                // Failed probes back off independently; other sensors keep their schedules.
                const auto delay = qMax(definition["interval"].toInt() * 1000,
                                        state.failures ? qMin(60000, 1000 << state.failures) : 0);
                state.next = pollClock.elapsed() + delay;
                state.deadline = state.next + budget;
                const auto issue = sourceIssue(result);
                if (oldIssue != issue)
                    emit diagnostic(QString("Custom source %1: %2").arg(
                        id, issue.isEmpty() ? "recovered" : "inspect its status"));
                emit readingsChanged();
                emit changed();
            });
    }
    if (expired) {
        emit readingsChanged();
        emit changed();
    }
}

void CustomModule::runAction(const QString &identifier, const QString &request,
                             std::shared_ptr<std::atomic_bool> remote, bool viaCloud, QDeadlineTimer startBy) {
    const auto id = identifier.startsWith("custom_action_") ? identifier.mid(14) : identifier;
    for (auto value : sources) {
        const auto definition = value.toObject();
        if (definition["id"] != id || definition["mode"] != "action")
            continue;
        if (!active || !definition["enabled"].toBool() ||
            (remote && (!controls || !definition["ha_enabled"].toBool() ||
                        (viaCloud && (!cloud || !definition["cloud_enabled"].toBool())))) ||
            (actions && actions->isRunning())) {
            emit actionFinished(request, false,
                                "Custom action is disabled, not permitted or another action is running");
            return;
        }
        const auto lease = states[id].lease;
        if (!actions)
            actions = std::make_unique<BackgroundWorker>("Custom actions");
        states[id].running = true;
        actions->submit(
            [definition, lease, remote, startBy] {
                return CustomSources::run(definition, [lease, remote] {
                    return !lease->load() || (remote && !remote->load()) ||
                           QThread::currentThread()->isInterruptionRequested();
                }, startBy);
            },
            [this, id, lease, request, remote](QJsonObject result) {
                if (states.contains(id) && states[id].lease == lease) {
                    states[id].running = false;
                    states[id].result = result;
                    if (result["ok"].toBool())
                        states[id].lastSuccess = result["attempt"].toString();
                }
                emit changed();
                emit commandsChanged();
                emit actionFinished(request, result["ok"].toBool(),
                                    result["ok"].toBool() ? "Action completed"
                                    : remote ? "Command failed; inspect its result on WHAT's Commands page"
                                             : result["error"].toString());
            });
        emit changed();
        emit commandsChanged();
        return;
    }
    emit actionFinished(request, false, "Custom action no longer exists");
}
