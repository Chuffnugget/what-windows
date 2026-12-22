    void ddcControlsFollowMonitorIdentity() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // The backend is deliberately disconnected from Controller and the physical monitors.
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy commands(&backend, &DesktopBackend::monitorCommand);
        const QVariantList inputs{QVariantMap{{"value", 17}, {"label", "HDMI 1"}},
                                  QVariantMap{{"value", 18}, {"label", "HDMI 2"}}};
        QVariantMap front{{"id", "front"}, {"name", "Same name"}, {"enabled", true}};
        const QVariantMap other{{"id", "other"}, {"name", "Same name"}, {"enabled", true},
                                {"ddc", QVariantMap{{"brightness", 0}}}};
        const auto refresh = [&](int brightness, bool busy = false, bool present = true) {
            front["ddc"] = QVariantMap{{"brightness", brightness}, {"contrast", 50},
                                       {"input", 17}, {"inputs", inputs}};
            backend.setDisplays({{"enabled", true}, {"available", true}, {"ddc_enabled", true},
                                 {"ddc_busy", busy}, {"ddc_control_enabled", false},
                                 {"monitors", present ? QVariantList{front, other} : QVariantList{other}}});
        };
        refresh(20);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("backendManager", &backend);
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.loadData(R"QML(
            import QtQuick
            import QtQuick.Controls.Basic
            import WHAT.Desktop as Desktop
            import "qrc:/qml/sensors"
            import "qrc:/qml/modules"
            ApplicationWindow {
                id: window
                width: 760; height: 500
                property string selected: "front"
                Desktop.MonitorWidget {
                    id: card
                    objectName: "testMonitorCard"
                    width: 316; height: 340
                    board: QtObject {
                        property bool editing: false
                        property bool exiting: false
                        function patchWidgetSettings(key, settings) {
                            if (key === "tile") window.selected = settings.monitorId;
                        }
                    }
                    activeOnBoard: true
                    widgetIdKey: "tile"
                    widgetSettings: ({monitorId: window.selected})
                }
                BrowserDeviceControls {
                    objectName: "testBrowserDevice"
                    x: 335; width: 400
                    controller: backendManager
                    modelData: ({control:"ddc",monitor:"front",name:"Monitor controls",available:true})
                }
                MonitorSettings {
                    objectName: "testSettings"
                    controller: backendManager
                    width: 580; visible: false
                }
            }
        )QML");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *card = visualItem(window->contentItem(), "testMonitorCard");
        auto *browser = visualItem(window->contentItem(), "testBrowserDevice");
        auto *settings = visualItem(window->contentItem(), "testSettings");
        QVERIFY(card && browser && settings);
        QTRY_VERIFY(visualItem(settings, "monitorSettings_front"));
        QTRY_VERIFY(visualItem(browser, "ddc_contrast_front"));
        auto *slider = visualItem(card, "ddc_brightness_front");
        auto *input = visualItem(card, "ddc_input_front");
        auto *confirm = visualItem(card, "ddcConfirmInput");
        auto *picker = visualItem(card, "monitorWidgetChoice");
        QVERIFY(slider && input && confirm && picker);
        QVERIFY(slider->isEnabled() && slider->width() > 60);
        QCOMPARE(slider->property("value").toInt(), 20);
        QVERIFY(commands.isEmpty());

        // A poll during the gesture must not move the thumb or send an intermediate write.
        auto point = [&](double x) { return slider->mapToScene(QPointF(slider->width() * x, slider->height()/2)).toPoint(); };
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(0.2));
        QTest::mouseMove(window, point(0.7));
        QVERIFY(slider->property("pressed").toBool());
        const int draft = slider->property("value").toInt();
        QVERIFY(draft > 40);
        refresh(30);
        QCOMPARE(slider->property("value").toInt(), draft);
        QVERIFY(commands.isEmpty());
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(0.7));
        QCOMPARE(commands.count(), 1);
        const QVariantMap expected{{"operation", "ddc"}, {"monitor", "front"}, {"feature", "brightness"}, {"value", draft}};
        QCOMPARE(commands.takeFirst().first().toMap(), expected);
        auto *contrast = visualItem(browser, "ddc_contrast_front");
        contrast->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(commands.count(), 1);
        const auto change = commands.takeFirst().first().toMap();
        QCOMPARE(change["feature"].toString(), QString("contrast"));
        QCOMPARE(change["value"].toInt(), 51);

        const auto choose = [](QQuickItem *box, int index) {
            return box->setProperty("currentIndex", index) &&
                   QMetaObject::invokeMethod(box, "activated", Q_ARG(int, index));
        };
        QVERIFY(choose(input, 1));
        QVERIFY(confirm->isVisible());
        QCOMPARE(input->property("currentIndex").toInt(), 0);
        QVERIFY(commands.isEmpty());
        QVERIFY(choose(picker, 1));
        QVERIFY(!confirm->isVisible());
        QVERIFY(!input->isVisible());
        QCOMPARE(slider->property("value").toInt(), 0);
        QVERIFY(commands.isEmpty());
        QVERIFY(choose(picker, 0));
        QVERIFY(choose(input, 1));
        QVERIFY(QMetaObject::invokeMethod(confirm, "clicked"));
        QCOMPARE(commands.count(), 1);
        const auto switching = commands.takeFirst().first().toMap();
        QCOMPARE(switching["feature"].toString(), QString("input"));
        QCOMPARE(switching["value"].toInt(), 18);
        QCOMPARE(switching["monitor"].toString(), QString("front"));
        refresh(30, true);
        QVERIFY(!slider->isEnabled());
        refresh(30, false, false);
        QVERIFY(!slider->isVisible());
        QCOMPARE(picker->property("currentIndex").toInt(), -1);
        QCOMPARE(window->property("selected").toString(), QString("front"));
        refresh(40);
        QCOMPARE(slider->property("value").toInt(), 40);
        QVERIFY(commands.isEmpty());
        QCOMPARE(warnings.size(), 0);
    }
