#pragma once
#include <QJsonObject>

namespace DesktopLayoutYaml {
QJsonObject widgetDocument(const QJsonObject &widget);
QJsonObject decodeWidget(const QJsonObject &document, QString &error, bool allowOmittedGeometry = false);
QJsonObject profileDocument(QJsonObject profile);
QJsonObject decodeProfile(QJsonObject document, QString &error);
QByteArray encode(const QJsonObject &document);
QJsonObject parse(const QByteArray &bytes, QString &error);
QJsonObject read(const QString &path, QString &error);
QString write(const QString &path, const QJsonObject &document);
}
