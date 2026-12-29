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

    void sensorBrowserRespectsHiddenSources() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.sampleTimer.stop();
        local.setBrowserVisible(false);
        local.settings.setValue("sources/media", true);
        local.settings.setValue("sources/media_titles", false);
        auto playback = row("win_media_playback", 1);
        playback["group"] = "Media";
        auto title = row("win_media_title", 2);
        title["group"] = "Media";
        title["recommended"] = true;
        local.mergeReadings("windows", {playback, title});
        local.selectSensors("none");
        const QString category = "windows / Media";
        const QStringList permitted{"win_media_playback"};
        QCOMPARE(local.categorySensorIds(category), permitted);
        QCOMPARE(local.captureBrowserInput()().categoryReadings.value(category), permitted);
        local.setCategoryPublishing(category, 1, true);
        QVERIFY(local.selected.contains("win_media_playback"));
        QVERIFY(!local.selected.contains("win_media_title"));
        local.setSensorSharing("win_media_title", 2, true);
        QVERIFY(!local.selected.contains("win_media_title"));
        local.selectSensors("all");
        QVERIFY(!local.selected.contains("win_media_title"));
        local.selectSensors("recommended");
        QVERIFY(!local.selected.contains("win_media_title"));
    }

    void sensorBrowserRevocationClearsPreviousSamples() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.sampleTimer.stop();
        local.setBrowserVisible(false);
        QTRY_VERIFY(!local.browserJob.isRunning() && !local.browserSearchJob.isRunning());
        for (const auto *key : {"foreground", "window_titles", "events", "event_messages", "media",
                                 "media_titles", "notifications", "notification_contents", "wifi"})
            local.settings.setValue("sources/" + QString(key), true);
        local.windowsClock.start();
        local.windowsSlowClock.start();
        local.mediaClock.start();
        const QStringList sensitive{"win_foreground_title", "win_events_system_message",
                                    "win_notifications_body", "win_media_artist", "win_net_adapter_ssid"};
        QJsonArray rows;
        for (const auto &id : sensitive)
            rows.append(row(id, "Old private text", "text"));
        rows.append(row("win_fixture", 7));
        local.mergeReadings("windows", rows);
        local.setBrowserFilters("", "windows", false, false);
        local.collapseCategories(false);
        local.browserModel.replace(local.browser());
        local.trayManager()->setReadings(local.captureBrowserInput(true)().rows);
        local.requestHaEntity({{"id", "win_foreground_title"}});
        const auto displayed = [&] { return SensorTrayManager::indexReadings(local.browserModel.snapshot()); };
        for (const auto &id : sensitive)
            QVERIFY2(displayed().value(id)["available"].toBool(), qPrintable(id));
        local.setBrowserInteracting(true);
        QVariantMap toggles;
        for (const auto *key : {"window_titles", "event_messages", "notification_contents", "media_titles", "wifi"})
            toggles[key] = false;
        local.saveSources(toggles);
        for (const auto &id : sensitive) {
            QVERIFY2(!displayed().contains(id), qPrintable(id));
            QVERIFY2(!local.trayManager()->hasIconReading(id), qPrintable(id));
        }
        QVERIFY(local.haEntity()["reading"].toString().isEmpty());
        for (auto it = toggles.begin(); it != toggles.end(); ++it)
            it.value() = true;
        local.saveSources(toggles);
        const auto restored = SensorTrayManager::indexReadings(local.captureBrowserInput(true)().rows);
        for (const auto &id : sensitive) {
            QVERIFY2(restored.contains(id), qPrintable(id));
            QVERIFY2(restored[id]["value"].isNull(), qPrintable(id));
            QVERIFY2(!restored[id]["available"].toBool(), qPrintable(id));
        }
        QCOMPARE(restored["win_fixture"]["value"].toInt(), 7);
    }

    void sensorBrowserDiscardsStaleSourceRows() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.setBrowserVisible(false);
        local.sampleTimer.stop();
        local.hwinfoTimer.stop();
        ++local.collectionGeneration;
        QTRY_VERIFY(!local.browserJob.isRunning() && !local.browserSearchJob.isRunning());
        local.settings.setValue("sensor_selection_restored", true);
        local.settings.setValue("modules/obs/enabled", true);
        local.collapseCategories(false);
        const QString id = "obs_fixture";
        auto sensor = row(id, 42);
        sensor["name"] = "Fixture old";
        sensor["group"] = "Fixture";
        local.mergeReadings("obs", {sensor});
        local.selected.insert(id);
        local.setBrowserFilters("no_match", "obs", false, false);
        local.setBrowserVisible(true);
        QTRY_VERIFY(!local.browserLoading() && local.browserInputCache &&
                    local.browserInputCache->metadataRevision == local.catalogMetadataRevision);
        QCOMPARE(local.browserModel.rowCount(), 0);
        local.setBrowserVisible(false);
        QTRY_VERIFY(!local.browserJob.isRunning() && !local.browserSearchJob.isRunning());

        // Hold a search against the old index, then replace the label before
        // the worker can publish its result. An obsolete first frame is a failure.
        bool sawOld = false;
        QObject watcher;
        connect(&local.browserModel, &QAbstractItemModel::rowsInserted, &watcher, [&] {
            for (const auto &item : local.browserModel.snapshot())
                sawOld |= item.toMap().value("name").toString() == "Fixture old";
        });
        auto gate = std::make_shared<QSemaphore>();
        const auto release = qScopeGuard([gate] { gate->release(); });
        local.browserSearchJob.post([gate] { gate->acquire(); });
        local.setBrowserFilters("fixture", "obs", false, false);
        local.setBrowserVisible(true);
        QVERIFY(local.browserSearchJob.isRunning());
        sensor["name"] = "Fixture new";
        local.mergeReadings("obs", {sensor});
        emit local.sensorsChanged();
        gate->release();
        QTRY_VERIFY(!local.browserLoading() && local.browserModel.rowCount() == 2);
        QVERIFY(!sawOld);
        QCOMPARE(local.browserModel.snapshot().last().toMap().value("name").toString(), QString("Fixture new"));

        local.requestHaEntity({{"id", id}});
        QCOMPARE(local.haEntity().value("reading").toString(), id);
        local.setBrowserInteracting(true);
        local.setModuleEnabled("obs", false);
        QCOMPARE(local.browserModel.rowCount(), 0);
        QVERIFY(local.browserLoading());
        QVERIFY(local.haEntity().value("reading").toString().isEmpty());
        QVERIFY(local.selected.contains(id));
        local.setBrowserInteracting(false);
        QTRY_VERIFY(!local.browserLoading());
        QCOMPARE(local.browserModel.rowCount(), 0);
        local.setModuleEnabled("obs", true);
        local.mergeReadings("obs", {sensor});
        emit local.sensorsChanged();
        QTRY_VERIFY(!local.browserLoading() && local.browserModel.rowCount() == 2);
        QCOMPARE(local.browserFilters().value("source").toString(), QString("obs"));
        QCOMPARE(local.browserFilters().value("query").toString(), QString("fixture"));
        QVERIFY(local.browserModel.snapshot().last().toMap().value("enabled").toBool());
    }

    void sensorPickerRejectsInvalidatedChoices() {
        QTemporaryDir dir;
        SensorTrayManager manager(dir.filePath("picker.yaml"), true);
        const auto old = row("previous", 1).toVariantMap();
        const auto fresh = row("replacement", 2).toVariantMap();
        manager.searchPicker("");
        manager.setReadings({old});
        QTRY_VERIFY(!manager.pickerBusy());
        manager.setPickerViewport(0, 12);
        manager.setReadings({old}, false);
        QVERIFY(manager.hasIconReading("previous"));
        QVERIFY(manager.property("pickerPreviews").toMap().contains("previous"));
        manager.invalidatePickerCatalogue();
        QVERIFY(manager.needsPickerCatalogue());
        QVERIFY(manager.property("pickerPreviews").toMap().isEmpty());
        QVERIFY(!manager.hasIconReading("previous"));
        // An icon-only sample is still useful for existing icons. It must
        // not become the list of choices while the full index is rebuilding.
        manager.setReadings({old}, false);
        const auto tray = manager.entries();
        const auto taskbar = manager.taskbarIcons()->entries();
        manager.addSelected({"previous"});
        manager.taskbarIcons()->addSelected({"previous"});
        QCOMPARE(manager.entries(), tray);
        QCOMPARE(manager.taskbarIcons()->entries(), taskbar);
        manager.setReadings({fresh});
        QTRY_VERIFY(!manager.pickerBusy());
        QVERIFY(!manager.hasIconReading("previous"));
        QVERIFY(manager.hasIconReading("replacement"));
        manager.closePicker();
    }

    void sensorBrowserSearchMatchesLabelsAndIds() {
        const QVariantList rows{QVariantMap{{"source", "network"}, {"group", "Adapter"},
                                            {"name", "Connected"}, {"id", "net_unique_42"},
                                            {"value", "private value"}}};
        QTemporaryDir dir;
        SensorTrayManager tray(dir.filePath("tray.yaml"), true);
        tray.setReadings(rows);
        for (const auto &query : {"PC connectivity", "net_unique_42", "adapter NET_unique_42"}) {
            const QVariantMap filters{{"query", query}};
            const auto matches = Controller::formatBrowser(rows, filters, {});
            QCOMPARE(matches.size(), 2);
            QCOMPARE(matches.last().toMap()["id"].toString(), "net_unique_42");
            QCOMPARE(Controller::filterBrowserIndex(Controller::indexBrowserRows(rows), filters).rows,
                     matches);
            tray.searchPicker(query);
            QTRY_VERIFY(!tray.pickerBusy());
            QCOMPARE(tray.pickerModel()->rowCount(), 3);
            const auto item = tray.pickerModel()->index(2, 0);
            QCOMPARE(item.data(BrowserModel::Row).toMap()["id"].toString(), "net_unique_42");
        }
        QVERIFY(Controller::formatBrowser(rows, {{"query", "private value"}}, {}).isEmpty());
        QVERIFY(Controller::formatBrowser(rows, {{"query", "connected 42"}}, {}).isEmpty());
        tray.searchPicker("private value");
        QTRY_VERIFY(!tray.pickerBusy());
        QCOMPARE(tray.pickerModel()->rowCount(), 0);
    }

    void sensorBrowserFilteredSharingUsesDisplayedDevices() {
        if (Architecture::arm64)
            QSKIP("iCUE is unavailable in native ARM64 WHAT.");
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.setBrowserVisible(false);
        local.icueTimer.stop();
        local.settings.setValue("modules/icue/enabled", true);
        QJsonArray devices;
        for (const auto &id : {"left", "right"})
            devices.append(QJsonObject{{"id", id}, {"model", "Twin"}, {"channels", 1}});
        local.acceptIcue({{"connected", true}, {"devices", devices}});
        local.selectSensors("none");
        local.collapseCategories(false);
        local.setBrowserFilters("lighting channels", "icue", false, false);
        QStringList ids, names;
        for (const auto &value : local.browser()) {
            const auto reading = value.toMap();
            if (reading["id"].toString().endsWith("_channels")) {
                ids << reading["id"].toString();
                names << reading["deviceName"].toString();
            }
        }
        QCOMPARE(ids.size(), 2);
        QVERIFY(names.first() != names.last());
        local.setBrowserFilters(names.first() + " lighting channels", "icue", false, false);
        QCOMPARE(local.browser().size(), 2);
        local.collapseCategories(true);
        local.selectFiltered(true);
        QVERIFY(local.selected.contains(ids.first()));
        QVERIFY(!local.selected.contains(ids.last()));
        local.selectFiltered(false);
        QVERIFY(!local.selected.contains(ids.first()));
        const auto tray = SensorTrayManager::indexReadings(local.captureBrowserInput(true)().rows);
        for (int n = 0; n < ids.size(); ++n)
            QCOMPARE(tray.value(ids[n]).value("group").toString(), names[n]);
    }

    void sensorDetailsSuspendWhenHidden() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.sampleTimer.stop();
        local.setBrowserVisible(false);
        auto reading = row("win_details_fixture", 42);
        reading["name"] = "DetailFixture";
        reading["group"] = "Only";
        local.mergeReadings("windows", {reading});
        local.collapseCategories(false);
        local.setBrowserFilters("DetailFixture", "windows", false, false);
        local.setBrowserVisible(true);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&local)}});
        engine.loadData(R"(
            import QtQuick
            import "qrc:/qml/pages"
            Window {
                id: root
                required property var controller
                width: 1080; height: 720
                SensorsPage { anchors.fill: parent; controller: root.controller }
            }
        )");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *page = window->findChild<QObject *>("sensorsPage");
        QVERIFY(page);
        QTRY_VERIFY(page->property("ready").toBool());
        QTRY_COMPARE(local.browserModel.rowCount(), 2);
        page->setProperty("expandedId", "win_details_fixture");
        QTRY_COMPARE(local.haEntity()["reading"].toString(), "win_details_fixture");
        page->setProperty("active", false);
        QTRY_VERIFY(local.haEntity()["reading"].toString().isEmpty());
        page->setProperty("active", true);
        QTRY_COMPARE(local.haEntity()["reading"].toString(), "win_details_fixture");
        local.setCategoryCollapsed("windows / Only", true);
        QTRY_COMPARE(local.browserModel.rowCount(), 1);
        QTRY_VERIFY(local.haEntity()["reading"].toString().isEmpty());
        QTRY_VERIFY(page->property("expandedId").toString().isEmpty());
    }

    void sensorBrowserControlEntityKeys() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        const auto keysFor = [&](const QVariantMap &reading) {
            local.requestHaEntity(reading);
            QStringList keys;
            QMetaObject::invokeMethod(local.server.worker, [&] { keys = local.server.worker->lookupKeys; },
                                      Qt::BlockingQueuedConnection);
            return keys;
        };
        const auto display = keysFor({{"id", "display_control_left"}, {"control", "display"},
                                      {"monitor", "left"}});
        for (const auto *suffix : {"arrangement", "left_mode", "left_primary", "layout", "keep", "revert"})
            QVERIFY2(display.contains(QString("windows_displays_") + suffix), suffix);
        QVERIFY(!display.contains("windows_displays_right_primary"));
        const auto monitor = keysFor({{"id", "ddc_control_left"}, {"control", "ddc"}, {"monitor", "left"}});
        for (const auto *suffix : {"brightness", "contrast", "input"})
            QVERIFY2(monitor.contains(QString("windows_displays_left_") + suffix), suffix);
        const auto brightness = keysFor({{"id", "win_display_left_brightness"}, {"ddc", true}});
        QVERIFY(brightness.contains("win_display_left_brightness"));
        QVERIFY(brightness.contains("windows_displays_left_brightness"));
        QVERIFY(!brightness.contains("windows_displays_left_contrast"));
        QVERIFY(keysFor({{"id", "voicemeeter_strip_1_gain"}}).contains("voicemeeter_control_strip_1_gain"));
        QCOMPARE(keysFor({{"id", "voicemeeter_strip_1_level"}}).size(), 1);
        QVERIFY(keysFor({{"id", "app_logging_enabled"}}).contains("app_logging"));
        QVERIFY(keysFor({{"id", "app_normal_interval"}}).contains("app_publish_interval"));
        QVERIFY(!keysFor({{"id", "app_high_interval"}}).contains("app_publish_interval"));
        const auto wallpaper = keysFor({{"id", "wallpaper_controls"}, {"control", "wallpaper"}});
        for (const auto *suffix : {"status", "current", "pause", "play", "stop", "mute", "unmute",
                                    "nextWallpaper", "hideIcons", "showIcons"})
            QVERIFY2(wallpaper.contains(QString("wallpaper_engine_") + suffix), suffix);
        QVERIFY(wallpaper.size() <= 16);
        const QMap<QString, QString> lighting{{"effect", "effect"}, {"Speed", "speed"},
                                             {"Direction", "direction"}, {"Rotation", "rotation"},
                                             {"RandomColor", "randomcolor"}, {"Color1", "effect"},
                                             {"Color2", "colour_2"}};
        for (auto it = lighting.cbegin(); it != lighting.cend(); ++it) {
            const auto keys = keysFor({{"id", "icue_lighting_control_" + it.key()}});
            QVERIFY2(keys.contains("icue_lighting_" + it.value()), qPrintable(it.key()));
            if (it.key() == "effect")
                QVERIFY(keys.contains("icue_lighting_stop"));
        }
        const QString longId(512, 'x');
        local.setBrowserFilters(longId, "all", false, false);
        QCOMPARE(local.browserFilters()["query"].toString(), longId);
        QCOMPARE(keysFor({{"id", longId}}), QStringList{longId});
        QCOMPARE(keysFor({{"id", longId}, {"control", "ddc"}, {"monitor", longId}}), QStringList{longId});
        QVERIFY(keysFor({{"id", longId + "x"}}).isEmpty());
        QVERIFY(keysFor({}).isEmpty());
    }

    void sensorBrowserValueTypeChanges() {
        BrowserModel model;
        QVariantMap item{{"id", "live"}, {"value", 1}, {"available", true}};
        model.replace({item});
        QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
        // QVariant compares some strings, numbers and booleans as equal. QML
        // formats them differently and must receive the new value and type.
        item["value"] = QStringLiteral("01");
        model.update({item});
        QCOMPARE(model.data(model.index(0), BrowserModel::Value).typeId(), int(QMetaType::QString));
        QCOMPARE(model.data(model.index(0), BrowserModel::Value).toString(), QStringLiteral("01"));
        QCOMPARE(changes.size(), 1);
        QVERIFY(qvariant_cast<QList<int>>(changes.takeFirst().at(2)).contains(BrowserModel::Value));
        item["value"] = 1;
        model.update({QVariantMap{{"id", "new"}}, item});
        QCOMPARE(model.data(model.index(1), BrowserModel::Value).typeId(), int(QMetaType::Int));
        QCOMPARE(changes.size(), 1);
    }

    void delayedFilterSaveCannotOverwriteNextSession() {
        QTemporaryDir dir;
        const auto path = SettingsStore::profilePath(dir.path(), true);
        const auto started = std::make_shared<QSemaphore>();
        const auto release = std::make_shared<QSemaphore>();
        const auto stopped = std::make_shared<bool>(false);
        {
            Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
            local.stopService();
            local.setBrowserVisible(false);
            local.settingsFlushTimer.stop();
            QTRY_VERIFY(!local.settingsFlushJob.isRunning());
            local.settingsFlushJob.notifyWhenStopped(this, [stopped] { *stopped = true; });
            // Keep the first save queued past the worker's bounded shutdown wait.
            local.settingsFlushJob.post([started, release] {
                started->release();
                release->tryAcquire(1, 6000);
            });
            QVERIFY(started->tryAcquire(1, 2000));
            local.setBrowserFilters("first query", "hwinfo", true, false);
            local.flushSettingsAsync();
            QVERIFY(local.settingsFlushJob.isRunning());
            local.setBrowserFilters("final query", "icue", false, true, true);
        }
        QSettings next(path, SettingsStore::format());
        next.sync();
        const auto onOpen = next.value("browser/source").toString();
        next.setValue("browser/source", "windows");
        next.sync();
        release->release();
        QTRY_VERIFY_WITH_TIMEOUT(*stopped, 8000);
        next.sync();
        QCOMPARE(onOpen, QStringLiteral("icue"));
        QCOMPARE(next.value("browser/source").toString(), QStringLiteral("windows"));
        QVERIFY(next.value("browser/favourites").toBool());
        QVERIFY(next.value("browser/unshared").toBool());
        QVERIFY(!next.value("browser/selected").toBool());
        QVERIFY(!next.contains("browser/query"));
    }

    void sensorControlSummaries() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.sampleTimer.stop();
        local.setBrowserVisible(false);
        QTRY_VERIFY(!local.browserJob.isRunning() && !local.browserSearchJob.isRunning());

        // The SDK can report LED identities without colours. Cooling, EQ and DPI
        // allow preset changes but never report which preset is in use.
        const QJsonObject led{{"id", 12}, {"rgb", QJsonValue::Null}};
        const QJsonObject device{{"id", "keyboard"}, {"model", "Keyboard"}, {"leds", QJsonArray{led}}};
        const QJsonObject preset{{"id", "cooling"}, {"name", "Apply cooling preset"}, {"device", "AIO"},
            {"current", QJsonValue::Null}, {"options", QJsonArray{QJsonObject{{"id", "q"}, {"name", "Quiet"}}}}};
        const QJsonObject lighting{{"available", true}, {"effect", QJsonValue::Null},
            {"effects", QJsonArray{QJsonObject{{"id", "static"}, {"name", "Static"}}}}};
        const auto icueRows = [&](bool direct, bool automation) {
            return Controller::makeIcueBrowserRows({},
                {{"devices", QJsonArray{device}}, {"control_enabled", direct}}, true, true,
                {{"enabled", true}, {"connected", true}, {"control_enabled", automation},
                 {"lighting", lighting}, {"controls", QJsonArray{preset}}}, {});
        };
        QString colourId;
        for (bool shareDirect : {false, true}) {
            for (const auto &entry : icueRows(shareDirect, !shareDirect)) {
                const auto row = entry.toMap();
                QCOMPARE(row["enabled"].toBool(), row["icueAutomation"].toBool() ? !shareDirect : shareDirect);
                QCOMPARE(row["cloudAllowed"].toBool(), row["enabled"].toBool());
                if (row["control"] == "rgb")
                    colourId = row["id"].toString();
            }
        }
        QVERIFY(!colourId.isEmpty());
        auto rows = icueRows(false, false);
        const auto addMixer = [&](QString id, QString kind, QVariant value, bool available) {
            const QVariantMap control{{"id", id}, {"name", id}, {"available", available}, {"kind", kind},
                                      {"value", value}, {"options", QStringList{"A", "B"}}};
            rows.append(QVariantMap{{"id", id}, {"name", id}, {"source", "beacn"}, {"control", "beacn"},
                                    {"beacn", control}, {"controlOnly", true}, {"available", available},
                                    {"enabled", true}, {"cloudAllowed", false}});
        };
        addMixer("volume", "number", 0, true);
        addMixer("mute", "switch", false, true);
        addMixer("selector", "select", QString(), true);
        addMixer("offline", "number", 22, false);
        rows.append(QVariantMap{{"id", "monitor"}, {"name", "Monitor settings"}, {"source", "windows"},
            {"control", "ddc"}, {"controlOnly", true}, {"value", "Brightness"}, {"busy", true}, {"available", false}});
        for (auto &entry : rows) {
            auto row = entry.toMap();
            row["header"] = false;
            entry = row;
        }
        local.browserModel.replace(rows);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&local)}});
        engine.loadData(R"(
            import QtQuick
            import "qrc:/qml/pages"
            Window { id: root; required property var controller; width: 1200; height: 800
                SensorsPage { anchors.fill: parent; controller: root.controller }
            }
        )");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto text = [&](const QString &id) {
            auto *button = visualItem(window->contentItem(), "expand_" + id);
            auto *label = button ? visualItem(button->parentItem(), "readingDisplayValue") : nullptr;
            return label ? label->property("text").toString() : QString{};
        };
        QTRY_COMPARE(text("icue_lighting_control_effect"), QStringLiteral("No override"));
        QTRY_COMPARE(text("icue_auto_cooling"), QStringLiteral("Choose preset…"));
        QTRY_COMPARE(text(colourId), QStringLiteral("Set colour…"));
        QTRY_COMPARE(text("volume"), QStringLiteral("0"));
        QTRY_COMPARE(text("mute"), QStringLiteral("Off"));
        QTRY_COMPARE(text("selector"), QStringLiteral("Choose…"));
        QTRY_COMPARE(text("offline"), QStringLiteral("Unavailable"));
        QTRY_COMPARE(text("monitor"), QStringLiteral("Updating…"));
        const auto access = [&](const QString &id, const QString &badge) {
            auto *toggle = visualItem(window->contentItem(), "expand_" + id);
            auto *item = toggle ? visualItem(toggle->parentItem(), badge) : nullptr;
            return item && item->isVisible() ? item->property("text").toString() : QString{};
        };
        QTRY_COMPARE(access("volume", "beacnLocalAccess"), QStringLiteral("On"));
        QTRY_COMPARE(access("volume", "beacnCloudAccess"), QStringLiteral("Off"));
        QTRY_COMPARE(access("icue_auto_cooling", "icueLocalAccess"), QStringLiteral("Off"));
        QTRY_COMPARE(access("icue_auto_cooling", "icueCloudAccess"), QStringLiteral("Off"));
        for (auto &entry : rows) {
            auto item = entry.toMap();
            if (item["id"] == "volume") {
                item["cloudAllowed"] = true;
                entry = item;
            }
        }
        local.browserModel.update(rows);
        QTRY_COMPARE(access("volume", "beacnCloudAccess"), QStringLiteral("On"));
        auto *page = window->findChild<QObject *>("sensorsPage");
        QVERIFY(page);
        const auto editorLabel = [&](const QString &name) {
            auto *item = visualItem(window->contentItem(), name);
            return item && item->isVisible() && item->isEnabled()
                ? item->property("displayText").toString() : QString{};
        };
        page->setProperty("expandedId", "icue_auto_cooling");
        QTRY_COMPARE(editorLabel("automationPreset_cooling"), QStringLiteral("Choose preset…"));
        page->setProperty("expandedId", "icue_lighting_control_effect");
        QTRY_COMPARE(editorLabel("lightingChoice_effect"), QStringLiteral("No override"));
        page->setProperty("expandedId", QString{});
        auto monitor = rows.last().toMap();
        monitor["busy"] = false;
        monitor["pending"] = true;
        rows.last() = monitor;
        local.browserModel.update(rows);
        QTRY_COMPARE(text("monitor"), QStringLiteral("Review display change"));
        monitor["pending"] = false;
        monitor["available"] = true;
        rows.last() = monitor;
        for (auto &entry : rows) {
            auto row = entry.toMap();
            if (row["id"] == colourId) {
                row["value"] = "#000000";
                entry = row;
            }
        }
        local.browserModel.update(rows);
        QTRY_COMPARE(text("monitor"), QStringLiteral("Brightness"));
        QTRY_COMPARE(text(colourId), QStringLiteral("#000000"));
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
