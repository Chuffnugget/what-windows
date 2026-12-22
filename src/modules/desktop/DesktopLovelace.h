#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>

// Lovelace data only. Parsing never loads resources or executes actions.
namespace DesktopLovelace {
QJsonObject parse(const QByteArray &bytes, QString &error, QStringList *warnings = nullptr);
bool validate(const QJsonObject &doc, QString &error);
QByteArray encode(const QJsonObject &doc);
QStringList warnings(const QJsonObject &doc);
QStringList buttonReadings(const QJsonObject &fields);
QJsonArray renderedViews(const QJsonObject &document);
}
