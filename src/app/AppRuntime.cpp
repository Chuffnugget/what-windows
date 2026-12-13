#include "AppRuntime.h"
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QUuid>
#include <windows.h>
#include <psapi.h>
#include <limits>
#include <iterator>

double AppUsage::cpuPercent(quint64 cpuTicks, qint64 elapsedNs, unsigned processors) {
    if (elapsedNs <= 0 || processors == 0)
        return 0;
    // GetProcessTimes counts 100 ns units across all cores. Match Task Manager's 0-100% scale.
    return qBound(0.0, double(cpuTicks) * 10000.0 / double(elapsedNs) / processors, 100.0);
}

QJsonObject AppUsage::sample() {
    QJsonObject result{{"cpu_percent", QJsonValue::Null}, {"memory_bytes", QJsonValue::Null}};
    FILETIME created{}, exited{}, kernel{}, user{};
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        auto ticks = [](FILETIME value) {
            return (quint64(value.dwHighDateTime) << 32) | value.dwLowDateTime;
        };
        const quint64 total = ticks(kernel) + ticks(user);
        if (clock.isValid() && total >= previousCpu)
            result["cpu_percent"] = cpuPercent(total - previousCpu, clock.nsecsElapsed(),
                                               GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
        previousCpu = total;
        clock.start();
    } else {
        clock.invalidate();
    }
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
        result["memory_bytes"] = double(memory.WorkingSetSize);
    return result;
}

namespace {
using Event = std::unique_ptr<void, decltype(&CloseHandle)>;

Event restartEvent(const QString &token, const QString &role, bool create) {
    const auto name = ("Local\\WHAT.Restart." + token + "." + role).toStdWString();
    if (!create)
        return Event(OpenEventW(role == "ready" ? EVENT_MODIFY_STATE : SYNCHRONIZE, FALSE, name.c_str()),
                     &CloseHandle);
    Event event(CreateEventW(nullptr, TRUE, FALSE, name.c_str()), &CloseHandle);
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        event.reset();
    return event;
}
} // namespace

struct AppRestart::Handoff::State {
    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Event ready = restartEvent(token, "ready", true);
    Event approved = restartEvent(token, "approved", true);
    Event cancelled = restartEvent(token, "cancelled", true);
};

AppRestart::Handoff::Handoff() : state(std::make_unique<State>()) {}

AppRestart::Handoff::~Handoff() {
    if (state->cancelled && (!state->approved || WaitForSingleObject(state->approved.get(), 0) != WAIT_OBJECT_0))
        SetEvent(state->cancelled.get());
}

QString AppRestart::Handoff::token() const {
    return state->ready && state->approved && state->cancelled ? state->token : QString{};
}

bool AppRestart::Handoff::waitForChild(unsigned timeoutMs) const {
    return state->ready && WaitForSingleObject(state->ready.get(), timeoutMs) == WAIT_OBJECT_0;
}

bool AppRestart::Handoff::approve() const {
    return waitForChild(0) && state->approved && SetEvent(state->approved.get());
}

bool AppRestart::waitForApproval(const QString &token, unsigned timeoutMs) {
    if (QUuid(token).isNull() || QUuid(token).toString(QUuid::WithoutBraces) != token)
        return false;
    const auto ready = restartEvent(token, "ready", false);
    const auto approved = restartEvent(token, "approved", false);
    const auto cancelled = restartEvent(token, "cancelled", false);
    // Hold both decision handles before signalling readiness. The parent may
    // finish teardown before this process is scheduled again.
    if (!ready || !approved || !cancelled || !SetEvent(ready.get()))
        return false;
    const HANDLE decision[]{approved.get(), cancelled.get()};
    return WaitForMultipleObjects(2, decision, FALSE, timeoutMs) == WAIT_OBJECT_0;
}

QString AppRestart::launch(const QString &executable, QStringList arguments,
                           const QString &workingDirectory, const Handoff &handoff) {
    if (handoff.token().isEmpty())
        return QStringLiteral("Windows could not prepare the restart handoff");
    // Do not carry a previous handoff through successive restarts.
    for (qsizetype i = 0; i < arguments.size();) {
        if (arguments[i] == "--restart-after" || arguments[i] == "--restart-approval") {
            arguments.removeAt(i);
            if (i < arguments.size())
                arguments.removeAt(i);
        } else if (arguments[i].startsWith("--restart-after=") || arguments[i].startsWith("--restart-approval=")) {
            arguments.removeAt(i);
        } else {
            ++i;
        }
    }
    arguments << "--restart-after" << QString::number(QCoreApplication::applicationPid())
              << "--restart-approval" << handoff.token();
    if (!QProcess::startDetached(executable, arguments, workingDirectory))
        return QStringLiteral("Windows could not start the replacement WHAT process");
    return handoff.waitForChild(handoffTimeoutMs)
               ? QString() : QStringLiteral("The replacement WHAT process did not signal readiness");
}

bool AppRestart::waitForPrevious(qint64 processId, unsigned timeoutMs) {
    if (processId <= 0 || processId > std::numeric_limits<DWORD>::max())
        return false;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(processId));
    if (!process)
        return GetLastError() == ERROR_INVALID_PARAMETER; // The original already exited.
    wchar_t path[32768];
    DWORD length = DWORD(std::size(path));
    const bool sameProgram =
        QueryFullProcessImageNameW(process, 0, path, &length) &&
        QDir::fromNativeSeparators(QString::fromWCharArray(path, int(length)))
                .compare(QCoreApplication::applicationFilePath(), Qt::CaseInsensitive) == 0;
    const bool finished = sameProgram && WaitForSingleObject(process, timeoutMs) == WAIT_OBJECT_0;
    CloseHandle(process);
    return finished;
}
