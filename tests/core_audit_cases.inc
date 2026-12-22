    void firstRunSharingAndProfileIsolation() {
        QTemporaryDir dir;
        {
            Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
            QVERIFY(local.wizardState()["firstRun"].toBool());
            QVERIFY(!local.settings.value("service_enabled", true).toBool());
            QVERIFY(!local.server.isListening());
            QVERIFY(!local.info()["startupAvailable"].toBool());
            QVERIFY(local.info()["isolatedProfile"].toBool());
            local.finishWizard();
        }
        Controller reopened(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        QVERIFY(!reopened.server.isListening());
        QVERIFY(!reopened.wizardState()["firstRun"].toBool());
        QVERIFY(reopened.startService());
        QVERIFY(reopened.server.isListening());
    }

    void freshMqttChoiceIsNotAHandover() {
        QTemporaryDir dir;
        Controller local(dir.path(), true);
        QVERIFY(local.server.isListening());
        auto home = local.installations().first().toMap();
        const auto id = home["id"].toString();
        QCOMPARE(home["type"].toString(), QString("api"));
        home["type"] = "mqtt";
        home["mqtt"] = QVariantMap{{"host", "127.0.0.1"}, {"port", 1}, {"tls", false},
            {"scope", "local"}, {"username", ""}, {"ca", ""}, {"certificate", ""}, {"key", ""}};
        QVERIFY(local.saveInstallation(home));
        bool waiting = true;
        QString active;
        QMetaObject::invokeMethod(local.server.worker, [&] {
            auto *worker = local.server.worker->installations.value(id);
            if (!worker) return;
            waiting = worker->transportDeadline && worker->transportDeadline->isActive();
            active = worker->activeInstallationTransport;
        }, Qt::BlockingQueuedConnection);
        QVERIFY(!waiting);
        QCOMPARE(active, QString("mqtt"));
        QTRY_COMPARE(local.installationStates[id]["activeType"].toString(), QString("mqtt"));
        QVERIFY(!local.installationStates[id]["switching"].toBool());
        QCOMPARE(local.installations().first().toMap()["type"].toString(), QString("mqtt"));
    }

    void routeChangesRequireConfirmation() {
        QTemporaryDir dir;
        Controller local(dir.path(), true);
        local.finishWizard();
        const auto id = local.defaultInstallationId();
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardConnection.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"installationId", id}}));
        QVERIFY2(editor != nullptr, qPrintable(component.errorString()));
        auto *route = editor->findChild<QObject *>("wizardRoute");
        auto *url = editor->findChild<QObject *>("wizardUrl");
        auto *consent = editor->findChild<QObject *>("wizardConfirmRoute");
        QVERIFY(route && url && consent);
        route->setProperty("currentIndex", 1);
        url->setProperty("text", "https://example.invalid");
        QVERIFY(editor->property("routeNotice").toString().contains("reconfigure"));
        QVariant result;
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "save", Q_RETURN_ARG(QVariant, result)));
        QVERIFY(!result.toBool());
        QVERIFY(local.installations().first().toMap().value("allowLan", true).toBool());
        consent->setProperty("checked", true);
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "save", Q_RETURN_ARG(QVariant, result)));
        QVERIFY(result.toBool());
        QVERIFY(!local.installations().first().toMap().value("allowLan", true).toBool());
        QVERIFY(!local.routeChangeNotice(id, true, {}).isEmpty());
    }

    void networkResultsAndHealthRemainConsistent() {
        QTemporaryDir dir;
        Controller local(dir.path(), true);
        local.setModuleEnabled("network", true);
        local.networkData = {{"connected",true},{"internet",true},{"status","Internet access"}};
        local.networkClock.start();
        local.acceptProbe({{"resolved",true},{"dns_ms",2},{"status","Example"}});
        local.acceptProbe({{"reachable",true},{"ping_ms",3},{"status","Loopback"}});
        QCOMPARE(local.probeData["dns_ms"].toInt(), 2);
        local.acceptProbe({{"resolved",false},{"dns_ms",9},{"status","Failed"}});
        QCOMPARE(local.probeData["ping_ms"].toInt(), 3);
        QVERIFY(!local.probeData["resolved"].toBool());
        local.acceptProbe({{"reachable",false},{"status","No reply"}});
        QVERIFY(!local.probeData.contains("ping_ms"));
        QCOMPARE(local.probeData["dns_ms"].toInt(), 9);
        auto reading = [&](const QString &id) {
            const QSet<QString> ids{id};
            return local.allReadings(&ids).at(0).toObject();
        };
        QVERIFY(reading("app_network_ready")["value"].toBool());
        local.networkClock.invalidate();
        QVERIFY(!local.info()["networkConnected"].toBool());
        QVERIFY(!reading("app_network_ready")["value"].toBool());
        QVERIFY(!reading("network_internet")["available"].toBool());
        QVERIFY(reading("network_resolved")["available"].toBool());
        local.networkClock.start();
        QVERIFY(reading("app_network_ready")["value"].toBool());
        QVERIFY(reading("network_internet")["available"].toBool());
        local.setModuleEnabled("network", false);
        QVERIFY(local.probeData.isEmpty());
    }

    void wizardPollingEditSurvivesImmediateExit() {
        QTemporaryDir dir;
        Controller local(dir.path(), true);
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/modules/PollingInput.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"moduleKey", QString("obs")},
            {"from", 500}, {"to", 60000}}));
        QVERIFY2(editor != nullptr, qPrintable(component.errorString()));
        editor->setProperty("value", 3500);
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "valueModified"));
        editor.reset();
        QCOMPARE(local.settings.value("modules/obs/poll_ms").toInt(), 3500);
    }
