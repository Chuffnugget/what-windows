#pragma once

#include <QJsonObject>
#include <QString>
#include <functional>

namespace FluxControls {
// Blocking local identity and preference lookups. Call on a worker thread.
QJsonObject probe();
// An empty result means Windows queued the message for the verified application.
QString dispatch(const QString &action, const std::function<bool()> &cancelled = {});

#ifdef WHAT_FLUX_NATIVE_TEST
QString fixtureFileVersion(const QString &path);
// Available only in the standalone fixture executable. Targets that executable's PID.
QString dispatchToFixture(const QString &action, const std::function<bool()> &cancelled = {});
#endif
}
