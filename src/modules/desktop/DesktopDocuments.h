#pragma once
#include <QFont>
#include <QUrl>
#include <QVariantMap>
#include <functional>

namespace DesktopDocuments {
bool supports(const QUrl &url);
QVariantMap link(const QUrl &url);
// Returns -1 in the main app and an exit code for the private reader process.
int runHelper(int argc, char **argv);
QVariantMap read(const QString &reference, int page, const std::function<bool()> &cancelled);
QVariantMap worksheetGrid(const QString &text, const QFont &font);
QString filters();
}
