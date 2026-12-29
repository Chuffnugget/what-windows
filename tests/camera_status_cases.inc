    void cameraStreamDeliveryStatus_data()
    {
        QTest::addColumn<QString>("style");
        for (const char *s : {"overlay","none","hover","bad"})
            QTest::newRow(s) << QString::fromLatin1(s);
    }

    void cameraStreamDeliveryStatus()
    {
        QFETCH(QString,style);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        home.receiveMessage("house", "route", {{"type", "desktop_ready"}, {"camera_stream", true}});
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto take = [&] { return requests.takeFirst()[2].toJsonObject(); };
        const QVariantMap binding{{"installationId", "house"}, {"entityId", "camera.printer"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", QVariantMap{{"display", binding},
                {"cameraStatus", QVariantMap{{"style",style},{"position",style=="overlay" ? "bottom" : "top"}}}}}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const QVariantMap row{{"entity_id", "camera.printer"}, {"domain", "camera"}, {"state", "idle"}, {"available", true}};
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", true},
            {"id", take()["id"].toString()}, {"rows", QVariantList{row}}});
        QTRY_COMPARE(requests.size(), 1);
        const auto open = take();
        QCOMPARE(open["op"].toString(), "camera_open");
        QCOMPARE(open["fps"].toInt(), 24);
        const auto id = open["id"].toString();
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        auto *sample = camera->findChild<QObject *>("cameraDeliveryTimer");
        auto *frame = camera->findChild<QQuickItem *>("cameraFrame");
        auto *mode = camera->findChild<QQuickItem *>("cameraPlaybackMode");
        auto *notice = camera->findChild<QQuickItem *>("cameraStaleNotice");
        auto *status = camera->findChild<QQuickItem *>("cameraStatusMessage");
        auto *retry = camera->findChild<QQuickItem *>("cameraStatusRetry");
        QVERIFY(sample && frame && mode && notice && status && retry);
        auto *badge = camera->findChild<QQuickItem *>("cameraPlaybackBadge");
        QVERIFY(badge);
        // Advance one sampling window explicitly, without sleeping or changing
        // the negotiated rate or deadlines on the real request.
        QVERIFY(sample->setProperty("interval", 60000));
        const auto tick = [&] {
            return sample->setProperty("started", double(QDateTime::currentMSecsSinceEpoch() - 1000))
                && QMetaObject::invokeMethod(sample, "triggered", Qt::DirectConnection);
        };
        const auto deliver = [&](int seq, Qt::GlobalColor colour) {
            QImage pixels(24, 12, QImage::Format_RGB32);
            pixels.fill(colour);
            QBuffer buffer;
            if (!buffer.open(QIODevice::WriteOnly) || !pixels.save(&buffer, "JPEG")) return false;
            home.receiveMessage("house", "route", {{"type", "desktop_camera"}, {"id", id}, {"seq", seq},
                {"image", "data:image/jpeg;base64," + QString::fromLatin1(buffer.data().toBase64())}});
            return true;
        };
        QVERIFY(deliver(1, Qt::green));
        QTRY_COMPARE(mode->property("text").toString(), "Live");
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 1);
        QTRY_VERIFY(frame->property("hasFrame").toBool());
        // A new offscreen window may inherit a pointer over the preview.
        // Its top-left corner also belongs to the image.
        const auto outside = QPoint(620,380);
        QVERIFY(!frame->mapRectToScene(frame->boundingRect()).contains(outside));
        QTest::mouseMove(&widget.window,outside);
        QTRY_COMPARE_WITH_TIMEOUT(badge->isVisible(),style=="overlay" || style=="bad",750);
        if (style=="overlay") QVERIFY(badge->y() > frame->height()/2);
        if (style=="hover") {
            QTest::mouseMove(&widget.window,frame->mapToScene(frame->boundingRect().center()).toPoint());
            QTRY_VERIFY(badge->isVisible());
            QTest::mouseMove(&widget.window,outside);
            QTRY_VERIFY_WITH_TIMEOUT(!badge->isVisible(), 750);
        }
        QVERIFY(sample->property("running").toBool());
        const auto bounds = frame->mapRectToScene(frame->boundingRect());
        for (int sequence = 2; sequence <= 9; ++sequence) {
            QVERIFY(deliver(sequence, Qt::green));
            QTRY_COMPARE(requests.size(), 1);
            const auto ack = take();
            QCOMPARE(ack["op"].toString(), "camera_ack");
            QCOMPARE(ack["seq"].toInt(), sequence);
            QVERIFY(tick());
        }
        QCOMPARE(mode->property("text").toString(), "Live");
        QCOMPARE(camera->property("playbackDetail").toString(), "1 FPS received");
        QVERIFY(notice->isVisible());
        QVERIFY(status->property("text").toString().contains("Picture unchanged"));
        QTRY_VERIFY_WITH_TIMEOUT(badge->isVisible(), 750);
        QVERIFY(badge->y()+badge->height() <= notice->y());
        if (const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS"); !folder.isEmpty() && style=="none")
            widget.window.grabWindow().copy(0,0,336,224).save(folder+"/camera-repeated.png");
        QVERIFY(retry->isEnabled());
        QVERIFY(!camera->property("fetchDetails").toBool());

        // Silence is a separate state. Neither condition tears down the stream.
        for (int i = 0; i < 3; ++i) QVERIFY(tick());
        QCOMPARE(mode->property("text").toString(), "Waiting");
        QVERIFY(status->property("text").toString().contains("No frames received"));
        QVERIFY(requests.isEmpty());
        QVERIFY(deliver(10, Qt::blue));
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 10);
        QTRY_COMPARE(mode->property("text").toString(), "Live");
        QTRY_VERIFY(!notice->isVisible());
        QCOMPARE(frame->mapRectToScene(frame->boundingRect()), bounds);
        QVERIFY(tick()); // Account for the new blue frame before measuring silence.
        for (int i = 0; i < 3; ++i) QVERIFY(tick());
        QVERIFY(notice->isVisible());
        QVERIFY(QMetaObject::invokeMethod(retry, "clicked", Qt::DirectConnection));
        QTRY_COMPARE(requests.size(), 2);
        QCOMPARE(take()["target"].toString(), id);
        QCOMPARE(take()["op"].toString(), "camera_open");
        QVERIFY(!sample->property("running").toBool());
        QVERIFY(!notice->isVisible());
        QVERIFY(deliver(11, Qt::red));
        QVERIFY(requests.isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void cameraManualPlaybackRequiresFreshPlay()
    {
        QTemporaryDir dir;
        SyntheticCameraSession s;
        DesktopBackend backend(nullptr, dir.path(), &s.home);
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        const QVariantMap binding{{"installationId", "house"}, {"registryId", "lab-id"}, {"entityId", "camera.lab"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", QVariantMap{{"display", binding}, {"cameraManual", true}}}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        const auto button = [&](const QString &name) { return visualChild(widget.window.contentItem(), name); };
        const auto paused = [&]() {
            const auto *play = button("cameraPlayOrRetry");
            return play && play->isVisible() && play->property("text").toString() == "Play";
        };
        const auto click = [&](const QString &name) {
            auto *item = button(name);
            return item && item->isVisible() && QMetaObject::invokeMethod(item, "clicked", Qt::DirectConnection);
        };
        QTRY_VERIFY(paused());
        QCoreApplication::processEvents();
        QCOMPARE(s.count("camera_open"), 0);
        QCOMPARE(s.count("detail"), 0);
        QVERIFY(click("cameraPlayOrRetry"));
        QTRY_COMPARE(s.count("camera_open"), 1);
        QVERIFY(click("cameraStop"));
        QTRY_COMPARE(s.count("cancel"), 1);
        QTRY_VERIFY(paused());

        QVERIFY(click("cameraPlayOrRetry"));
        QTRY_COMPARE(s.count("camera_open"), 2);
        widget.object->setProperty("visible", false);
        QTRY_COMPARE(s.count("cancel"), 2);
        widget.object->setProperty("visible", true);
        QTRY_VERIFY(paused());
        QVERIFY(click("cameraPlayOrRetry"));
        QTRY_COMPARE(s.count("camera_open"), 3);
        s.home.receiveMessage("house", "session-1", {{"type", "desktop_ready"}, {"camera_stream", false}});
        QTRY_VERIFY(paused());
        s.home.receiveMessage("house", "session-1", {{"type", "desktop_ready"}, {"camera_stream", true}});
        QCoreApplication::processEvents();
        QCOMPARE(s.count("camera_open"), 3);
        QVERIFY(click("cameraPlayOrRetry"));
        QTRY_COMPARE(s.count("camera_open"), 4);
        auto renamed = s.row();
        renamed["entity_id"] = "camera.renamed";
        s.update(renamed);
        QTRY_VERIFY(paused());
        QCoreApplication::processEvents();
        QCOMPARE(s.count("camera_open"), 4);
        QCOMPARE(s.count("detail"), 0);
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void cameraSnapshotFallbackStatus()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId", "house"}, {"entityId", "camera.printer"}};
        const auto settings = [&](int rate) { return QVariantMap{{"display", binding}, {"cameraFps", rate}}; };
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", settings(1)}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        const QVariantMap row{{"entity_id", "camera.printer"}, {"domain", "camera"}, {"state", "idle"}, {"available", true}};
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", true},
            {"id", sub["id"].toString()}, {"rows", QVariantList{row}}});
        QTRY_COMPARE(requests.size(), 1);
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        const auto reason = [&] { return camera->property("playbackDetail").toString(); };
        QCOMPARE(reason(), "1 FPS selected");
        QCOMPARE(camera->property("intervalMs").toInt(), 1000);
        widget.object->setProperty("widgetSettings", settings(24));
        QTRY_COMPARE(reason(), "No live connection");
        QVERIFY(camera->property("playbackHint").toString().contains("local WHAT API"));
        widget.object->setProperty("widgetSettings", settings(1));
        home.receiveMessage("house", "route", {{"type", "desktop_ready"}, {"camera_stream", true}});
        const auto first = home.openCamera("house", {{"entity_id", "camera.left"}}, 24);
        const auto second = home.openCamera("house", {{"entity_id", "camera.right"}}, 24);
        QVERIFY(!first.isEmpty() && !second.isEmpty());
        widget.object->setProperty("widgetSettings", settings(24));
        QTRY_COMPARE(reason(), "Stream limit");
        QVERIFY(camera->property("fetchDetails").toBool());
        QVERIFY(camera->property("intervalMs").toInt() >= 500);
        requests.clear();
        home.cancel(first);
        const auto opened = [&]() -> QString {
            for (const auto &event : requests) {
                const auto request = event[2].toJsonObject();
                if (request["op"].toString() == "camera_open") return request["id"].toString();
            }
            return {};
        };
        QTRY_VERIFY(!opened().isEmpty());
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", false},
            {"id", opened()}, {"code", "timeout"}});
        QTRY_COMPARE(reason(), "Stream timed out");
        QVERIFY(camera->property("playbackHint").toString().contains("Retrying automatically"));
        home.receiveMessage("house", "route", {{"type", "desktop_ready"}, {"camera_stream", false}});
        QTRY_COMPARE(reason(), "No live connection");
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }
