#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QStringView>
#include <QVariantMap>
#include <algorithm>

// One read per installation, owned by the currently authenticated Desktop route.
// Only a complete, validated result crosses the queued connection to the UI.
struct DesktopDashboardRead {
    static bool isRequest(QStringView op) {
        return op == u"dashboard_list" || op == u"dashboard_get";
    }

    static bool validPath(const QJsonValue &path) {
        if (!path.isString()) return false;
        const auto text = path.toString();
        // The empty path is the default dashboard. Never accept a URL or a filesystem path.
        return text.size() <= 256 && std::all_of(text.cbegin(), text.cend(), [](QChar c) {
            return (c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9') || c == u'_' || c == u'-';
        });
    }

    enum class Status { Pending, Complete, Invalid };
    Status receive(const QJsonObject &data, QVariantMap &result);

    QString id;
    bool listing = false;
    int next = 0;
    int parts = 0;
    QByteArray bytes;
};
