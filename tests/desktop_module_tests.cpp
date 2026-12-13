#include "modules/desktop/WhatDesktop.h"
#include "modules/desktop/DesktopBackend.h"
#include "modules/desktop/DesktopArchive.h"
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
            if (item->metaObject()->indexOfProperty("fpsRendered") >= 0) return item;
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

    void nativeDesktopFocusAndTaskbar() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QWindow main;
        main.show();
        QQuickWindow window;
        DesktopWindowPlacement placement;
        placement.setMainWindow(&window);
        placement.stickyFullscreen();
        QTRY_VERIFY(window.isVisible());
        const auto hwnd = reinterpret_cast<HWND>(window.winId());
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
            auto below = GetWindow(canvas, GW_HWNDNEXT);
            while (below && below != reinterpret_cast<HWND>(main.winId()))
                below = GetWindow(below, GW_HWNDNEXT);
            QCOMPARE(below, reinterpret_cast<HWND>(main.winId()));
        };
        checkFocus();
        placement.minimize();
        QTRY_COMPARE(window.visibility(), QWindow::Minimized);
        placement.bringToFront();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        QTRY_COMPARE(GetFocus(), hwnd);
        QCOMPARE(window.geometry(), window.screen()->availableGeometry());
        placement.showNormal();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        QVERIFY(!(window.flags() & Qt::FramelessWindowHint));
        checkFocus();
        placement.stickyFullscreen();
        QVERIFY(window.flags() & Qt::FramelessWindowHint);
        checkFocus();
#else
        QSKIP("Windows desktop placement");
#endif
    }
};
QTEST_MAIN(DesktopModuleTests)
#include "desktop_module_tests.moc"
