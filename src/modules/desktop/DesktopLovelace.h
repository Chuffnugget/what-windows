#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QStringList>

// Lovelace data only. Parsing never loads resources or executes actions.
namespace DesktopLovelace {
QJsonObject parse(const QByteArray &bytes, QString &error);
bool validate(const QJsonObject &doc, QString &error);
QByteArray encode(const QJsonObject &doc);
QStringList warnings(const QJsonObject &doc);
}
