    // Synthetic bridge only. The camera payload is a short sentinel accepted
    // by the GUI credit gate. The network worker validates actual JPEGs.
    struct SyntheticCameraSession {
        DesktopHomeAssistant home;
        QSignalSpy sent{&home, &DesktopHomeAssistant::request};
        QSignalSpy frames{&home, &DesktopHomeAssistant::cameraFrame};
        const QVariantMap named{{"entity_id", "camera.lab"}};
        const QVariantMap bound{{"entity_id", "camera.lab"}, {"registry_id", "lab-id"}};
        QString subscription;
        SyntheticCameraSession() {
            home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}},
                                   QVariantMap{{"id", "other"}, {"enabled", true}}});
            route("house", "session-1");
            home.watch("house", named);
            home.watch("house", bound);
        }
        void route(const QString &site, const QString &transport) {
            home.setRoute(site, transport);
            home.receiveMessage(site, transport, {{"type", "desktop_ready"}, {"camera_stream", true}});
        }
        QVariantMap row(const QString &registry = "lab-id") const {
            return {{"entity_id", "camera.lab"}, {"registry_id", registry}, {"domain", "camera"},
                    {"available", true}, {"state", "idle"}};
        }
        int count(const QString &op) const {
            int n = 0;
            for (const auto &event : sent)
                if (event[2].toJsonObject()["op"].toString() == op) ++n;
            return n;
        }
        bool subscribed(const QString &site = "house", const QString &transport = "session-1") {
            for (int i = 0; i < sent.size(); ++i) {
                const auto event = sent.at(i);
                const auto msg = event[2].toJsonObject();
                if (event[0] != site || event[1] != transport || msg["op"] != "subscribe") continue;
                sent.removeAt(i);
                const auto id = msg["id"].toString();
                if (site == "house") subscription = id;
                home.receiveMessage(site, transport, {{"type", "desktop_result"}, {"id", id},
                    {"ok", true}, {"rows", QVariantList{row()}}, {"snapshot_complete", true}});
                return true;
            }
            return false;
        }
        void update(const QVariantMap &value, const QString &transport = "session-1") {
            home.receiveMessage("house", transport, {{"type", "desktop_states"}, {"id", subscription},
                {"rows", QVariantList{value}}});
        }
        struct Tile { QString id, token; int after; bool waiting; };
        Tile join(int fps = 24, const QString &site = "house", bool useRegistry = false) {
            const auto opened = home.acquireCamera(site, useRegistry ? bound : named, fps);
            return {opened["id"].toString(), opened["consumer"].toString(),
                    opened["after"].toInt(), opened["waiting"].toBool()};
        }
        void deliver(const Tile &tile, int seq, const QString &transport = "session-1", const QString &site = "house") {
            home.receiveMessage(site, transport, {{"type", "desktop_camera"}, {"id", tile.id}, {"seq", seq},
                {"image", "data:image/jpeg;base64,/9j/"}});
        }
        void acknowledge(const Tile &tile, int seq) { home.acceptCameraFrame(tile.id, tile.token, seq); }
        void leave(const Tile &tile) { home.releaseCamera(tile.id, tile.token); }
    };

    void cameraBackpressureAndHandover()
    {
        SyntheticCameraSession s;
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl(WHAT_DESKTOP_QML_URL "widgets/homeassistant/details/CameraStream.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const auto create = [&] {
            return std::unique_ptr<QObject>(component.createWithInitialProperties({
                {"installation", "house"}, {"entityId", "camera.lab"}, {"registryId", ""},
                {"identity", "lab"}, {"active", true}, {"fps", 24}, {"bridge", QVariant::fromValue(&s.home)}
            }));
        };
        auto first = create();
        auto second = create();
        QVERIFY2(first && second, qPrintable(component.errorString()));
        QTRY_VERIFY(!first->property("requestId").toString().isEmpty()
                    && !second->property("requestId").toString().isEmpty());
        const auto id = first->property("requestId").toString();
        QCOMPARE(second->property("requestId").toString(), id);
        s.deliver({id}, 1);
        QTRY_VERIFY(first->property("decoding").toBool() && second->property("decoding").toBool());
        // Neither decoder has capacity. The latest of two queued packets replaces
        // the older image, but must not let the producer send another packet.
        for (int seq : {2, 3, 4}) s.deliver({id}, seq);
        QCOMPARE(s.count("camera_ack"), 1);
        QCOMPARE(s.frames.size(), 3);
        QCOMPARE(first->property("queuedSequence").toInt(), 3);
        s.home.cancel(id);
        QCOMPARE(s.count("cancel"), 0);
        QVERIFY(QMetaObject::invokeMethod(first.get(), "decoded", Q_ARG(QVariant, QVariant(true))));
        QTRY_COMPARE(s.count("camera_ack"), 3);
        QCOMPARE(s.sent.at(s.sent.size() - 2)[2].toJsonObject()["seq"].toInt(), 2);
        QCOMPARE(s.sent.last()[2].toJsonObject()["seq"].toInt(), 3);
        first.reset();
        QCOMPARE(s.count("cancel"), 0);
        // Revoke while acknowledging a superseded frame. Neither that image
        // nor its replacement may be shown after the synchronous route change.
        s.deliver({id}, 4);
        s.deliver({id}, 5);
        QObject::connect(&s.home, &DesktopHomeAssistant::request, &s.home,
            [&](const QString &, const QString &, const QJsonObject &wire) {
                if (wire["op"] == "camera_ack" && wire["seq"].toInt() == 4)
                    s.route("house", "session-2");
            });
        QVERIFY(QMetaObject::invokeMethod(second.get(), "decoded", Q_ARG(QVariant, QVariant(true))));
        QTRY_COMPARE(s.count("camera_open"), 2);
        QCOMPARE(s.count("camera_ack"), 4);
        QVERIFY(second->property("image").toString().isEmpty());
        QVERIFY(second->property("queuedImage").toString().isEmpty());
        s.deliver({id}, 6);
        QVERIFY(second->property("image").toString().isEmpty());
    }

    void cameraRegistryRenameKeepsOneStream()
    {
        QTemporaryDir dir;
        SyntheticCameraSession s;
        DesktopBackend backend(nullptr, dir.path(), &s.home);
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        const QVariantMap settings{{"display", QVariantMap{{"installationId", "house"}, {"registryId", "lab-id"},
                                                           {"entityId", "camera.lab"}}}};
        const QVariantMap options{
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", settings}
        };
        Scene first(backend, "widgets/homeassistant/EntityWidget.qml", options);
        Scene second(backend, "widgets/homeassistant/EntityWidget.qml", options);
        QVERIFY2(first.object && second.object, qPrintable(first.errors + second.errors));
        QTRY_COMPARE(s.count("camera_open"), 1);
        QCoreApplication::processEvents();
        const auto latestOpen = [&]() {
            for (auto it = s.sent.crbegin(); it != s.sent.crend(); ++it) {
                const auto request = it->at(2).toJsonObject();
                if (request["op"] == "camera_open") return request;
            }
            return QJsonObject{};
        };
        const auto original = latestOpen()["id"].toString();
        s.deliver({original}, 1);
        auto renamed = s.row();
        renamed["entity_id"] = "camera.new_name";
        s.update(renamed);
        QTRY_COMPARE(s.count("camera_open"), 2);
        QCoreApplication::processEvents();
        QCOMPARE(s.count("camera_open"), 2);
        QCOMPARE(s.count("camera_ack"), 0);
        QCOMPARE(latestOpen()["binding"].toObject()["entity_id"].toString(), "camera.new_name");
        QCOMPARE(latestOpen()["binding"].toObject()["registry_id"].toString(), "lab-id");
        for (Scene *scene : {&first, &second}) {
            auto *frame = visualChild(scene->window.contentItem(), "cameraFrame");
            QVERIFY(frame);
            QVERIFY(frame->property("source").toUrl().isEmpty());
            QVERIFY2(scene->warnings.isEmpty(), qPrintable(scene->warnings.join('\n')));
        }
    }

    void cameraDuplicateConsumers()
    {
        SyntheticCameraSession s;
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        const auto a = s.join();
        const auto b = s.join();
        QVERIFY(!a.id.isEmpty() && !a.token.isEmpty() && !b.token.isEmpty() && a.token != b.token);
        QCOMPARE(a.id, b.id);
        QCOMPARE(s.count("camera_open"), 1);
        QCOMPARE(s.sent.first()[2].toJsonObject()["expected_registry_id"].toString(), "lab-id");
        const auto other = s.home.openCamera("house", {{"entity_id", "camera.hall"}}, 24);
        QVERIFY(!other.isEmpty());
        QVERIFY(!s.home.cameraSlotAvailable("house"));
        const auto c = s.join();
        QCOMPARE(c.id, a.id);
        QVERIFY(s.join(15).waiting);
        QVERIFY(s.join(24, "house", true).waiting);
        s.leave(c);
        s.deliver(a, 1);
        s.deliver(a, 2);
        s.deliver(a, 3);
        QCOMPARE(s.frames.size(), 2);
        s.leave(a);
        s.leave(a);
        s.acknowledge(a, 1);
        QCOMPARE(s.count("cancel"), 0);
        QCOMPARE(s.count("camera_ack"), 0);
        s.acknowledge(b, 1);
        s.acknowledge(b, 1);
        QCOMPARE(s.count("camera_ack"), 1);
        s.deliver(b, 3);
        QCOMPARE(s.frames.size(), 3);
        s.acknowledge(b, 2);
        s.acknowledge(b, 3);
        const auto slow = s.join();
        QCOMPARE(slow.after, 3);
        for (int i = 4; i <= 1003; ++i) {
            s.deliver(b, i);
            s.acknowledge(b, i);
            s.acknowledge(slow, i - 1);
        }
        QCOMPARE(s.frames.size(), 1003);
        QCOMPARE(s.count("camera_ack"), 1003);
        s.leave(b);
        QCOMPARE(s.count("cancel"), 0);
        s.leave(slow);
        QCOMPARE(s.count("cancel"), 1);
        QCOMPARE(s.sent.last()[2].toJsonObject()["target"].toString(), a.id);
        s.home.cancel(other);
        const auto pinned = s.join(24, "house", true);
        const auto pinnedCopy = s.join(24, "house", true);
        QCOMPARE(pinned.id, pinnedCopy.id);
        QVERIFY(!pinned.token.isEmpty());
        const auto unpinned = s.join();
        QVERIFY(!unpinned.id.isEmpty() && unpinned.id != pinned.id);
    }

    void cameraLateConsumerCredits()
    {
        SyntheticCameraSession s;
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        const auto first = s.join();
        s.deliver(first, 1);
        s.deliver(first, 2);
        const auto next = s.join();
        QCOMPARE(next.id, first.id);
        QCOMPARE(next.after, 2);
        s.acknowledge(next, 2);
        QCOMPARE(s.count("camera_ack"), 0);
        // No cached frames are replayed. All outstanding credits from before
        // this tile joined must be returned when their last recipient leaves.
        s.leave(first);
        QCOMPARE(s.count("camera_ack"), 2);
        QCOMPARE(s.count("cancel"), 0);
        SyntheticCameraSession::Tile late{};
        QObject::connect(&s.home, &DesktopHomeAssistant::cameraFrame, &s.home,
            [&](const QString &, int sequence, const QString &) {
                if (sequence != 3) return;
                late = s.join();
                s.leave(next);
            });
        s.deliver(next, 3);
        QCOMPARE(late.after, 3);
        QCOMPARE(late.id, next.id);
        QCOMPARE(s.count("camera_ack"), 3);
        s.deliver(late, 4);
        s.acknowledge(late, 4);
        QCOMPARE(s.count("camera_ack"), 4);
        s.leave(late);
        QCOMPARE(s.count("cancel"), 1);

        // A fast late joiner may have accepted many newer packets without
        // ever being eligible to accept the slow consumer's original frame.
        const auto slow = s.join();
        s.deliver(slow, 1);
        const auto fast = s.join();
        for (int seq = 2; seq <= 9; ++seq) {
            s.deliver(fast, seq);
            s.home.presentCameraFrame(fast.id, fast.token, seq);
        }
        QCOMPARE(s.count("camera_ack"), 12);
        s.home.presentCameraFrame(slow.id, slow.token, 9);
        QCOMPARE(s.count("camera_ack"), 13);
        QCOMPARE(s.sent.last()[2].toJsonObject()["seq"].toInt(), 1);
    }

    void cameraConsumersRespectSession()
    {
        SyntheticCameraSession s;
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed());
        const auto old = s.join();
        const auto copy = s.join();
        s.route("other", "session-other");
        s.home.watch("other", s.named);
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed("other", "session-other"));
        const auto unrelated = s.join(24, "other");
        QVERIFY(!unrelated.token.isEmpty() && unrelated.id != old.id);
        s.deliver(old, 1);
        QCOMPARE(s.frames.size(), 1);
        // NetworkService replaces the opaque route on authenticated peer
        // changes. Reuse of the name, registry and site must not carry a lease.
        s.route("house", "session-2");
        QTRY_COMPARE(s.count("subscribe"), 1);
        QVERIFY(s.subscribed("house", "session-2"));
        const auto current = s.join();
        QVERIFY(!current.token.isEmpty() && current.id != old.id);
        s.deliver(old, 2);
        s.deliver(old, 2, "session-2");
        s.deliver(current, 1);
        s.deliver(current, 1, "session-other", "other");
        QCOMPARE(s.frames.size(), 1);
        s.deliver(current, 1, "session-2");
        s.home.releaseCamera(current.id, old.token);
        s.home.acceptCameraFrame(current.id, copy.token, 1);
        s.leave(copy);
        s.acknowledge(old, 1);
        QCOMPARE(s.count("camera_ack"), 0);
        s.acknowledge(current, 1);
        QCOMPARE(s.count("camera_ack"), 1);
        s.update({{"entity_id", "camera.lab"}, {"state", "unavailable"}, {"available", false}}, "session-2");
        QCOMPARE(s.count("cancel"), 1);
        s.update(s.row(), "session-2");
        const auto restored = s.join();
        QVERIFY(!restored.token.isEmpty() && restored.id != current.id);
        s.deliver(current, 2, "session-2");
        QCOMPARE(s.frames.size(), 2);
        s.update(s.row("new-id"), "session-2");
        QCOMPARE(s.count("cancel"), 2);
        const auto replaced = s.join();
        QVERIFY(!replaced.token.isEmpty() && replaced.id != restored.id);
        s.home.receiveMessage("house", "session-2", {{"type", "desktop_ready"}, {"camera_stream", false}});
        QCOMPARE(s.count("cancel"), 3);
        QVERIFY(s.join().id.isEmpty());
        s.deliver(replaced, 1, "session-2");
        s.deliver(unrelated, 1, "session-other", "other");
        QCOMPARE(s.frames.size(), 3);
        s.update(s.row(""), "session-2");
        s.home.receiveMessage("house", "session-2", {{"type", "desktop_ready"}, {"camera_stream", true}});
        const auto unnamed = s.join();
        const auto unnamedCopy = s.join();
        QVERIFY(unnamed.token.isEmpty() && unnamedCopy.token.isEmpty());
        QVERIFY(!unnamed.id.isEmpty() && !unnamedCopy.id.isEmpty() && unnamed.id != unnamedCopy.id);
    }
