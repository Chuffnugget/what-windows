    void pairedTransportRecovery_data() {
        QTest::addColumn<bool>("fromMqtt");
        QTest::addColumn<QString>("outcome");
        for (const bool mqtt : {false, true}) {
            for (const auto *result : {"timeout", "interrupted", "activated", "cancelled"}) {
                QTest::addRow("%s-%s", mqtt ? "mqtt-to-api" : "api-to-mqtt", result)
                    << mqtt << QString::fromLatin1(result);
            }
        }
    }

    void pairedTransportRecovery() {
        QFETCH(bool, fromMqtt);
        QFETCH(QString, outcome);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString original = fromMqtt ? "mqtt" : "api";
        const QString requested = fromMqtt ? "api" : "mqtt";
        const bool revoke = outcome != "interrupted";
        QString id;
        {
            Controller local(dir.path(), true);
            auto home = local.installations().first().toMap();
            id = home["id"].toString();
            home["mqtt"] = QVariantMap{{"host", "127.0.0.1"}, {"port", 1}, {"tls", false},
                {"scope", "local"}, {"username", ""}, {"ca", ""}, {"certificate", ""}, {"key", ""}};
            home["type"] = original;
            QVERIFY(local.saveInstallation(home));
            auto *manager = local.server.worker;
            // In-memory framed peers exercise normal authentication, command
            // leases and activation without requiring a running MQTT broker.
            auto connectPeer = [](NetworkWorker *worker, bool mqtt) {
                auto *peer = new WirePeer(false, worker);
                peer->mqtt = mqtt;
                peer->send = [](const QString &text) { return qint64(text.size()); };
                worker->attachPeer(peer);
                emit peer->textMessageReceived(QString::fromUtf8(QJsonDocument(QJsonObject{
                    {"type", "auth"}, {"protocol", 2}, {"token", worker->token},
                    {"transport_switch_v1", true}, {"commands_v1", true}}).toJson()));
                return peer;
            };
            QString session;
            WirePeer *retained = nullptr;
            QMetaObject::invokeMethod(manager, [&] {
                auto *worker = manager->installations.value(id);
                if (!worker) return;
                retained = connectPeer(worker, fromMqtt);
                session = worker->commandClients.value(retained).session;
            }, Qt::BlockingQueuedConnection);
            QVERIFY(!session.isEmpty());
            auto lease = local.server.commandLease(session);
            QVERIFY(lease && lease->load());
            QCOMPARE(local.server.verifiedTransport(id), original);
            home["type"] = requested;
            home["controls"] = !revoke;
            QVERIFY(local.saveInstallation(home));
            QCOMPARE(lease->load(), !revoke);
            QTRY_VERIFY(local.installationStates.value(id).value("switching").toBool());
            auto savedFallback = [&]() {
                return local.settings.value("connections/credentials/" + id).toMap()
                    .value("transportFallback").toString();
            };
            QCOMPARE(savedFallback(), original);
            QVERIFY(!QJsonDocument(ConfigurationFile::snapshot(local.settings)).toJson().contains("transportFallback"));
            bool stillConnected = false, denied = false;
            QSignalSpy commands(&local.server, &NetworkService::commandRequested);
            QMetaObject::invokeMethod(manager, [&] {
                auto *worker = manager->installations.value(id);
                if (!worker || !worker->authenticated.contains(retained)) return;
                stillConnected = worker->isActiveInstallationPeer(retained);
                if (revoke) {
                    retained->send = [&](const QString &text) {
                        const auto reply = QJsonDocument::fromJson(text.toUtf8()).object();
                        if (reply["id"] == "revoked" && reply["ok"] == false &&
                            reply["message"].toString().contains("disabled"))
                            denied = true;
                        return qint64(text.size());
                    };
                    emit retained->textMessageReceived(QString::fromUtf8(QJsonDocument(QJsonObject{
                        {"type","command"}, {"id","revoked"}, {"action","unsupported"}, {"args",QJsonObject{}},
                        {"expires_at",double(QDateTime::currentMSecsSinceEpoch() + 5000)}}).toJson()));
                    retained->send = [](const QString &text) { return qint64(text.size()); };
                }
                if (outcome == "timeout" && worker->transportDeadline)
                    worker->transportDeadline->start(50);
                if (outcome == "activated" || outcome == "interrupted") {
                    auto *replacement = connectPeer(worker, !fromMqtt);
                    if (outcome == "activated")
                        emit replacement->textMessageReceived(QString::fromUtf8(QJsonDocument(QJsonObject{
                            {"type","transport_activate"}, {"id",QString(32,'c')},
                            {"revision",worker->transportRevision}}).toJson()));
                }
            }, Qt::BlockingQueuedConnection);
            QVERIFY(stillConnected);
            if (revoke) QVERIFY(denied);
            QCOMPARE(commands.count(), 0);
            if (outcome == "cancelled") {
                home["type"] = original;
                QVERIFY(local.saveInstallation(home));
            }
            if (outcome == "interrupted") {
                QCOMPARE(local.server.verifiedTransport(id), original);
                QCOMPARE(savedFallback(), original);
            } else {
                QTRY_VERIFY(savedFallback().isEmpty());
                QTRY_VERIFY(!local.installationStates.value(id).value("switching").toBool());
                QCOMPARE(local.server.verifiedTransport(id), outcome == "activated" ? requested : original);
                QVERIFY(!local.installations().first().toMap().value("controls").toBool());
            }
        }
        Controller reopened(dir.path(), true);
        const auto restored = reopened.installations().first().toMap();
        QCOMPARE(restored.value("id").toString(), id);
        QCOMPARE(restored.value("type").toString(), outcome == "activated" ? requested : original);
        QCOMPARE(restored.value("controls").toBool(), !revoke);
        QVERIFY(!reopened.settings.value("connections/credentials/" + id).toMap().contains("transportFallback"));
    }
