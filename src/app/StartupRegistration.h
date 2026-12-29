#pragma once
#include <QSettings>
#include <QString>
#include <chrono>
#include <optional>

namespace StartupRegistration {
struct State {
    bool enabled = false;
    QString error;
};

bool supported();
bool isWhatCommand(const QString &command, const QString &family);
// Bound only the initial status lookup. Interactive Windows approval may
// legitimately need longer. Keep WinRT types out of the Qt/C++17 interface.
template <class Operation>
auto lookupTask(Operation &operation) -> std::optional<decltype(operation.GetResults())> {
    auto status = operation.wait_for(std::chrono::seconds(5));
    if (status == decltype(status)::Started) {
        operation.Cancel();
        return std::nullopt;
    }
    // GetResults preserves the Windows error on failed or cancelled operations.
    return operation.GetResults();
}

// Run on a worker. An absent preference reads the state and migrates the old Run entry.
State update(QSettings &run, const QString &executable, const QString &family,
             std::optional<bool> enabled = {});
} // namespace StartupRegistration
