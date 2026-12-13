#pragma once
#include <QDeadlineTimer>
#include <QJsonObject>
#include <functional>

namespace ShellCommand {
enum class Origin { UserCommand, GeneratedWmi };
QString validate(const QJsonObject &args);
QJsonObject run(const QJsonObject &args, const std::function<bool()> &cancelled,
                const std::function<void(bool, const QString &)> &stream = {},
                QDeadlineTimer startBy = QDeadlineTimer::Forever, Origin origin = Origin::UserCommand);
} // namespace ShellCommand
