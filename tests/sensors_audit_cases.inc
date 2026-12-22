    void coreStatusRequiresModuleCloudPermission() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.selectSensors("none");
        const QMap<QString, QStringList> owners{
            {"beacn", {"app_beacn_connected"}},
            {"voicemeeter", {"app_voicemeeter_connected"}},
            {"wallpaper", {"app_wallpaper_running", "app_wallpaper_installed"}},
            {"custom", {"app_custom_enabled"}}
        };
        const auto allowCloud = [&](const QString &owner, bool allowed) {
            if (owner == "beacn") local.saveBeacn(true, false, allowed);
            if (owner == "voicemeeter") local.saveVoicemeeter(true, false, allowed);
            if (owner == "wallpaper") local.saveWallpaper(true, false, false, allowed, {});
            if (owner == "custom") local.customSources->setCloudEnabled(allowed);
        };
        const auto sample = [&](bool connected) {
            local.beacnData = {{"connected", connected}};
            local.voicemeeterData = {{"connected", connected}};
            local.voicemeeterClock.start();
            local.wallpaperData = {{"running", connected}, {"installed", true}};
            return local.snapshot();
        };
        const auto readings = [](const QJsonObject &wire) {
            QJsonObject values;
            for (const auto &value : wire["sensors"].toArray()) {
                const auto row = value.toObject();
                values.insert(row["id"].toString(), row["value"]);
            }
            return values;
        };
        QJsonObject expected;
        for (auto it = owners.cbegin(); it != owners.cend(); ++it) {
            if (!Architecture::moduleAvailable(it.key())) continue;
            local.setModuleEnabled(it.key(), true);
            for (const auto &id : it.value()) {
                local.setSensorPublishing(id, 3, false);
                expected.insert(id, true);
            }
        }
        PublishingPolicy lan, cloud;
        const auto initial = sample(true);
        QCOMPARE(readings(lan.apply(initial, false, 0)), expected);
        QVERIFY(readings(cloud.apply(initial, true, 0)).isEmpty());
        qint64 now = 0;
        for (auto it = owners.cbegin(); it != owners.cend(); ++it) {
            if (!Architecture::moduleAvailable(it.key())) continue;
            const auto owner = it.key();
            allowCloud(owner, true);
            QJsonObject allowed;
            for (const auto &id : it.value()) allowed.insert(id, true);
            const auto baseline = cloud.apply(sample(true), true, ++now);
            QCOMPARE(readings(baseline), allowed);
            QVERIFY(!baseline[owner].toObject()["control_enabled"].toBool());
            for (const auto &id : it.value())
                if (id.endsWith("_connected") || id == "app_wallpaper_running") allowed[id] = false;
            QCOMPARE(readings(cloud.apply(sample(false), true, ++now, true)), allowed);
            const auto first = it.value().first();
            local.setSensorPublishing(first, 1, false);
            allowed.remove(first);
            QCOMPARE(readings(cloud.apply(sample(false), true, ++now)), allowed);
            local.setSensorPublishing(first, 3, false);
            allowCloud(owner, false);
            const auto revoked = sample(true);
            QVERIFY(readings(cloud.apply(revoked, true, ++now, true)).isEmpty());
            QVERIFY(readings(cloud.apply(revoked, true, ++now)).isEmpty());
            QCOMPARE(readings(lan.apply(revoked, false, ++now)), expected);
        }
    }

    void networkResumeDiscardsLatePoll_data() {
        QTest::addColumn<bool>("windowsEnabled");
        QTest::newRow("standalone") << false;
        QTest::newRow("with-windows") << true;
    }

    void networkResumeDiscardsLatePoll() {
        QFETCH(bool, windowsEnabled);
        QTemporaryDir dir;
        QSettings settings(SettingsStore::profilePath(dir.path(), true), SettingsStore::format());
        settings.setValue("modules/windows/enabled", false);
        settings.setValue("sources/hwinfo", false);
        settings.setValue("service_enabled", false);
        settings.sync();
        Controller local(dir.path(), true);
        local.sampleTimer.stop();
        local.windowsJobsTimer.stop();
        local.testFastWindows = [](const QJsonObject &) { return QJsonArray{}; };
        local.settings.setValue("modules/windows/enabled", windowsEnabled);
        local.setPollingInterval("network", 60000);
        auto gate = std::make_shared<QSemaphore>();
        auto calls = std::make_shared<std::atomic_int>(0);
        const auto release = qScopeGuard([gate] { gate->release(); });
        local.testNetworkPoll = [gate, calls] {
            if (++*calls == 1) {
                gate->acquire();
                return QJsonObject{{"connected",true},{"internet",true},{"adapter","Old adapter"}};
            }
            return QJsonObject{{"connected",true},{"internet",false},{"adapter","New adapter"}};
        };
        local.setModuleEnabled("network", true);
        QTRY_COMPARE(calls->load(), 1);
        local.networkData = {{"connected", true}, {"internet", true}, {"adapter", "Old adapter"}};
        local.networkClock.start();
        local.acceptProbe({{"reachable", true}, {"ping_ms", 3}, {"status", "Previous check"}});
        local.setSensorPublishing("network_internet", 3, false);
        QVERIFY(local.networkHealthy());
        const auto power = [&](WPARAM kind) {
            MSG event{};
            event.message = WM_POWERBROADCAST;
            event.wParam = kind;
            local.nativeEventFilter({}, &event, nullptr);
        };
        const auto before = local.networkGeneration;
        power(PBT_APMSUSPEND);
        QVERIFY(!local.networkPoll.isActive());
        QVERIFY(!local.networkHealthy());
        QVERIFY(!local.networkClock.isValid());
        QVERIFY(local.networkData.value("adapter").isUndefined());
        QVERIFY(local.catalog.value("network_internet")["value"].isNull());
        QCOMPARE(local.catalog.value("network_ping_ms")["value"].toInt(), 3);
        bool revived = false;
        QObject guard;
        connect(&local, &Controller::sensorsChanged, &guard, [&] {
            revived |= local.catalog.value("network_internet")["value"].toBool();
        });
        power(PBT_APMRESUMEAUTOMATIC);
        power(PBT_APMRESUMESUSPEND);
        QVERIFY(local.networkGeneration != before);
        QVERIFY(local.networkPoll.isActive());
        QVERIFY(!local.info()["networkConnected"].toBool());
        gate->release();
        QTRY_VERIFY(local.networkHealthy());
        QCOMPARE(calls->load(), 2);
        QVERIFY(!revived);
        QCOMPARE(local.info()["networkAdapter"].toString(), QString("New adapter"));
        QCOMPARE(local.catalog.value("network_internet")["value"], QJsonValue(false));
        QVERIFY(local.selected.contains("network_internet"));
        QCOMPARE(local.probeData["ping_ms"].toInt(), 3);
    }

    void optionalWhatSensorsKeepIndependentScope() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.setModuleEnabled("windows", false);
        local.selectSensors("none");
        const QStringList optional{"app_logging_enabled", "app_version", "app_normal_interval", "app_high_interval"};
        for (const auto &id : optional) local.setSensorPublishing(id, 1, false);
        const auto frame = local.snapshot();
        const auto lan = PublishingPolicy().apply(frame, false, 0);
        const auto cloud = PublishingPolicy().apply(frame, true, 0);
        QCOMPARE(lan["sensors"].toArray().size(), optional.size());
        QVERIFY(cloud["sensors"].toArray().isEmpty());
        QCOMPARE(cloud["app"].toObject(), lan["app"].toObject());
        const auto status = cloud["app"].toObject();
        for (auto field : {"logging", "uptime_seconds", "cpu_percent", "memory_bytes",
                           "publishing_interval_ms", "high_interval_ms", "update"})
            QVERIFY2(status.contains(field), field);
        for (const auto &id : optional) local.setSensorPublishing(id, 2, false);
        const auto cloudOnly = local.snapshot();
        QCOMPARE(PublishingPolicy().apply(cloudOnly, true, 0)["sensors"].toArray().size(), optional.size());
        QVERIFY(PublishingPolicy().apply(cloudOnly, false, 0)["sensors"].toArray().isEmpty());
    }
