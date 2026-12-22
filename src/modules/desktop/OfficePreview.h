#pragma once
#include <QByteArray>
#include <QVariantMap>
#include <functional>

namespace OfficePreview {
// Render only the currently selected page. The caller supplies a plain-text
// fallback and an accessor for internal OPC parts, never a filesystem base URL.
using Part = std::function<QByteArray(const QString &)>;
void slide(QVariantMap &result, const QByteArray &presentation, const QByteArray &content,
           const QByteArray &relationships, const Part &part);
void word(QVariantMap &result, const QByteArray &content, const QByteArray &relationships,
          const Part &part, int requested);
}
