#pragma once
#include <QJsonObject>
#include <QString>
#include <functional>

class QProcess;

namespace WindowsCommands {
QString permission(const QString &action);
QString validate(const QString &action, const QJsonObject &arguments);
// Returns an empty string on success; never invokes a shell or accepts executable paths.
QString execute(const QString &action, const QJsonObject &arguments, const std::function<bool()> &cancelled);
QString authorizeMediaCommand(QProcess &helper, const std::function<bool()> &cancelled);
QJsonObject powerState();
} // namespace WindowsCommands
