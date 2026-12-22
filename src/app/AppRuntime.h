#pragma once
#include <QElapsedTimer>
#include <QJsonObject>
#include <QStringList>
#include <memory>

// Used only by the app diagnostics worker. Samples the current process, not its helpers.
class AppUsage {
public:
    QJsonObject sample();
    // These go to every paired installation in the app status envelope.
    // They can also be displayed locally, but have no per-reading route.
    static bool automaticDiagnostic(const QString &id) {
        return id == QLatin1StringView("app_cpu") || id == QLatin1StringView("app_memory")
               || id == QLatin1StringView("app_uptime");
    }
    static double cpuPercent(quint64 cpuTicks, qint64 elapsedNs, unsigned processors);

private:
    QElapsedTimer clock;
    quint64 previousCpu = 0;
};

namespace AppRestart {
// The replacement waits before opening the profile or taking its single-instance lock.
inline constexpr unsigned handoffTimeoutMs = 30000;
class Handoff {
public:
    Handoff();
    ~Handoff();
    Q_DISABLE_COPY(Handoff)
    QString token() const;
    bool waitForChild(unsigned timeoutMs) const;
    bool approve() const;

private:
    struct State;
    std::unique_ptr<State> state;
};

QString launch(const QString &executable, QStringList arguments, const QString &workingDirectory,
               const Handoff &handoff);
bool waitForApproval(const QString &token, unsigned timeoutMs = handoffTimeoutMs);
bool waitForPrevious(qint64 processId, unsigned timeoutMs = handoffTimeoutMs);
} // namespace AppRestart
