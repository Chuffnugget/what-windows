    void wizardCompactLabelsAndFocus() {
        QQmlApplicationEngine engine;
        engine.loadData(R"QML(
            import QtQuick
            import "qrc:/qml/pages"
            import "qrc:/qml/controls"
            Window {
                id: fixture
                width: 480; height: 420; visible: true
                property string shared: ""
                QtObject {
                    id: fake
                    property var info: ({obsEnabled:true})
                    property bool wizardReading: false
                    property var wizardSuggestions: ({obs:[
                        {id:"obs_stream_active", label:"Active", group:"Streaming", scope:1, available:true},
                        {id:"obs_record_active", label:"Active", group:"Recording", scope:3, available:true}
                    ]})
                    signal sensorsChanged()
                    function refreshWizardSuggestions() {}
                    function shareWizardSuggestions(ids, enabled) { fixture.shared = enabled ? ids.join() : "off" }
                }
                WizardSensors { width: parent.width; controller: fake; features: ["obs"] }
                ActionButton {
                    objectName: "primaryAction"
                    anchors.bottom: parent.bottom
                    text: "Next"; primary: true
                }
            }
        )QML", QUrl("qrc:/qml/compact-suggestions-test.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        const auto item = [window](const QString &name) { return visualItem(window->contentItem(), name); };
        auto *stream = item("wizardShareSensor_obs_stream_active");
        auto *record = item("wizardShareSensor_obs_record_active");
        auto *primary = item("primaryAction");
        QVERIFY(stream && record && primary);
        QTRY_VERIFY(stream->property("text").toString().contains("Streaming"));
        QVERIFY(record->property("text").toString().contains("Recording"));
        for (auto *reading : {stream, record}) {
            reading->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(window, Qt::Key_Space);
            QCOMPARE(window->property("shared").toString(),
                     reading == stream ? QString("obs_stream_active") : QString("obs_record_active"));
        }
        primary->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(primary->property("visualFocus").toBool());
        auto *background = primary->property("background").value<QQuickItem *>();
        QVERIFY(background);
        const auto stroke = QQmlProperty::read(background, "border.color").value<QColor>();
        QVERIFY(stroke.isValid() && stroke.alpha() && stroke != background->property("color").value<QColor>());
        QTest::keyClick(window, Qt::Key_Backtab);
        QVERIFY(!primary->property("visualFocus").toBool());
        window->setWidth(700);
        QTRY_COMPARE(stream->property("text").toString(), QString("Active"));
        const auto name = [](QQuickItem *control) {
            return QQmlProperty::read(control, "Accessible.name", QQmlEngine::contextForObject(control)).toString();
        };
        QVERIFY(name(stream).contains("Streaming"));
        QVERIFY(name(record).contains("Recording"));
    }

    void settingsLocalDeliverySearch() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        UpdateManager updater(dir.path(), true);
        const auto oldPort = local.configuredPort();
        const auto oldPreset = local.info().value("publishingPreset");
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&local)}, {"updater", QVariant::fromValue(&updater)}});
        engine.loadData(R"QML(
            import QtQuick
            import "qrc:/qml/pages"
            Window {
                id: fixture
                required property var controller
                required property var updater
                width: 500; height: 540; visible: true
                SettingsPage {
                    anchors.fill: parent
                    controller: fixture.controller
                    updater: fixture.updater
                    backdropSource: fixture.contentItem
                }
            }
        )QML", QUrl("qrc:/qml/settings-search-test.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        const auto item = [window](const QString &name) { return visualItem(window->contentItem(), name); };
        auto *search = item("settingsSearch");
        auto *parent = item("Home Assistant InstallationsSectionToggle");
        auto *delivery = item("Local Pairing and DeliverySectionToggle");
        auto *test = item("settingsLanTest");
        auto *port = item("portInput");
        auto *heartbeat = item("heartbeatInput");
        QVERIFY(search && parent && delivery && test && port && heartbeat && item("settingsNoResults"));
        for (const auto *query : {"websocket", "test LAN", "listening port", "connection heartbeat"}) {
            search->setProperty("text", QString(query));
            QTRY_VERIFY(parent->isVisible());
            QVERIFY(!item("settingsNoResults")->isVisible());
            if (!parent->parentItem()->property("expanded").toBool())
                QVERIFY(QMetaObject::invokeMethod(parent, "clicked"));
            QTRY_VERIFY(delivery->isVisible());
            if (!delivery->parentItem()->property("expanded").toBool())
                QVERIFY(QMetaObject::invokeMethod(delivery, "clicked"));
            QTRY_VERIFY(test->isVisible());
        }
        QTRY_VERIFY(heartbeat->mapToItem(port, QPointF()).y() >= port->height());
        window->setWidth(800);
        QTRY_VERIFY(qAbs(heartbeat->mapToItem(port, QPointF()).y()) < 1);
        QVERIFY(heartbeat->mapToItem(port, QPointF()).x() >= port->width());
        window->setWidth(500);
        QTRY_VERIFY(heartbeat->mapToItem(port, QPointF()).y() >= port->height());

        search->setProperty("text", "normal interval");
        auto *updates = item("Sensor UpdatesSectionToggle");
        auto *preset = item("publishingPreset");
        auto *normal = item("publishingNormalMs");
        auto *fast = item("publishingHighMs");
        QVERIFY(updates && preset && normal && fast);
        QTRY_VERIFY(updates->isVisible());
        if (!updates->parentItem()->property("expanded").toBool())
            QVERIFY(QMetaObject::invokeMethod(updates, "clicked"));
        QTRY_VERIFY(preset->isVisible());
        window->setWidth(420);
        preset->setProperty("currentIndex", 3); // Custom draft, never applied.
        QTRY_VERIFY(normal->isVisible() && fast->isVisible());
        QTRY_VERIFY(fast->mapToItem(normal, QPointF()).y() >= normal->height());
        window->setWidth(800);
        QTRY_VERIFY(qAbs(fast->mapToItem(normal, QPointF()).y()) < 1);
        QVERIFY(fast->mapToItem(normal, QPointF()).x() >= normal->width());
        window->setWidth(420);
        QTRY_VERIFY(fast->mapToItem(normal, QPointF()).y() >= normal->height());
        QCOMPARE(local.info().value("publishingPreset"), oldPreset);
        QCOMPARE(local.configuredPort(), oldPort);
    }

    static QQuickWindow *taskbarUxFixture(QQmlApplicationEngine &engine, SensorTrayManager &manager) {
        engine.setInitialProperties({{"tray", QVariant::fromValue(&manager)}});
        engine.loadData(R"QML(
            import QtQuick
            import "qrc:/qml/pages"
            import "qrc:/qml/controls"
            Window {
                id: fixture
                required property var tray
                property bool animate: true
                Binding { target: Theme; property: "animationsEnabled"; value: fixture.animate }
                width: 780; height: 580; visible: true
                Rectangle {
                    id: surface
                    anchors.fill: parent
                    TaskbarPage {
                        anchors.fill: parent
                        manager: fixture.tray
                        colourPalette: null
                        backdropSource: surface
                    }
                }
            }
        )QML", QUrl("qrc:/qml/taskbar-ux-test.qml"));
        return engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    }

    void taskbarPickerKeyboardAndErrors() {
        QTemporaryDir dir;
        SensorTrayManager manager(dir.filePath("tray.yaml"), true);
        manager.setReadings({QVariantMap{{"id", "cpu"}, {"name", "Temperature"}, {"group", "Processor"},
                                        {"source", "hwinfo"}, {"value", 54}, {"available", true}, {"unit", "C"}}});
        QQmlApplicationEngine engine;
        auto *window = taskbarUxFixture(engine, manager);
        QVERIFY(window);
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        const auto item = [window](const QString &name) { return visualItem(window->contentItem(), name); };
        auto *error = item("taskbarDestinationError");
        QVERIFY(error && item("showTaskbarApps") && item("addAppIcon"));
        QVERIFY(manager.setProperty("error", QString("Tray only")));
        QVERIFY(manager.taskbarIcons()->setProperty("error", QString("Apps only")));
        QTRY_COMPARE(error->property("text").toString(), QString("Tray only"));
        QVERIFY(QMetaObject::invokeMethod(item("showTaskbarApps"), "clicked"));
        QTRY_COMPARE(error->property("text").toString(), QString("Apps only"));
        QVERIFY(manager.taskbarIcons()->setProperty("error", QString()));
        QTRY_VERIFY(!error->isVisible());
        QVERIFY(QMetaObject::invokeMethod(item("addAppIcon"), "clicked"));
        auto *picker = window->findChild<QObject *>("traySensorPicker");
        auto *tree = window->findChild<QQuickItem *>("traySensorResults");
        auto *search = window->findChild<QQuickItem *>("traySensorSearch");
        auto *confirm = window->findChild<QQuickItem *>("confirmTraySensors");
        QVERIFY(picker && tree && search && confirm);
        QTRY_VERIFY(picker->property("opened").toBool() && search->hasActiveFocus());
        QTRY_VERIFY(tree->isEnabled() && tree->property("count").toInt() == 3);
        search->setProperty("text", "Temperature");
        QTRY_VERIFY(tree->isEnabled());
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_VERIFY(tree->hasActiveFocus());
        tree->setProperty("currentIndex", 0);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(tree->isEnabled()); // A search result cannot change saved group expansion.
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_COMPARE(tree->property("currentIndex").toInt(), 2);
        auto *reading = visualItem(tree, "trayPickerRow_cpu");
        QVERIFY(reading);
        QTRY_VERIFY(reading->property("focusedRow").toBool());
        QVERIFY(QQmlProperty::read(reading, "Accessible.name", QQmlEngine::contextForObject(reading))
                    .toString().contains("Processor"));
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(confirm->isEnabled() && reading->property("chosen").toBool());
        QCOMPARE(picker->property("selectedCount").toInt(), 1);
        QVERIFY(manager.setProperty("pickerError", QString("Fixture search error")));
        QTRY_VERIFY(!confirm->isEnabled());
        auto *message = window->findChild<QQuickItem *>("trayPickerMessage");
        QVERIFY(message && message->isVisible());
        QCOMPARE(message->property("text").toString(), QString("Fixture search error"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QVERIFY(manager.property("pickerError").toString().isEmpty());
        QCOMPARE(manager.property("error").toString(), QString("Tray only"));
        QCOMPARE(manager.taskbarIcons()->entries().size(), 1);
    }

    void taskbarNewShortcutReveal() {
        QTemporaryDir dir;
        SensorTrayManager manager(dir.filePath("tray.yaml"), true);
        manager.setDesktopEnabled(true);
        for (int i = 0; i < 9; ++i) {
            QVERIFY(!manager.addDesktop().isEmpty());
            QVERIFY(!manager.taskbarIcons()->addDesktop().isEmpty());
        }
        QQmlApplicationEngine engine;
        auto *window = taskbarUxFixture(engine, manager);
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        const auto item = [window](const QString &name) { return visualItem(window->contentItem(), name); };
        auto *scroll = item("taskbarIconsScroll");
        QVERIFY(scroll && item("showTaskbarApps"));
        auto *flick = scroll->property("contentItem").value<QQuickItem *>();
        QVERIFY(flick);
        for (bool app : {false, true}) {
            window->setProperty("animate", !app);
            if (app) QVERIFY(QMetaObject::invokeMethod(item("showTaskbarApps"), "clicked"));
            auto *add = item(app ? "addDesktopAppIcon" : "addDesktopTrayIcon");
            QVERIFY(add && add->isVisible());
            QVERIFY(QMetaObject::invokeMethod(add, "clicked"));
            const auto entries = app ? manager.taskbarIcons()->entries() : manager.entries();
            QCOMPARE(entries.size(), 11);
            const auto key = QString(app ? "app:" : "tray:") + entries.last().toMap()["id"].toString();
            QQuickItem *header = nullptr, *action = nullptr;
            QTRY_VERIFY((header = item("iconHeader_" + key)) && (action = item("desktopIconAction_" + key)));
            QTRY_VERIFY(action->isVisible() && flick->property("contentY").toReal() > 0
                        && header->mapToItem(flick, QPointF()).y() >= -1
                        && action->mapToItem(flick, QPointF(0, action->height())).y() <= flick->height() + 1);
        }
    }
