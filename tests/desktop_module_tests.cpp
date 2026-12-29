#include "modules/desktop/WhatDesktop.h"
#include "modules/desktop/DesktopBackend.h"
#include "modules/desktop/DesktopArchive.h"
#include "modules/desktop/DesktopLovelace.h"
#include "modules/desktop/DesktopWindowPlacement.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QFont>
#include <QFontDatabase>
#include <QScreen>
#include <QScopeGuard>
#include <QSignalSpy>
#include <qpa/qplatformnativeinterface.h>
#include <QTemporaryDir>
#include <QtTest>
#ifdef Q_OS_WIN
#include <windows.h>
#include <commctrl.h>
#include <QSemaphore>
#include <thread>
#include "modules/haweb/GlobalHotkey.h"

static bool stackedAbove(HWND top, HWND bottom) {
    for (auto hwnd = GetWindow(top, GW_HWNDNEXT); hwnd; hwnd = GetWindow(hwnd, GW_HWNDNEXT))
        if (hwnd == bottom) return true;
    return false;
}

// A non-input desktop can grant activation while declining a global raise.
// Model that boundary with an ordinary window, allowing relative placement
// beneath it. Passing no boundary models a completely denied promotion.
static LRESULT CALLBACK limitCanvasRaise(HWND hwnd, UINT message, WPARAM wp, LPARAM lp,
                                        UINT_PTR, DWORD_PTR data) {
    if (message == WM_WINDOWPOSCHANGING) {
        auto *pos = reinterpret_cast<WINDOWPOS *>(lp);
        const auto guard = reinterpret_cast<HWND>(data);
        if (!(pos->flags & SWP_NOZORDER) &&
            (!guard || pos->hwndInsertAfter == HWND_TOP || stackedAbove(pos->hwndInsertAfter, guard)))
            pos->flags |= SWP_NOZORDER;
    }
    return DefSubclassProc(hwnd, message, wp, lp);
}
#endif

class DesktopModuleTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        // Offscreen/isolated desktop runs do not always enumerate system fonts.
        const auto fonts = qEnvironmentVariable("SystemRoot") + "/Fonts/";
        for (const auto *name : {"segoeui.ttf", "seguisb.ttf", "segoeuib.ttf"})
            QFontDatabase::addApplicationFont(fonts + name);
#endif
    }
    void lovelacePreservesDashboardAndCardFields() {
        QString error = "previous failure";
        const auto dashboard = DesktopLovelace::parse(R"yaml(
title: Upstairs
views:
  - type: sections
    badges: [sensor.hall]
    sections:
      - type: grid
        cards:
          - type: tile
            entity: light.desk
            features: [{type: light-brightness}]
          - type: custom:example
            settings: [on, off, true, 'true', 001, "3", 2.5, null]
            content: |-
              Line one
              {{ states('sensor.desk') }}
  - cards:
      - type: vertical-stack
        cards:
          - type: conditional
            conditions: [{entity: light.desk, state: on}]
            card: {type: button, entity: light.desk, tap_action: {action: toggle}}
      - type: entities
        entities:
          - type: conditional
            conditions: [{entity: light.desk, state: off}]
            row: {entity: sensor.power}
    header: {card: {type: markdown, content: Hello}}
    footer: {card: {type: button, entity: light.desk}}
)yaml", error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto views = dashboard.value("views").toArray();
        QCOMPARE(views.size(), 2);
        const auto cards = views.first().toObject().value("sections").toArray().first().toObject().value("cards").toArray();
        QCOMPARE(cards.size(), 2);
        const auto custom = cards.last().toObject();
        const QJsonArray settings{"on", "off", true, "true", "001", "3", 2.5, QJsonValue::Null};
        QCOMPARE(custom.value("settings").toArray(), settings);
        QCOMPARE(custom.value("content").toString(), QString("Line one\n{{ states('sensor.desk') }}"));
        QCOMPARE(DesktopLovelace::warnings(dashboard).size(), 1);
        for (const auto &doc : {dashboard, custom, cards.first().toObject()}) {
            const auto encoded = DesktopLovelace::encode(doc);
            QVERIFY(!encoded.isEmpty());
            const auto result = DesktopLovelace::parse(encoded, error);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QCOMPARE(result, doc);
        }
        const auto button = DesktopLovelace::parse("type: button\ntap_action: {action: fire-dom-event}", error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!DesktopLovelace::warnings(button).isEmpty());
        QVERIFY(!button.contains("views"));
        QCOMPARE(DesktopLovelace::parse("views: []", error).value("views"), QJsonValue(QJsonArray{}));
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void lovelaceRejectsMalformedAndUnsafeInput() {
        const QList<QByteArray> invalid{
            "", "- type: button", "views: {}", "views: [null]", "views: [{sections: [42]}]",
            "views: [{cards: {}}]", "type: tile", "type: vertical-stack\ncards: [42]",
            "type: conditional\nconditions: []", "type: entities\nentities: sensor.pc",
            "type: entities\nentities: [{type: grid, cards: []}]",
            "views: [{header: {card: 42}}]", "views: [{badges: [null]}]",
            "type: button\ntype: tile", "type: button\nextra: {on: 1, 'on': 2}",
            "type: button\nname: !secret example", "type: button\nextra: !include data.yaml",
            "type: button\nextra: &x [*x]", "type: button\n---\ntype: button",
            "type: button\nextra: {__proto__: {}}", "type: button\nextra: [{constructor: false}]",
            "type: button\nextra: {<<: {}}", "type: button\nname: \"\\0\"", "type: button\nname: \xff",
            "type: button\nextra: " + QByteArray(40, '[') + "1" + QByteArray(40, ']'),
            "type: button\nname: " + QByteArray(2 * 1024 * 1024, 'a'),
        };
        QString error;
        for (const auto &bytes : invalid) {
            error.clear();
            QVERIFY2(DesktopLovelace::parse(bytes, error).isEmpty(), bytes.left(96).constData());
            QVERIFY2(!error.isEmpty(), bytes.left(96).constData());
        }
        QJsonArray cards;
        const QJsonObject button{{"type", "button"}};
        for (int i = 0; i < DesktopArchive::maximumWidgets; ++i) cards.append(button);
        const QJsonObject dashboard{{"views", QJsonArray{QJsonObject{{"cards", cards}}}}};
        QVERIFY2(DesktopLovelace::validate(dashboard, error), qPrintable(error));
        const QJsonObject oversized{{"type", "grid"}, {"cards", cards}}; // The enclosing grid is also a card.
        QVERIFY(!DesktopLovelace::validate(oversized, error));
        QVERIFY(DesktopLovelace::encode(oversized).isEmpty());
        QJsonArray rows;
        for (int i = 0; i < DesktopArchive::maximumWidgets; ++i) rows.append("sensor.power");
        QVERIFY(!DesktopLovelace::validate({{"type", "entities"}, {"entities", rows}}, error));
        QVERIFY(!DesktopLovelace::validate({{"type", "button"}, {"extra", QJsonObject{{"prototype", true}}}}, error));
    }

    void dashboardImportsFollowRouteAndPermission() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}},
                                 QVariantMap{{"id", "away"}, {"enabled", true}}});
        bridge.setRoute("home", "old");
        bridge.setRoute("away", "remote");
        const QVariantMap ready{{"type", "desktop_ready"}, {"dashboard_import", true}};
        auto enabled = [&] { return bridge.installations().first().toMap()["dashboardImport"].toBool(); };
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QSignalSpy results(&bridge, &DesktopHomeAssistant::result);
        bridge.receiveMessage("home", "old", {{"type", "desktop_ready"}, {"dashboard_import", "true"}});
        QVERIFY(!enabled());
        const auto denied = bridge.listDashboards("home");
        QTRY_COMPARE(results.size(), 1);
        QCOMPARE(results.first()[0].toString(), denied);
        QCOMPARE(results.takeFirst()[2].toMap()["code"].toString(), "dashboard_unavailable");
        bridge.receiveMessage("home", "old", ready);
        QVERIFY(enabled());
        QVERIFY(!bridge.installations().last().toMap()["dashboardImport"].toBool());
        bridge.fetchDashboard("home", "../secrets");
        QTRY_COMPARE(results.size(), 1);
        QCOMPARE(results.takeFirst()[2].toMap()["code"].toString(), "invalid_dashboard");
        QVERIFY(requests.isEmpty());

        const auto listId = bridge.listDashboards("home");
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.takeFirst()[2].toJsonObject()["op"].toString(), "dashboard_list");
        const QVariantList dashboards{QVariantMap{{"title", "Overview"}, {"url_path", ""}}};
        const QVariantMap reply{{"type", "desktop_result"}, {"id", listId}, {"ok", true},
                                {"data", QVariantMap{{"dashboards", dashboards}}}};
        bridge.receiveMessage("home", "stale", reply);
        bridge.receiveMessage("away", "remote", reply);
        QVERIFY(results.isEmpty());
        bridge.receiveMessage("home", "old", reply);
        QCOMPARE(results.size(), 1);
        QVERIFY(results.first()[1].toBool());
        QCOMPARE(results.takeFirst()[2].toMap()["data"].toMap()["dashboards"].toList(), dashboards);

        const auto fetch = bridge.fetchDashboard("home", "");
        QCOMPARE(requests.size(), 1);
        const auto message = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(message["id"].toString(), fetch);
        QCOMPARE(message["op"].toString(), "dashboard_get");
        QVERIFY(message["url_path"].isString() && message["url_path"].toString().isEmpty());
        const QVariantMap dashboard{{"views", QVariantList{QVariantMap{{"title", "Main"}}}}};
        QVariantMap full{{"type", "desktop_result"}, {"id", fetch}, {"ok", true}, {"data", dashboard}};
        bridge.receiveMessage("home", "old", full);
        bridge.receiveMessage("home", "old", full);
        QCOMPARE(results.size(), 1);
        QVERIFY(results.first()[1].toBool());
        QCOMPARE(results.takeFirst()[2].toMap()["data"].toMap(), dashboard);

        const auto canceled = bridge.fetchDashboard("home", "dashboard-tablet");
        bridge.cancel(canceled);
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), canceled);
        full["id"] = canceled;
        bridge.receiveMessage("home", "old", full);
        QVERIFY(results.isEmpty());
        const auto revoked = bridge.fetchDashboard("home", "dashboard-tablet");
        bridge.receiveMessage("home", "old", {{"type", "desktop_ready"}});
        QVERIFY(!enabled());
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), revoked);
        full["id"] = revoked;
        bridge.receiveMessage("home", "old", full);
        QTRY_COMPARE(results.size(), 1);
        QCOMPARE(results.takeFirst()[2].toMap()["code"].toString(), "dashboard_unavailable");

        bridge.receiveMessage("home", "old", ready);
        full["id"] = bridge.fetchDashboard("home", "");
        bridge.setRoute("home", "new");
        bridge.receiveMessage("home", "old", ready);
        bridge.receiveMessage("home", "old", full);
        bridge.receiveMessage("home", "new", full);
        QVERIFY(!enabled());
        QTRY_COMPARE(results.size(), 1);
        QVERIFY(!results.first()[1].toBool());
    }

    void dashboardImportTimeoutCancelsRead() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        bridge.setRoute("home", "api");
        bridge.receiveMessage("home", "api", {{"type", "desktop_ready"}, {"dashboard_import", true}});
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QSignalSpy results(&bridge, &DesktopHomeAssistant::result);
        const auto id = bridge.fetchDashboard("home", "tablet");
        QVERIFY(bridge.pending_.contains(id));
        bridge.pending_[id].deadline = QDeadlineTimer(0);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), 1, 2000);
        QCOMPARE(results.last()[0].toString(), id);
        QCOMPARE(results.last()[2].toMap()["code"].toString(), "timeout");
        QCOMPARE(requests.last()[2].toJsonObject()["op"].toString(), "cancel");
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), id);
        QVERIFY(!bridge.deadlineTimer_.isActive());
    }

    void cameraStreamsAreScopedToNegotiatedRoute() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}},
                                 QVariantMap{{"id", "away"}, {"enabled", true}}});
        bridge.setRoute("home", "old");
        bridge.setRoute("away", "remote");
        const QVariantMap camera{{"entity_id", "camera.k2"}};
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QSignalSpy results(&bridge, &DesktopHomeAssistant::result);
        QSignalSpy frames(&bridge, &DesktopHomeAssistant::cameraFrame);
        QSignalSpy released(&bridge, &DesktopHomeAssistant::cameraSlotReleased);
        QVERIFY(bridge.openCamera("home", camera, 10).isEmpty());
        const QVariantMap ready{{"type", "desktop_ready"}, {"camera_stream", true}};
        bridge.receiveMessage("home", "old", ready);
        QVERIFY(bridge.cameraStreaming("home"));
        QVERIFY(!bridge.cameraStreaming("away"));
        QVERIFY(bridge.openCamera("home", camera, 120).isEmpty());
        QVERIFY(bridge.openCamera("home", {{"entity_id", "image.poster"}}, 30).isEmpty());
        QVERIFY(requests.isEmpty());

        const auto handle = bridge.watch("home", camera)["handle"].toString();
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const QVariantMap row{{"entity_id", "camera.k2"}, {"registry_id", "original"}, {"state", "streaming"}};
        bridge.receiveMessage("home", "old", {{"type", "desktop_result"}, {"id", sub},
                                               {"ok", true}, {"rows", QVariantList{row}}});
        const auto id = bridge.openCamera("home", camera, 15);
        QVERIFY(!id.isEmpty());
        QCOMPARE(requests.first()[2].toJsonObject()["expected_registry_id"].toString(), "original");
        const auto additional = bridge.openCamera("home", camera, 30);
        QVERIFY(!additional.isEmpty());
        QVERIFY(bridge.openCamera("home", camera, 30).isEmpty());
        QCOMPARE(requests.size(), 2);
        QVERIFY(!bridge.cameraSlotAvailable("home"));
        bridge.cancel(additional);
        QVERIFY(bridge.cameraSlotAvailable("home"));
        QCOMPARE(released.size(), 1);
        QCOMPARE(released.first().first().toString(), "home");
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), additional);
        requests.clear();

        // JPEG header and dimension checks run on the network worker. Here
        // the UI sees only the already filtered data URI and sequence.
        QVariantMap image{{"type", "desktop_camera"}, {"id", id}, {"seq", 1},
                          {"image", "data:image/jpeg;base64,/9j/2Q=="}};
        bridge.receiveMessage("home", "stale", image);
        bridge.receiveMessage("away", "remote", image);
        QVERIFY(frames.isEmpty());
        bridge.receiveMessage("home", "old", image);
        bridge.receiveMessage("home", "old", image);
        QCOMPARE(frames.size(), 1);
        bridge.ackCamera(id, 2);
        bridge.ackCamera(id, 1);
        bridge.ackCamera(id, 1);
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.first()[2].toJsonObject()["seq"].toInt(), 1);
        bridge.receiveMessage("home", "old", {{"type", "desktop_result"}, {"id", id},
                                               {"ok", false}, {"code", "forbidden"}});
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.last()[2].toMap()["code"].toString(), "forbidden");
        QCOMPARE(released.size(), 2);
        image["seq"] = 2;
        bridge.receiveMessage("home", "old", image);
        QCOMPARE(frames.size(), 1);

        const auto revoked = bridge.openCamera("home", camera, 24);
        bridge.receiveMessage("home", "old", {{"type", "desktop_ready"}});
        QVERIFY(!bridge.cameraStreaming("home"));
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), revoked);
        QTRY_COMPARE(results.size(), 2);
        bridge.receiveMessage("home", "old", ready);
        const auto stale = bridge.openCamera("home", camera, 24);
        bridge.setRoute("home", "next");
        QVERIFY(!bridge.cameraStreaming("home"));
        QTRY_COMPARE(results.size(), 3);
        QCOMPARE(results.last()[0].toString(), stale);
        image["id"] = stale;
        bridge.receiveMessage("home", "next", ready);
        bridge.receiveMessage("home", "old", image);
        bridge.receiveMessage("home", "next", image);
        QCOMPARE(frames.size(), 1);
        bridge.unwatch(handle);
    }

    void cameraStreamTimeoutCancelsReader() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        bridge.setRoute("home", "api");
        bridge.receiveMessage("home", "api", {{"type", "desktop_ready"}, {"camera_stream", true}});
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QSignalSpy results(&bridge, &DesktopHomeAssistant::result);
        const auto id = bridge.openCamera("home", {{"entity_id", "camera.k2"}}, 5);
        QVERIFY(bridge.pending_.contains(id));
        bridge.pending_[id].deadline = QDeadlineTimer(0);
        QTRY_COMPARE_WITH_TIMEOUT(results.size(), 1, 2000);
        QCOMPARE(results.last()[0].toString(), id);
        QCOMPARE(results.last()[2].toMap()["code"].toString(), "timeout");
        QCOMPARE(requests.last()[2].toJsonObject()["op"].toString(), "cancel");
        QCOMPARE(requests.last()[2].toJsonObject()["target"].toString(), id);
        QVERIFY(!bridge.deadlineTimer_.isActive());
    }

    void widgetDetailsQueuePerHomeAndRetryOnlyBusyReads() {
        DesktopHomeAssistant bridge;
        const QVariantMap home{{"id", "home"}, {"enabled", true}};
        const QVariantMap away{{"id", "away"}, {"enabled", true}};
        bridge.setInstallations({home, away});
        bridge.setRoute("home", "first");
        bridge.setRoute("away", "second");
        const QVariantMap sensor{{"entity_id", "sensor.temperature"}};
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QSignalSpy results(&bridge, &DesktopHomeAssistant::result);
        QStringList ids;
        for (int i = 0; i < 24; ++i)
            ids.append(bridge.detail("home", sensor, "history", {}));
        bridge.cancel(ids.takeLast()); // Still queued, so it needs no wire cancellation.
        const auto otherId = bridge.detail("away", sensor, "history", {});
        QTRY_COMPARE(requests.size(), 5);
        QTest::qWait(100);
        QCOMPARE(requests.size(), 5);
        auto reply = [&](const QString &installation, const QString &route, const QString &id, bool ok, const QString &code) {
            bridge.receiveMessage(installation, route, {{"type", "desktop_result"}, {"id", id},
                                  {"ok", ok}, {"code", code}});
        };
        reply("away", "second", otherId, true, {});
        const auto busyId = ids.first();
        reply("home", "first", busyId, false, "busy");
        QCOMPARE(results.size(), 1);
        QSet<QString> returned;
        int busyIdSends = 0;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            while (!requests.isEmpty()) {
                const auto frame = requests.takeFirst();
                const auto message = frame[2].toJsonObject();
                const auto id = message["id"].toString();
                if (id == otherId) continue;
                if (id == busyId && ++busyIdSends == 1) continue;
                if (frame[0] != "home" || frame[1] != "first" || message["op"] != "detail" ||
                    !ids.contains(id) || returned.contains(id)) return false;
                returned.insert(id);
                reply("home", "first", id, true, {});
            }
            return returned.size() == ids.size();
        })(), 6000);
        QCOMPARE(busyIdSends, 2);
        QCOMPARE(results.size(), ids.size() + 1);
        const auto denied = bridge.detail("home", sensor, "history", {});
        QTRY_COMPARE(requests.size(), 1);
        reply("home", "first", denied, false, "forbidden");
        QCOMPARE(results.last().first().toString(), denied);
        QVERIFY(!results.last()[1].toBool());
        for (int i = 0; i < 8; ++i)
            bridge.detail("home", sensor, "history", {});
        bridge.setRoute("home", "replacement");
        QTRY_COMPARE(results.size(), ids.size() + 10);
        QTest::qWait(80);
        QCOMPARE(requests.size(), 1);
    }

    void widgetKeepsDetailDataOnTransientErrorsAndClearsItOnDenial() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        bridge.setRoute("home", "route");
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qt/qml/WHAT/Desktop/widgets/homeassistant/details/DetailView.qml"));
        const QVariantMap binding{{"installationId", "home"}, {"entityId", "sensor.desk"}};
        const QVariantMap tile{{"bridge", QVariant::fromValue(&bridge)}, {"activeOnBoard", true},
                               {"historyAccessible", true}, {"sourceBinding", binding}};
        std::unique_ptr<QObject> view(component.createWithInitialProperties({{"kind", "history"}, {"tile", tile}}));
        QVERIFY2(view, qPrintable(component.errorString()));
        QVERIFY(view->property("ready").toBool());
        const auto script = engine.newQObject(view.get());
        const auto data = [&] { return script.property("detailData").toVariant().toMap(); };
        const auto reply = [&](bool ok, QVariantMap payload) {
            QTRY_COMPARE(requests.size(), 1);
            const auto id = requests.takeFirst()[2].toJsonObject().value("id").toString();
            QCOMPARE(view->property("pending").toString(), id);
            payload.insert("type", "desktop_result");
            payload.insert("id", id);
            payload.insert("ok", ok);
            bridge.receiveMessage("home", "route", payload);
            QVERIFY(view->property("pending").toString().isEmpty());
        };
        const QVariantMap original{{"sample", 21}};
        QVERIFY(QMetaObject::invokeMethod(view.get(), "reload"));
        reply(true, {{"data", original}});
        QCOMPARE(data(), original);

        for (const auto &response : {QVariantMap{{"message", "Read timed out."}, {"code", "timeout"}},
                                     QVariantMap{{"message", "Home Assistant did not respond in time."}}}) {
            QVERIFY(QMetaObject::invokeMethod(view.get(), "reload"));
            reply(false, response);
            QCOMPARE(data(), original);
            QCOMPARE(view->property("message"), response.value("message"));
        }

        QStringList queued;
        for (int i = 0; i < 512; ++i)
            queued.append(bridge.detail("home", {{"entity_id", "sensor.desk"}}, "history", {}));
        QVERIFY(QMetaObject::invokeMethod(view.get(), "reload"));
        for (const auto &id : queued) bridge.cancel(id);
        QTRY_VERIFY(view->property("pending").toString().isEmpty());
        QCOMPARE(view->property("message").toString(), QString("Too many detail reads are waiting for this installation."));
        QCOMPARE(data(), original);

        QVERIFY(QMetaObject::invokeMethod(view.get(), "reload"));
        reply(false, {{"message", "Sharing changed. Request the current selection again."}});
        QVERIFY(data().isEmpty());
    }

    void importedHomeAssistantBindingsRequireReview() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QJsonObject display{{"installationId", "original-a"}, {"installationName", "Home"},
                                  {"entityId", "switch.lamp"}, {"registryId", "original-registry"}};
        auto action = display;
        action["installationId"] = "original-b";
        action["service"] = "switch.turn_on";
        action["data"] = QJsonObject{{"text", "private input"}};
        const QJsonObject bindings{{"display", display}, {"action", action}};
        const QJsonObject button{{"kind", "HaButton"}, {"idKey", "button1"}, {"settings", bindings}};
        auto lampDisplay = display;
        lampDisplay["entityId"] = "light.desk";
        const QJsonObject lamp{{"kind", "HaLight"}, {"idKey", "lamp1"},
                               {"settings", QJsonObject{{"display", lampDisplay}, {"action", QJsonObject{}}}}};
        const QJsonObject entity{{"kind", "HaEntity"}, {"idKey", "entity1"},
                                 {"settings", QJsonObject{{"display", display}}}};
        const QJsonObject future{{"kind", "FutureWidget"}, {"idKey", "future1"},
                                 {"settings", QJsonObject{{"display", QJsonObject{{"style", "simple"}}}}}};
        const QJsonObject profile{{"profile", QJsonObject{{"name", "Shared"}, {"version", 1}}},
                                  {"widgets", QJsonArray{button, future, lamp, entity}}, {"settings", QJsonObject{}}};
        auto path = dir.filePath("shared.whatdesktop");
        QVERIFY(DesktopArchive::writeProfile(path, profile).isEmpty());
        QFile archive(path);
        QVERIFY(archive.open(QIODevice::ReadOnly));
        auto bytes = archive.readAll();
        QVERIFY(!bytes.contains("original-"));
        QVERIFY(!bytes.contains("private input"));
        archive.close();
        QString error;
        auto portable = DesktopArchive::readProfile(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto sources = DesktopArchive::importSources(portable);
        QCOMPARE(sources.size(), 2);
        const auto firstSlot = sources[0].toMap().value("slot").toString();
        const auto secondSlot = sources[1].toMap().value("slot").toString();
        QVERIFY(firstSlot != secondSlot);
        const QVariantList houses{QVariantMap{{"id", "destination"}, {"name", "House"}}};
        QVERIFY(DesktopArchive::remapImportedProfile(portable, {{firstSlot, "removed"}}, houses, error).isEmpty());
        QVERIFY(!error.isEmpty());
        error.clear();
        const auto mapped = DesktopArchive::remapImportedProfile(portable, {{secondSlot, "destination"}}, houses, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto widgets = mapped["widgets"].toArray();
        const auto restored = widgets[0].toObject()["settings"].toObject();
        QCOMPARE(restored["display"].toObject().value("sourceSlot").toString(), firstSlot);
        QVERIFY(!restored["display"].toObject().contains("installationId"));
        QCOMPARE(restored["action"].toObject().value("installationId").toString(), QString("destination"));
        QVERIFY(restored["action"].toObject().value("reviewRequired").toBool());
        QVERIFY(!restored["action"].toObject().contains("data"));
        QCOMPARE(widgets[1].toObject(), future);
        QVERIFY(widgets[2].toObject()["settings"].toObject()["display"].toObject()["reviewRequired"].toBool());
        QVERIFY(!widgets[2].toObject()["settings"].toObject().contains("action"));

        // Older shared files contain only a display binding and no review flag.
        QFile older(dir.filePath("older.whatdesktop"));
        QVERIFY(older.open(QIODevice::WriteOnly));
        older.write(QJsonDocument(QJsonObject{{"format", "WHAT Desktop profile"}, {"version", 1},
                                               {"profile", profile}}).toJson());
        older.close();
        const auto olderImport = DesktopArchive::readProfile(older.fileName(), error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto mappedOlder = DesktopArchive::remapImportedProfile(olderImport, {{firstSlot, "destination"}}, houses, error);
        const auto oldLamp = mappedOlder["widgets"].toArray()[2].toObject()["settings"].toObject()["display"].toObject();
        QCOMPARE(oldLamp["installationId"].toString(), "destination");
        QVERIFY(oldLamp["reviewRequired"].toBool());
        const auto importedEntity = mappedOlder["widgets"].toArray()[3].toObject()["settings"].toObject()["display"].toObject();
        QCOMPARE(importedEntity["installationId"].toString(), "destination");
        QCOMPARE(importedEntity["entityId"].toString(), "switch.lamp");
        QVERIFY(importedEntity["reviewRequired"].toBool());
        QVERIFY(!importedEntity.contains("registryId"));

        DesktopBackend backend(nullptr, dir.filePath("desktop"));
        QVERIFY(!backend.widgetCatalogue().isEmpty());
        backend.importProfile(path);
        QTRY_COMPARE(backend.importSources().size(), 2);
        QVERIFY(backend.transferBusy());
        QVERIFY(!backend.listProfiles().contains("Shared"));
        backend.cancelProfileImport();
        QVERIFY(!backend.transferBusy());
        QVERIFY(!backend.listProfiles().contains("Shared"));
        backend.importProfile(path);
        QTRY_COMPARE(backend.importSources().size(), 2);
        backend.finishProfileImport({});
        QVERIFY(!backend.transferBusy());
        QVERIFY(backend.listProfiles().contains("Shared"));

        // A full WHAT backup restores this PC's own settings, including its existing bindings.
        QJsonObject backup{{"version", 1}, {"current", "Shared"}, {"default", "Shared"},
                           {"profiles", QJsonArray{profile}}};
        const auto backupDir = dir.filePath("restored-backup");
        QVERIFY(DesktopArchive::prepare(backupDir, backup).isEmpty());
        const auto local = DesktopArchive::captureProfile(backupDir, "Shared", error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(local["widgets"].toArray()[0].toObject()["settings"].toObject(), bindings);
        QCOMPARE(local["widgets"].toArray()[2].toObject()["settings"].toObject()["display"].toObject(), lampDisplay);
        QCOMPARE(local["widgets"].toArray()[3].toObject()["settings"].toObject()["display"].toObject(), display);
    }

    void optInAndProfileIsolation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        QVERIFY(!module.enabled());
        QVERIFY(!module.openOnStart());
        QVERIFY(!module.running());
        QVERIFY(!module.open());
        QVERIFY(!QDir(module.profileDirectory()).exists());
        module.setEnabled(true);
        module.setOpenOnStart(true);
        module.setWindowed(true);
        QVERIFY2(module.running(), qPrintable(module.lastError()));
        QVERIFY(module.window()->isVisible());
        module.shutdown();
        settings.sync();
        WhatDesktop restored(settings, dir.path(), true);
        QVERIFY(restored.enabled());
        QVERIFY(restored.openOnStart());
        QVERIFY(restored.windowed());
        QCOMPARE(restored.profileDirectory(), dir.filePath("desktop"));
    }


    void staleCloseCannotShutDownReplacementCanvas() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        WhatDesktop module(settings, dir.path(), true);
        QVERIFY(module.open());
        QPointer<QQuickWindow> first = module.window();
        QVERIFY(first);
        // The outro emits this signal inside a QML callback. Closing its
        // engine must be deferred until after the callback has returned.
        QVERIFY(QMetaObject::invokeMethod(first, "closeRequested", Qt::DirectConnection));
        QCOMPARE(module.window(), first.data());
        module.setEnabled(false);
        QVERIFY(!first);
        module.setEnabled(true);
        QPointer<QQuickWindow> replacement = module.window();
        QVERIFY(replacement);
        QCoreApplication::sendPostedEvents(&module, QEvent::MetaCall);
        QVERIFY(replacement);
        QCOMPARE(module.window(), replacement.data());

        // Closing the current instance should still work.
        QVERIFY(QMetaObject::invokeMethod(replacement, "closeRequested", Qt::DirectConnection));
        QVERIFY(replacement);
        QTRY_VERIFY(!module.running());
        QVERIFY(!replacement);
    }

    void shutdownCancelsQueuedStartup() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        settings.setValue("modules/desktop/open_on_start", true);
        settings.setValue("modules/desktop/windowed", true);
        settings.setValue("modules/desktop/hotkey", QString());
        {
            WhatDesktop normal(settings, dir.path(), false);
            QVERIFY(normal.openOnStart());
            QCoreApplication::sendPostedEvents(&normal, QEvent::MetaCall);
            QVERIFY(normal.running());
        }
        WhatDesktop module(settings, dir.path(), false);
        QVERIFY(!module.running());
        module.shutdown();
        QCoreApplication::sendPostedEvents(&module, QEvent::MetaCall);
        QVERIFY(!module.running());
        QVERIFY(module.open());
        QVERIFY(module.running());
        module.shutdown();
        QVERIFY(!module.running());
    }

    void startupPreservesAnExplicitWindowChoice() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        settings.setValue("modules/desktop/open_on_start", true);
        settings.setValue("modules/desktop/hotkey", QString());
        WhatDesktop module(settings, dir.path(), false);
        QVERIFY(!module.windowed());
        QVERIFY(module.open(true));
        QVERIFY(!(module.window()->flags() & Qt::FramelessWindowHint));
        QCoreApplication::sendPostedEvents(&module, QEvent::MetaCall);
        QVERIFY(!(module.window()->flags() & Qt::FramelessWindowHint));
        QVERIFY(!module.windowed());
#else
        QSKIP("Windows desktop placement");
#endif
    }

    void nativeDesktopQueuedShortcutCancellation_data() {
        QTest::addColumn<QString>("change");
        QTest::newRow("cleared") << QString("clear");
        QTest::newRow("same-id") << QString("reuse");
        QTest::newRow("shutdown") << QString("shutdown");
        QTest::newRow("unchanged") << QString("same");
        QTest::newRow("invalid-replacement") << QString("failure");
    }

    void nativeDesktopQueuedShortcutCancellation() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        settings.setValue("modules/desktop/hotkey", QString());
        WhatDesktop module(settings, dir.path(), false);
        // Register only a spare test combination. No system keystroke is sent.
        for (int n = 24; n >= 13 && module.hotkey().isEmpty(); --n)
            module.setHotkey(QString("Ctrl+Alt+Shift+F%1").arg(n));
        QVERIFY2(!module.hotkey().isEmpty(), qPrintable(module.hotkeyError()));
        const auto queue = [&] {
            MSG message{};
            message.message = WM_HOTKEY;
            message.wParam = GlobalHotkey::desktop;
            qintptr result = 1;
            auto &filter = static_cast<QAbstractNativeEventFilter &>(module);
            return filter.nativeEventFilter("windows_dispatcher_MSG", &message, &result) && result == 0;
        };
        QVERIFY(queue());
        QVERIFY(!module.running());
        QFETCH(QString, change);
        const auto shortcut = module.hotkey();
        if (change == "shutdown") {
            module.shutdown();
        } else if (change == "same") {
            QVERIFY(module.setHotkey(shortcut));
        } else if (change == "failure") {
            QVERIFY(!module.setHotkey("Ctrl"));
            QCOMPARE(module.hotkey(), shortcut);
        } else {
            QVERIFY(module.setHotkey(QString()));
            if (change == "reuse") QVERIFY(module.setHotkey(shortcut));
        }
        QCoreApplication::sendPostedEvents(&module, QEvent::MetaCall);
        QCOMPARE(module.running(), change == "same" || change == "failure");
#else
        QSKIP("Windows global shortcut");
#endif
    }

    void taskbarActionsRestoreExistingCanvas() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.performIconAction("front");
        QVERIFY(!module.running());
        module.setEnabled(true);
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QObject *>();
        QVERIFY(board);
        const auto bounds = window->geometry();
        module.performIconAction("toggle");
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        module.performIconAction("toggle");
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        QCOMPARE(module.window(), window);
        QCOMPARE(window->geometry(), bounds);
        module.performIconAction("edit");
        QVERIFY(board->property("editMode").toBool());
        module.performIconAction("minimise");
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        module.performIconAction("front");
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        module.performIconAction("invalid");
        QCOMPARE(module.window(), window);
        module.performIconAction("close");
        QTRY_VERIFY(!module.running());
        QVERIFY(module.enabled());
        module.performIconAction("edit");
        QVERIFY(module.running());
        QTRY_VERIFY_WITH_TIMEOUT(!module.window()->property("introRunning").toBool(), 8000);
        QVERIFY(module.window()->property("workspaceBoard").value<QObject *>()->property("editMode").toBool());
        module.setEnabled(false);
        module.performIconAction("edit");
        QVERIFY(!module.running());
    }

    void layoutModeButtonAndTemporaryControl() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QObject *>();
        QVERIFY(board);
        QVERIFY(!board->property("editing").toBool());
        auto *button = window->findChild<QObject *>("desktopEditButton");
        QVERIFY(button);
        QCOMPARE(button->property("text").toString(), QString("Edit"));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(board->property("editing").toBool());
        QCOMPARE(button->property("text").toString(), QString("Done"));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(!board->property("editing").toBool());
        QTest::keyPress(window, Qt::Key_Control);
        QVERIFY(board->property("editing").toBool());
        QTest::keyRelease(window, Qt::Key_Control);
        QVERIFY(!board->property("editing").toBool());
        QTest::keyPress(window, Qt::Key_Control);
        QEvent deactivate(QEvent::WindowDeactivate);
        QCoreApplication::sendEvent(window, &deactivate);
        QVERIFY(!board->property("editing").toBool());
    }

    void mainWhatWindowLightsItsDesktopFootprint() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        auto *desktop = module.window();
        QVERIFY(desktop);
        QTRY_VERIFY_WITH_TIMEOUT(!desktop->property("introRunning").toBool(), 8000);
        QQuickWindow main;
        module.setMainWindow(&main);
        main.setGeometry(80, 100, 520, 400);
        main.show();
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == "windows")
            SetWindowPos(reinterpret_cast<HWND>(main.winId()), HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
        QTRY_COMPARE(desktop->property("mainWindowGlow").toRectF().size(), QSizeF(520, 400));
        main.setPosition(150, 170);
        const auto footprint = [&] { return desktop->property("mainWindowGlow").toRectF(); };
        QTRY_VERIFY((footprint().topLeft() - QPointF(desktop->mapFromGlobal(main.position()))).manhattanLength() <= 1);
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == "windows") {
            for (auto *screen : QGuiApplication::screens()) {
                if (qFuzzyCompare(screen->devicePixelRatio(), desktop->devicePixelRatio())) continue;
                main.setScreen(screen);
                main.setGeometry(QRect(screen->availableGeometry().topLeft() + QPoint(40, 40), QSize(520, 400)));
                QTRY_COMPARE(main.screen(), screen);
                QTRY_COMPARE(main.devicePixelRatio(), screen->devicePixelRatio());
                // Compare against Windows' actual client bounds in the canvas's coordinate system.
                RECT bounds{};
                const auto hwnd = reinterpret_cast<HWND>(main.winId());
                const auto canvas = reinterpret_cast<HWND>(desktop->winId());
                QVERIFY(GetClientRect(hwnd, &bounds));
                MapWindowPoints(hwnd, canvas, reinterpret_cast<POINT *>(&bounds), 2);
                const auto dpr = desktop->devicePixelRatio();
                const QRectF expected(bounds.left / dpr, bounds.top / dpr, (bounds.right - bounds.left) / dpr,
                                      (bounds.bottom - bounds.top) / dpr);
                QTRY_COMPARE(footprint(), expected);
                qInfo() << "Verified window footprint at window/canvas DPR" << main.devicePixelRatio() << dpr;
                break;
            }
        }
#endif
        main.hide();
        QTRY_VERIFY(desktop->property("mainWindowGlow").toRectF().isEmpty());
        module.setMainWindow(nullptr);
    }

    void sensorBrowserAddsEntityToItsHomeAndKeepsOwnSubscription() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        auto *bridge = module.homeAssistant();
        bridge->setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}},
                                  QVariantMap{{"id", "away"}, {"name", "Holiday home"}, {"enabled", true}}});
        bridge->setRoute("away", "away-route");
        const QVariantMap entity{{"entity_id", "light.led_helper"}, {"registry_id", "registered-light"},
                                 {"name", "LED Helper"}, {"domain", "light"}};
        QVERIFY(!module.addEntityWidget("away", entity));
        QVERIFY(!module.running());
        settings.setValue("modules/desktop/enabled", true);
        QVERIFY(!module.addEntityWidget("missing", entity));
        QVERIFY(!module.addEntityWidget("home", entity));
        QVERIFY(!module.running());
        {
            DesktopBackend setup(nullptr, module.profileDirectory());
            QVERIFY(setup.saveSetting("profile.current", "Kitchen"));
        }

        QSignalSpy requests(bridge, &DesktopHomeAssistant::request);
        const QVariantMap browserEntity{{"entity_id", "sensor.browser"}};
        const auto browserWatch = bridge->watch("away", browserEntity);
        QVERIFY(!browserWatch.value("handle").toString().isEmpty());
        QVERIFY(module.addEntityWidget("away", entity));
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY(window->property("introStarted").toBool());
        QVERIFY(!window->flags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!window->flags().testFlag(Qt::WindowDoesNotAcceptFocus));
        auto *board = window->property("workspaceBoard").value<QQuickItem *>();
        QVERIFY(board);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY(!board->property("editing").toBool());
        bridge->setRoute("home", "home-route");
        window->hide();
        const QVariantMap toggle{{"entity_id", "switch.desk"}, {"name", "Desk"}, {"domain", "switch"}};
        QVERIFY(module.addEntityWidget("home", toggle));
        QVERIFY(!window->isVisible());
        QVERIFY(!board->property("editing").toBool());
        window->show();
        QVERIFY(module.flush());
        auto *backend = qobject_cast<DesktopBackend *>(qmlEngine(window)->rootContext()
                            ->contextProperty("backendManager").value<QObject *>());
        QVERIFY(backend);
        QVERIFY(backend->loadProfile("default").value("widgets").toList().isEmpty());
        const auto cards = backend->loadProfile("Kitchen").value("widgets").toList();
        QCOMPARE(cards.size(), 2);
        QVERIFY(cards.last().toMap().value("h").toInt() < cards.first().toMap().value("h").toInt());
        const auto card = cards.first().toMap();
        QCOMPARE(card.value("kind").toString(), "HaEntity");
        QCOMPARE(card.value("title").toString(), "LED Helper");
        QVERIFY(card.value("settings").toMap().value("followEntityName").toBool());
        const auto display = card.value("settings").toMap().value("display").toMap();
        QCOMPARE(display.value("installationId").toString(), "away");
        QCOMPARE(display.value("entityId").toString(), "light.led_helper");
        QCOMPARE(display.value("registryId").toString(), "registered-light");
        QCOMPARE(display.value("icon").toString(), "mdi:lightbulb");
        const auto other = cards.last().toMap();
        QCOMPARE(other.value("settings").toMap().value("display").toMap().value("installationId").toString(), "home");
        const auto bounds = [](const QVariantMap &item) {
            return QRectF(item.value("posX").toReal(), item.value("posY").toReal(),
                          item.value("w").toReal(), item.value("h").toReal());
        };
        QVERIFY(!bounds(card).intersects(bounds(other)));

        const auto lastSubscription = [&]() -> QJsonObject {
            for (auto it = requests.crbegin(); it != requests.crend(); ++it) {
                const auto frame = it->at(2).toJsonObject();
                if (it->at(0).toString() == "away" && frame.value("op") == "subscribe") return frame;
            }
            return {};
        };
        QTRY_COMPARE(lastSubscription().value("bindings").toArray().size(), 2);
        module.shutdown();
        QTRY_COMPARE(lastSubscription().value("bindings").toArray().size(), 1);
        QCOMPARE(lastSubscription().value("bindings").toArray().first().toObject().value("entity_id").toString(),
                 "sensor.browser");
        bridge->receiveMessage("away", "away-route", {{"type", "desktop_result"}, {"ok", true},
            {"id", lastSubscription().value("id").toString()},
            {"rows", QVariantList{QVariantMap{{"entity_id", "sensor.browser"}, {"state", "42"}}}}});
        QCOMPARE(bridge->state("away", browserEntity).value("state").toString(), "42");
        bridge->unwatch(browserWatch.value("handle").toString());
        QTRY_VERIFY(lastSubscription().value("bindings").toArray().isEmpty());
    }

    void canvasCloseKeepsWhatAliveAndPreservesProfiles() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        QSignalSpy quitting(qApp, &QCoreApplication::aboutToQuit);
        QVERIFY2(module.open(true), qPrintable(module.lastError()));
        auto *window = module.window();
        QVERIFY(window);
        QCOMPARE(window->title(), QString("WHAT Desktop"));
        QTRY_VERIFY(window->findChild<QObject *>("desktopStartupTitle"));
        auto *title = window->findChild<QObject *>("desktopStartupTitle");
        QCOMPARE(title->property("font").value<QFont>().family(), QString("Segoe UI"));
        QVERIFY(window->findChild<QObject *>("desktopStartupLogo"));
        if (qEnvironmentVariableIsSet("WHAT_DESKTOP_PREVIEW")) {
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(qEnvironmentVariable("WHAT_DESKTOP_PREVIEW") + ".startup.png"));
        }
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QQuickItem *>();
        QVERIFY(board);
        QTRY_VERIFY(board->property("_loadedAfterSplash").toBool());
        auto *engine = qmlEngine(window);
        auto *backend = qobject_cast<DesktopBackend *>(engine->rootContext()->contextProperty("backendManager").value<QObject *>());
        QVERIFY(backend);
        QVERIFY(backend->saveSetting("ui.accent", "#aabbcc"));
        auto boardScript = engine->newQObject(board);
        boardScript.property("addWidget").callWithInstance(boardScript, {"Performance", 300, 260});
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        // Content timers must stop when the native desktop window is minimised.
        QObject *performance = nullptr;
        const auto findPerformance = [&](const auto &self, QQuickItem *item) -> QObject * {
            if (item->objectName() == "hudPerformanceWidget") return item;
            for (auto *child : item->childItems())
                if (auto *found = self(self, child)) return found;
            return nullptr;
        };
        QTRY_VERIFY(performance = findPerformance(findPerformance, window->contentItem()));
        QTRY_VERIFY(performance->property("sampling").toBool());
        module.minimise();
        QTRY_VERIFY(!performance->property("sampling").toBool());
        QVERIFY(module.open(true));
        QTRY_VERIFY(performance->property("sampling").toBool());
        if (qEnvironmentVariableIsSet("WHAT_DESKTOP_PREVIEW")) {
            QTest::qWait(400);
            QVERIFY(window->grabWindow().save(qEnvironmentVariable("WHAT_DESKTOP_PREVIEW")));
        }
        QVERIFY(module.flush());
        auto *sameWindow = module.window();
        QVERIFY(module.open(false));
        QCOMPARE(module.window(), sameWindow);
        auto *closeButton = sameWindow->findChild<QQuickItem *>("sidebarCloseDesktopButton");
        QVERIFY(closeButton && closeButton->isVisible() && closeButton->isEnabled());
        QTest::mouseClick(sameWindow, Qt::LeftButton, Qt::NoModifier,
                          closeButton->mapToScene(closeButton->boundingRect().center()).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(!module.running(), 8000);
        QCOMPARE(quitting.size(), 0);
        QVERIFY(module.enabled());
        QVERIFY(QFile::exists(dir.filePath("desktop/global.yaml")));
        QVERIFY2(module.open(true), qPrintable(module.lastError()));
        QTRY_VERIFY_WITH_TIMEOUT(!module.window()->property("introRunning").toBool(), 8000);
        engine = qmlEngine(module.window());
        backend = qobject_cast<DesktopBackend *>(engine->rootContext()->contextProperty("backendManager").value<QObject *>());
        QCOMPARE(backend->loadSetting("ui.accent").toString(), QString("#aabbcc"));
        board = module.window()->property("workspaceBoard").value<QQuickItem *>();
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        module.setEnabled(false);
        QVERIFY(!module.running());
        QVERIFY(!module.enabled());
        QVERIFY(QFile::exists(dir.filePath("desktop/global.yaml")));
        QCOMPARE(quitting.size(), 0);
    }

    void applicationExitWaitsForDesktopSaveAndAllowsRetry() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QQuickItem *>();
        QVERIFY(board);
        auto js = qmlEngine(window)->newQObject(board);
        const auto path = dir.filePath("desktop/profiles/default.yaml");
        // A directory blocks atomic replacement even when tests run as administrator.
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        const auto id = js.property("addWidget").callWithInstance(js, {"Performance"}).toString();
        QVERIFY(!id.isEmpty());
        QVERIFY(!module.prepareForExit());
        QCOMPARE(module.window(), window);
        QVERIFY(window->property("exitBlocked").toBool());
        QVERIFY(!window->property("saveError").toString().isEmpty());
        QVERIFY(!window->property("quitting").toBool());
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(module.prepareForExit());
        module.shutdown();
        DesktopBackend reopened(nullptr, module.profileDirectory());
        const auto widgets = reopened.loadProfile("default").value("widgets").toList();
        QCOMPARE(widgets.size(), 1);
        QCOMPARE(widgets.first().toMap().value("idKey").toString(), id);
    }

    void failedProfileDirectoryReportsIssue() {
        QTemporaryDir dir;
        QFile obstruction(dir.filePath("desktop"));
        QVERIFY(obstruction.open(QIODevice::WriteOnly));
        obstruction.write("preserve me");
        obstruction.close();
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        QVERIFY(!module.open());
        QVERIFY(!module.lastError().isEmpty());
        QVERIFY(!module.running());
        QVERIFY(obstruction.open(QIODevice::ReadOnly));
        QCOMPARE(obstruction.readAll(), QByteArray("preserve me"));
    }

    void monitorSelectionMovesTheOpenCanvasAndSurvivesRestart() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        auto *primary = QGuiApplication::primaryScreen();
        QVERIFY(primary);
        QCOMPARE(module.monitor(), QString());
        QCOMPARE(module.monitors().size(), QGuiApplication::screens().size() + 1);
        module.setEnabled(true);
        auto *canvas = module.window();
        QVERIFY(canvas);
        QCOMPARE(canvas->screen(), primary);
        QCOMPARE(canvas->geometry(), primary->availableGeometry());

        QString selected;
        for (int i = 0; i < QGuiApplication::screens().size(); ++i) {
            auto *screen = QGuiApplication::screens().at(i);
            selected = module.monitors().at(i + 1).toMap().value("id").toString();
            QVERIFY(!selected.isEmpty());
            module.setMonitor(selected);
            QCOMPARE(module.window(), canvas);
            QTRY_COMPARE(canvas->screen(), screen);
            QTRY_COMPARE(canvas->geometry(), screen->availableGeometry());
        }
        auto *last = canvas->screen();
        QVERIFY(module.open(true));
        QTRY_COMPARE(canvas->screen(), last);
        QVERIFY(last->availableGeometry().contains(canvas->geometry()));
        module.setMonitor("nonexistent");
        QCOMPARE(module.monitor(), selected);
        module.shutdown();
        {
            WhatDesktop restored(settings, dir.path(), true);
            QCOMPARE(restored.monitor(), selected);
            QVERIFY(restored.open());
            QTRY_COMPARE(restored.window()->screen(), last);
            restored.setMonitor({});
            QTRY_COMPARE(restored.window()->screen(), primary);
        }
        settings.setValue("modules/desktop/monitor", "previously-connected");
        settings.setValue("modules/desktop/monitor_name", "Side display");
        WhatDesktop disconnected(settings, dir.path(), true);
        QVERIFY(disconnected.open());
        QCOMPARE(disconnected.window()->screen(), primary);
        QCOMPARE(disconnected.monitor(), QString("previously-connected"));
        QCOMPARE(disconnected.monitors().last().toMap().value("label").toString(), QString("Side display (disconnected)"));
    }

    void selectedMonitorReturnsAfterHotplug() {
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Monitor hotplug uses virtual displays on Qt's offscreen platform");
        auto *platform = QGuiApplication::platformNativeInterface();
        const auto getConfig = reinterpret_cast<QJsonObject (*)(QPlatformNativeInterface *)>(
            platform->nativeResourceForIntegration("configuration"));
        const auto setConfig = reinterpret_cast<void (*)(const QJsonObject &, QPlatformNativeInterface *)>(
            platform->nativeResourceForIntegration("setConfiguration"));
        QVERIFY(getConfig && setConfig);
        const auto original = getConfig(platform);
        const auto restore = qScopeGuard([&] { setConfig(original, platform); });
        auto extended = original;
        auto screens = original["screens"].toArray();
        screens.append(QJsonObject{{"name", "Left monitor"}, {"x", -1920}, {"y", -180}, {"width", 1920},
                                   {"height", 1080}, {"logicalDpi", 144}, {"logicalBaseDpi", 96}});
        extended["screens"] = screens;
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        auto *primary = QGuiApplication::primaryScreen();
        module.setEnabled(true);
        auto *canvas = module.window();
        QVERIFY(canvas);
        setConfig(extended, platform);
        const auto selected = module.monitors().last().toMap().value("id").toString();
        module.setMonitor(selected);
        QTRY_COMPARE(canvas->screen()->name(), QString("Left monitor"));
        QCOMPARE(canvas->geometry(), canvas->screen()->availableGeometry());
        QVERIFY(canvas->x() < 0);
        QVERIFY(canvas->screen()->devicePixelRatio() > 1);
        setConfig(original, platform);
        QTRY_COMPARE(canvas->screen(), primary);
        QTRY_COMPARE(canvas->geometry(), primary->availableGeometry());
        QVERIFY(canvas->isVisible());
        QCOMPARE(module.monitor(), selected);
        QCOMPARE(module.monitors().last().toMap().value("label").toString(), QString("Left monitor (disconnected)"));
        setConfig(extended, platform);
        QTRY_COMPARE(canvas->screen()->name(), QString("Left monitor"));
        QCOMPARE(canvas->geometry(), canvas->screen()->availableGeometry());
        QVERIFY(canvas->isVisible());
        QCOMPARE(module.window(), canvas);
    }

    void desktopShortcutSettings() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        {
            WhatDesktop module(settings, dir.path(), true);
            QCOMPARE(module.hotkey(), "Ctrl+Alt+D");
            for (const auto &invalid : {"D", "Shift+Q", "Ctrl+A, Ctrl+B", "Ctrl+Escape", "Meta+F25"}) {
                QVERIFY(!module.setHotkey(invalid));
                QVERIFY(!module.hotkeyError().isEmpty());
                QCOMPARE(module.hotkey(), "Ctrl+Alt+D");
            }
            QVERIFY(module.setHotkey("  Alt+Ctrl+j  "));
            QCOMPARE(module.hotkey(), "Ctrl+Alt+J");
            QVERIFY(module.hotkeyError().isEmpty());
            QVERIFY(!module.running());
        }
        WhatDesktop restored(settings, dir.path(), true);
        QCOMPARE(restored.hotkey(), "Ctrl+Alt+J");
        QVERIFY(restored.setHotkey("  "));
        QVERIFY(restored.hotkey().isEmpty());
        QCOMPARE(settings.value("modules/desktop/hotkey", "missing").toString(), QString(""));
    }

    void nativeDesktopFocusAndTaskbar() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QWindow main;
        main.show();
        QQuickWindow window;
        DesktopWindowPlacement placement;
        placement.setMainWindow(&window);
        placement.stickyFullscreen(false);
        QTRY_VERIFY(window.isVisible());
        const auto hwnd = reinterpret_cast<HWND>(window.winId());
        const auto other = reinterpret_cast<HWND>(main.winId());
        QVERIFY(!placement.raised());
        QTRY_VERIFY(stackedAbove(other, hwnd));
        // Focus and a synchronous z-order request from widget interaction
        // must not promote the pinned canvas, even for one frame.
        window.requestActivate();
        QTRY_COMPARE(GetFocus(), hwnd);
        window.raise();
        QVERIFY(stackedAbove(other, hwnd));
        QCoreApplication::processEvents();
        QVERIFY(stackedAbove(other, hwnd));
        QCOMPARE(window.geometry(), window.screen()->availableGeometry());
        const auto checkFocus = [&] {
            const auto canvas = reinterpret_cast<HWND>(window.winId());
            const auto style = GetWindowLongPtrW(canvas, GWL_EXSTYLE);
            QVERIFY(style & WS_EX_TOOLWINDOW);
            QVERIFY(!(style & (WS_EX_APPWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST)));
            QVERIFY(!GetParent(canvas));
            main.requestActivate();
            QTRY_COMPARE(GetFocus(), reinterpret_cast<HWND>(main.winId()));
            placement.bringToFront();
            QTRY_COMPARE(GetFocus(), canvas);
            // Both test windows share a thread. Check their actual stacking
            // order even on a test desktop that does not own system foreground.
            QTRY_VERIFY(stackedAbove(canvas, other));
        };
        checkFocus();
        QVERIFY(placement.raised());
        // A dialog owned by the canvas isn't a switch to another app.
        QWindow dialog;
        dialog.setTransientParent(&window);
        dialog.show();
        dialog.requestActivate();
        QTRY_COMPARE(GetFocus(), reinterpret_cast<HWND>(dialog.winId()));
        QCoreApplication::processEvents();
        QVERIFY(placement.raised());
        QVERIFY(stackedAbove(hwnd, other));
        dialog.hide();
        placement.bringToFront();
        placement.dismiss();
        QTRY_COMPARE(GetFocus(), other);
        QTRY_VERIFY(stackedAbove(other, hwnd));
        QVERIFY(!placement.raised());
        checkFocus();
        QWindow third;
        third.show();
        third.requestActivate();
        const auto thirdHandle = reinterpret_cast<HWND>(third.winId());
        QTRY_COMPARE(GetFocus(), thirdHandle);
        // Activation is synchronous here, placement runs on the queued notification.
        QTRY_VERIFY(stackedAbove(other, hwnd));
        QVERIFY(!placement.raised());
        QVERIFY(stackedAbove(thirdHandle, hwnd));
        QCOMPARE(GetFocus(), thirdHandle);
        third.hide();
        placement.minimize();
        QTRY_COMPARE(window.visibility(), QWindow::Minimized);
        placement.bringToFront();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        QTRY_COMPARE(GetFocus(), hwnd);
        QCOMPARE(window.geometry(), window.screen()->availableGeometry());
        placement.showNormal();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        QVERIFY(!placement.raised());
        QVERIFY(!(window.flags() & Qt::FramelessWindowHint));
        checkFocus();
        placement.stickyFullscreen();
        QVERIFY(window.flags() & Qt::FramelessWindowHint);
        checkFocus();

        if (qEnvironmentVariableIsSet("WHAT_TEST_DESKTOP")) {
            placement.dismiss();
            main.requestActivate();
            QTRY_COMPARE(GetFocus(), other);
            QWindow guard;
            guard.setFlag(Qt::WindowDoesNotAcceptFocus);
            guard.show();
            const auto anchor = reinterpret_cast<HWND>(guard.winId());
            const auto canvas = reinterpret_cast<HWND>(window.winId());
            QTRY_VERIFY(stackedAbove(anchor, other) && stackedAbove(other, canvas));
            QCOMPARE(GetFocus(), other);

            constexpr UINT flags = SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE;
            for (const bool fromPinned : {false, true}) {
                // The pinned grid can already hold focus when the shortcut arrives.
                if (fromPinned) {
                    window.requestActivate();
                    QTRY_COMPARE(GetFocus(), canvas);
                    QVERIFY(stackedAbove(other, canvas));
                }
                QVERIFY(SetWindowPos(anchor, HWND_TOP, 0, 0, 0, 0, flags));
                QVERIFY(stackedAbove(anchor, other));
                QVERIFY(SetWindowSubclass(canvas, limitCanvasRaise, 1, reinterpret_cast<DWORD_PTR>(anchor)));
                const auto remove = qScopeGuard([&] { RemoveWindowSubclass(canvas, limitCanvasRaise, 1); });
                placement.bringToFront();
                QTRY_COMPARE(GetFocus(), canvas);
                QTRY_VERIFY(stackedAbove(canvas, other));
                QVERIFY(stackedAbove(anchor, canvas));
                QVERIFY(!(GetWindowLongPtrW(canvas, GWL_EXSTYLE) & WS_EX_TOPMOST));
                placement.dismiss();
                QCoreApplication::processEvents();
                QTRY_COMPARE(GetFocus(), other);
                QTRY_VERIFY(stackedAbove(other, canvas));
                QVERIFY(!placement.raised());
                QVERIFY(!(GetWindowLongPtrW(canvas, GWL_EXSTYLE) & WS_EX_TOPMOST));
            }

            // Deny both global and relative promotion. The ordinary app
            // must regain focus without the canvas ever becoming topmost.
            QVERIFY(SetWindowPos(anchor, HWND_TOPMOST, 0, 0, 0, 0, flags));
            QVERIFY(SetWindowPos(other, HWND_TOP, 0, 0, 0, 0, flags));
            QVERIFY(SetWindowSubclass(canvas, limitCanvasRaise, 1, 0));
            const auto remove = qScopeGuard([&] { RemoveWindowSubclass(canvas, limitCanvasRaise, 1); });
            placement.bringToFront();
            QCoreApplication::processEvents();
            QCOMPARE(GetFocus(), other);
            QVERIFY(stackedAbove(other, canvas));
            QVERIFY(!placement.raised());
            QVERIFY(!(GetWindowLongPtrW(canvas, GWL_EXSTYLE) & WS_EX_TOPMOST));
        }

        if (qEnvironmentVariableIsSet("WHAT_TEST_DESKTOP") && !GetForegroundWindow()) {
            // The private desktop has no system foreground. Reproduce a
            // second GUI thread sharing the active window and key focus.
            placement.dismiss();
            QSemaphore ready;
            HWND peer = nullptr;
            std::thread app([&] {
                peer = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Private focus fixture",
                                       WS_OVERLAPPEDWINDOW, 20, 20, 420, 280, nullptr, nullptr,
                                       GetModuleHandleW(nullptr), nullptr);
                if (peer) ShowWindow(peer, SW_SHOWNOACTIVATE);
                ready.release();
                if (!peer) return;
                MSG message{};
                while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
                DestroyWindow(peer);
            });
            ready.acquire();
            const DWORD thread = peer ? GetWindowThreadProcessId(peer, nullptr) : 0;
            const auto close = qScopeGuard([&] {
                if (thread) PostThreadMessageW(thread, WM_QUIT, 0, 0);
                app.join();
            });
            QVERIFY(thread && AttachThreadInput(GetCurrentThreadId(), thread, TRUE));
            const auto separate = qScopeGuard([&] { AttachThreadInput(GetCurrentThreadId(), thread, FALSE); });
            SetActiveWindow(peer);
            QTRY_COMPARE(GetFocus(), peer);
            placement.bringToFront();
            const auto canvas = reinterpret_cast<HWND>(window.winId());
            QTRY_COMPARE(GetFocus(), canvas);
            QTRY_VERIFY(stackedAbove(canvas, peer));
            placement.dismiss();
            QTRY_COMPARE(GetFocus(), peer);
            QTRY_VERIFY(stackedAbove(peer, canvas));
            QVERIFY(!placement.raised());
        }

        // The private desktop has no Explorer. Exercise its placement branch
        // with a local shell stand-in, without sending Win+D to the user's PC.
        if (qEnvironmentVariableIsSet("WHAT_TEST_DESKTOP")) {
            placement.dismiss();
            QWindow shell;
            shell.show();
            const auto wallpaper = reinterpret_cast<HWND>(shell.winId());
            WNDCLASSW viewClass{};
            viewClass.lpfnWndProc = DefWindowProcW;
            viewClass.hInstance = GetModuleHandleW(nullptr);
            viewClass.lpszClassName = L"SHELLDLL_DefView";
            const auto atom = RegisterClassW(&viewClass);
            QVERIFY(atom);
            const auto unregister = qScopeGuard([&] { UnregisterClassW(MAKEINTATOM(atom), viewClass.hInstance); });
            const auto child = CreateWindowExW(0, MAKEINTATOM(atom), L"", WS_CHILD, 0, 0, 1, 1, wallpaper,
                                               nullptr, viewClass.hInstance, nullptr);
            QVERIFY(child);
            const auto destroy = qScopeGuard([&] { DestroyWindow(child); });
            shell.lower();
            main.requestActivate();
            QTRY_COMPARE(GetFocus(), other);
            placement.stickyFullscreen(false);
            QTRY_VERIFY(stackedAbove(other, hwnd) && stackedAbove(hwnd, wallpaper));
            shell.raise();
            shell.requestActivate();
            QTRY_COMPARE(GetFocus(), wallpaper);
            QTRY_VERIFY(stackedAbove(hwnd, wallpaper));
            QCOMPARE(GetFocus(), wallpaper);
            shell.lower();
            main.requestActivate();
            QTRY_COMPARE(GetFocus(), other);
            QTRY_VERIFY(stackedAbove(other, hwnd) && stackedAbove(hwnd, wallpaper));
            window.requestActivate();
            QTRY_COMPARE(GetFocus(), hwnd);
            window.raise();
            QVERIFY(stackedAbove(other, hwnd) && stackedAbove(hwnd, wallpaper));
        }
#else
        QSKIP("Windows desktop placement");
#endif
    }

    void nativeDesktopOpenStaysPinned() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QTest::failOnWarning(QRegularExpression("WhatDesktopLogo\\.qml.*TypeError"));
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        settings.setValue("modules/desktop/hotkey", "");
        WhatDesktop module(settings, dir.path(), false);
        QWindow rear, front;
        rear.show();
        front.show();
        front.requestActivate();
        const auto backApp = reinterpret_cast<HWND>(rear.winId());
        const auto activeApp = reinterpret_cast<HWND>(front.winId());
        QTRY_COMPARE(GetFocus(), activeApp);
        QVERIFY(module.open());
        auto *window = module.window();
        QVERIFY(window);
        const auto canvas = reinterpret_cast<HWND>(window->winId());
        const auto checkPinned = [&](const char *stage) {
            QCOMPARE(module.window(), window);
            QCOMPARE(window->visibility(), QWindow::Windowed);
            QVERIFY(window->flags() & Qt::FramelessWindowHint);
            QVERIFY(stackedAbove(activeApp, canvas));
            QVERIFY(stackedAbove(backApp, canvas));
            QVERIFY2(GetFocus() == activeApp, qPrintable(QString("%1 focused %2").arg(stage,
                GetFocus() == canvas ? "Desktop" : GetFocus() == backApp ? "background app" : "another window")));
        };
        checkPinned("first open");
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        checkPinned("after intro");
        QVERIFY(module.open(false));
        checkPinned("re-open");
        module.minimise();
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        QTRY_COMPARE(GetFocus(), activeApp);
        QVERIFY(module.open());
        checkPinned("restore");
        module.performIconAction("toggle");
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        QTRY_COMPARE(GetFocus(), activeApp);
        module.performIconAction("toggle");
        checkPinned("toggle");
        module.performIconAction("front");
        QTRY_COMPARE(GetFocus(), canvas);
        QVERIFY(stackedAbove(canvas, activeApp));
        QVERIFY(module.open());
        checkPinned("dismiss overlay");
        // A stale Qt frame can report the expected geometry even when the
        // HWND has lost its title bar or its usable client area has shrunk.
        QRect saved;
        for (int cycle = 0; cycle < 3; ++cycle) {
            QVERIFY(module.open(true));
            QTRY_COMPARE(GetFocus(), canvas);
            QVERIFY(!(window->flags() & Qt::FramelessWindowHint));
            if (cycle == 0) saved = window->geometry();
            QCOMPARE(window->geometry(), saved);
            RECT client{}, outer{};
            QVERIFY(GetClientRect(canvas, &client));
            QVERIFY(GetWindowRect(canvas, &outer));
            QVERIFY(outer.bottom - outer.top > client.bottom);
            const auto pixels = saved.size() * window->devicePixelRatio();
            QVERIFY2(qAbs(client.right - pixels.width()) <= 1 && qAbs(client.bottom - pixels.height()) <= 1,
                     qPrintable(QString("Expected a %1 x %2 client, got %3 x %4 on restore %5")
                         .arg(pixels.width()).arg(pixels.height()).arg(client.right).arg(client.bottom).arg(cycle + 1)));
            front.requestActivate();
            QTRY_COMPARE(GetFocus(), activeApp);
            QVERIFY(module.open(false));
            checkPinned("return to pinned mode");
        }
        // Closing or pinning from another window state must preserve a
        // resize made since the last save, even on a small work area.
        for (const auto state : {QWindow::Maximized, QWindow::Minimized}) {
            QVERIFY(module.open(true));
            window = module.window();
            QVERIFY(window);
            const auto normal = window->geometry();
            const auto size = (normal.size() - QSize(83, 41)).expandedTo(window->minimumSize());
            const QRect resized(normal.topLeft(), size);
            window->setGeometry(resized);
            QTRY_COMPARE(window->geometry(), resized);
            window->setVisibility(state);
            QTRY_COMPARE(window->visibility(), state);
            if (state == QWindow::Maximized)
                module.shutdown();
            else
                QVERIFY(module.open(false));
            QVERIFY(module.open(true));
            QVERIFY(module.window());
            QTRY_COMPARE(module.window()->geometry(), resized);
        }
#else
        QSKIP("Windows desktop placement");
#endif
    }

    void nativeDesktopShortcut() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QTest::failOnWarning(QRegularExpression("WhatDesktopLogo\\.qml.*TypeError"));
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        settings.setValue("modules/desktop/enabled", true);
        // Windows shares global shortcuts across private desktops. Reserve
        // one trio per concurrent run using its deliberately occupied key.
        constexpr UINT modifiers = MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT;
        int first = 13;
        while (first <= 22 && !RegisterHotKey(nullptr, 0x5752, modifiers, VK_F1 + first - 1))
            first += 3;
        QVERIFY(first <= 22);
        const auto release = qScopeGuard([] { UnregisterHotKey(nullptr, 0x5752); });
        const auto shortcut = [first](int n) { return QString("Ctrl+Alt+Shift+F%1").arg(first + n); };
        settings.setValue("modules/desktop/hotkey", shortcut(1));
        WhatDesktop module(settings, dir.path(), false);
        QVERIFY2(module.hotkeyError().isEmpty(), qPrintable(module.hotkeyError()));
        QVERIFY(!module.setHotkey(shortcut(0)));
        QVERIFY(!module.hotkeyError().isEmpty());
        QCOMPARE(module.hotkey(), shortcut(1));
        QWindow main;
        main.show();
        main.requestActivate();
        const auto other = reinterpret_cast<HWND>(main.winId());
        QTRY_COMPARE(GetFocus(), other);
        QVERIFY(!module.running());
        const auto fire = [](int id) { return PostThreadMessage(GetCurrentThreadId(), WM_HOTKEY, id, 0); };
        QVERIFY(fire(GlobalHotkey::desktop));
        QTRY_VERIFY(module.running());
        auto *window = module.window();
        const auto canvas = reinterpret_cast<HWND>(window->winId());
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        QTRY_COMPARE(GetFocus(), canvas);
        QVERIFY(stackedAbove(canvas, other));
        QVERIFY(fire(GlobalHotkey::desktop));
        QTRY_COMPARE(GetFocus(), other);
        QTRY_VERIFY(stackedAbove(other, canvas));
        QVERIFY(module.setHotkey(shortcut(2)));
        QVERIFY(module.hotkeyError().isEmpty());
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QTRY_COMPARE(GetFocus(), canvas);
        QCOMPARE(module.window(), window);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(GetFocus(), other);
        QVERIFY(stackedAbove(other, canvas));
        QVERIFY(window->isVisible());
        module.minimise();
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        QTRY_COMPARE(GetFocus(), other);
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QTRY_COMPARE(GetFocus(), canvas);
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QTRY_COMPARE(GetFocus(), other);
        QVERIFY(module.open(true));
        QTRY_COMPARE(GetFocus(), canvas);
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        QVERIFY(!(window->flags() & Qt::FramelessWindowHint));
        module.setEnabled(false);
        QVERIFY(!module.running());
        QVERIFY(RegisterHotKey(nullptr, 0x5753, modifiers, VK_F1 + first + 1));
        UnregisterHotKey(nullptr, 0x5753);
        QVERIFY(fire(GlobalHotkey::desktopAlternate));
        QCoreApplication::processEvents();
        QVERIFY(!module.running());
#else
        QSKIP("Windows global shortcut");
#endif
    }
};
QTEST_MAIN(DesktopModuleTests)
#include "desktop_module_tests.moc"
