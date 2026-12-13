#pragma once
#include <QJsonObject>

class QFile;

namespace DesktopLayoutYaml {
inline constexpr int maximumActionTemplates = 16;
QJsonObject widgetDocument(const QJsonObject &widget);
QJsonObject decodeWidget(const QJsonObject &document, QString &error, bool allowOmittedGeometry = false);
QJsonObject profileDocument(QJsonObject profile);
QJsonObject decodeProfile(QJsonObject document, QString &error);
QByteArray encode(const QJsonObject &document);
QJsonObject parse(const QByteArray &bytes, QString &error);
QJsonObject read(QFile &file, QString &error);
QJsonObject read(const QString &path, QString &error);
QJsonObject readLocalProfile(const QString &path, QString &error);
QString write(const QString &path, const QJsonObject &document);
}
