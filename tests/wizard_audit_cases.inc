    void wizardDiscoveryIgnoresCompanionProducts() {
        using SoftwareVersions::matchesInstalledProduct;
        QVERIFY(matchesInstalledProduct("BEACN 1.4.5.1", "BEACN"));
        QVERIFY(matchesInstalledProduct("Core Temp 1.18.1", "Core Temp"));
        QVERIFY(matchesInstalledProduct("HWiNFO64 Version 8.00", "HWiNFO"));
        QVERIFY(matchesInstalledProduct("HWiNFO ARM64", "HWiNFO"));
        QVERIFY(matchesInstalledProduct("Corsair iCUE5 Software", "CORSAIR iCUE"));
        QVERIFY(!matchesInstalledProduct("BEACN USB Audio Driver 6.16", "BEACN"));
        QVERIFY(!matchesInstalledProduct("Core Temp Gadget", "Core Temp"));
        QVERIFY(!matchesInstalledProduct("HWiNFO64 Plug-in", "HWiNFO"));
        QVERIFY(!matchesInstalledProduct("CORSAIR iCUE Plugin for Stream Deck", "CORSAIR iCUE"));
        QVERIFY(matchesInstalledProduct("NVIDIA Graphics Driver 580.00", "NVIDIA Graphics Driver"));
    }

    void wizardModuleDetectionFollowsConfiguration() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardModules.qml"));
        QStringList features{"hwinfo"};
        if (!Architecture::arm64) features += QStringList{"coretemp", "beacn", "icue"};
        std::unique_ptr<QQuickItem> page(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"features", features}, {"selectedHome", QString()}})));
        QVERIFY2(page, qPrintable(component.errorString()));
        QTRY_VERIFY(!local.wizardScanning);
        auto *heading = visualItem(page.get(), "wizardDetection");
        auto *hint = visualItem(page.get(), "wizardModuleGuidance");
        QVERIFY(heading && hint);
        const auto title = [heading] { return heading->property("text").toString(); };
        const auto guidance = [hint] { return hint->property("text").toString(); };
        const auto refresh = [&] {
            local.uiInfoValid = false;
            emit local.uiChanged();
        };
        local.wizardDiscovery = {
            {"hwinfo", QVariantMap{{"sharing", true}}}, {"coretemp", QVariantMap{{"sharing", true}}},
            {"beacn", QVariantMap{{"running", true}, {"version", "1.4.5.1"}, {"audioMode", true}}},
            {"icue", QVariantMap{{"running", true}}}};
        local.settings.setValue("sources/hwinfo", false);
        refresh();
        emit local.wizardDiscoveryChanged();
        QCOMPARE(title(), QString("Shared memory detected"));
        QVERIFY(guidance().contains("no current readings"));
        if (Architecture::arm64) return;

        page->setProperty("index", 1);
        QCOMPARE(title(), QString("Shared memory detected"));
        QVERIFY(guidance().contains("no current readings"));
        page->setProperty("index", 2);
        QVERIFY(title().contains("1.4.5.1"));
        QVERIFY(guidance().contains("App-only controls"));
        local.settings.setValue("modules/beacn/exe", "fixture/BEACN.exe");
        refresh();
        QVERIFY(!title().contains("1.4.5.1"));
        QVERIFY(!guidance().contains("App-only controls"));
        local.settings.setValue("modules/beacn/enabled", true);
        local.beacnData = {{"ready", true}, {"installation", QVariantMap{{"appVersion", "1.4.2.25"}}}};
        refresh();
        QVERIFY(title().contains("1.4.2.25"));
        QVERIFY(guidance().contains("receiving data"));

        local.settings.setValue("modules/icue/enabled", true);
        local.settings.setValue("modules/icue/direct", true);
        local.settings.setValue("modules/icue/automation", true);
        local.icueClock.start();
        local.icueData = {{"connected", true}};
        refresh();
        page->setProperty("index", 3);
        QCOMPARE(title(), QString("Partly connected"));
        QVERIFY(guidance().contains("Check the status of Profiles"));
        local.automationClock.start();
        local.automationData = {{"connected", true}};
        refresh();
        QCOMPARE(title(), QString("Connected"));
        local.icueClock.invalidate();
        refresh();
        QCOMPARE(title(), QString("Partly connected"));
        QVERIFY(guidance().contains("SDK settings"));
        local.settings.setValue("modules/icue/direct", false);
        refresh();
        QCOMPARE(title(), QString("Connected"));
        local.settings.setValue("modules/icue/automation", false);
        refresh();
        QCOMPARE(title(), QString("Not configured"));
        local.settings.setValue("modules/icue/enabled", false);
        refresh();
        QCOMPARE(title(), QString("Running"));
    }

    void wizardDiscoveryAndShortlist() {
        QTemporaryDir dir;
        QFile config(dir.filePath("user.ini"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("[OBSWebSocket]\nServerPort=4499\nServerEnabled=false\nAuthRequired=true\nServerPassword=fixture-secret\n");
        config.close();
        const auto probe = SoftwareVersions::obsWebSocketSettings(dir.path());
        QCOMPARE(probe.size(), 3);
        QCOMPARE(probe["port"].toInt(), 4499);
        QVERIFY(!probe["server"].toBool() && probe["auth"].toBool());
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        // Keep independent first-sample and auto-drive defaults out of this
        // fixture. Those deliberately select Windows readings in the background.
        ++local.collectionGeneration;
        local.settings.setValue("sensor_selection_restored", true);
        local.settings.setValue("sources/auto_drives", false);
        local.settings.setValue("sources/hwinfo", true);
        local.settings.setValue("modules/obs/enabled", true);
        local.selected = {"manual"};
        const auto add = [&](QString id, QString label, QString unit = "%", QString source = "hwinfo") {
            local.catalog.insert(id, {{"id", id}, {"source", source}, {"kind", "number"},
                {"name", label}, {"unit", unit}, {"value", 42}, {"available", true}, {"group", "PC"}});
        };
        for (int i = 0; i < 3000; ++i) add(QString("channel_%1").arg(i), QString("Core %1 load").arg(i));
        add("temp", "CPU Package", "°C");
        add("temp2", "Core Max", "°C");
        add("limit", "CPU Package Power Limit", "W");
        add("bytes", "CPU Package", "B");
        QCOMPARE(Controller::hardwareSuggestion("CPU Package", "B"), -1);
        QCOMPARE(Controller::hardwareSuggestion("CPU Package", "F"), 0);
        QCOMPARE(Controller::hardwareSuggestion("CPU Package Temperature", "°F"), 0);
        QCOMPARE(Controller::hardwareSuggestion("CPU Package", "W"), 60);
        QCOMPARE(Controller::hardwareSuggestion("Core Max", "MHz"), -1);
        QCOMPARE(Controller::hardwareSuggestion("GPU Temperature", "V"), -1);
        QCOMPARE(Controller::hardwareSuggestion("GPU Hot Spot", "°C"), 21);
        QCOMPARE(Controller::hardwareSuggestion("Total CPU Usage", "rpm"), -1);
        QCOMPARE(Controller::hardwareSuggestion("GPU Core Load", " % "), 30);
        add("cpu", "Total CPU Usage");
        add("gpu", "GPU Core Load");
        add("gpu_t", "GPU Temperature", "°C");
        add("ram", "Physical Memory Load");
        add("obs_fps", "Frame rate", "fps", "obs");
        add("obs_scene", "Scene", "", "obs");
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        const auto shortlist = local.wizardSuggestions["hwinfo"].toList();
        QStringList ids;
        for (const auto &v : shortlist) ids.append(v.toMap()["id"].toString());
        QCOMPARE(ids, QStringList({"temp", "cpu", "gpu_t", "gpu", "ram"}));
        QCOMPARE(local.wizardSuggestions["obs"].toList().size(), 1);
        QCOMPARE(local.selected, QSet<QString>({"manual"}));
        local.shareWizardSuggestions(ids + QStringList{"obs_scene", "not_real"}, true);
        QCOMPARE(local.selected.size(), 6);
        local.shareWizardSuggestions({"ram"}, false);
        QVERIFY(local.selected.contains("manual") && !local.selected.contains("ram"));
        // The review still says LAN. A newer saved choice must be shown
        // before a second click can authorise cloud sharing.
        local.publishingPolicies["ram"] = QJsonObject{{"scope", 3}};
        local.shareWizardSuggestions({"ram"}, true);
        QVERIFY(!local.selected.contains("ram"));
        QCOMPARE(local.wizardSuggestions["hwinfo"].toList().last().toMap()["scope"].toInt(), 3);
        local.shareWizardSuggestions({"ram"}, true);
        QVERIFY(local.selected.contains("ram"));
        local.shareWizardSuggestions({"ram"}, false);
        // Reusing a slot for a different measurement must invalidate the review
        // even if the module, ID and publishing policy all remain the same.
        local.catalog["ram"]["group"] = "Replacement PC";
        local.shareWizardSuggestions({"ram"}, true);
        QVERIFY(!local.selected.contains("ram"));
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(local.wizardSuggestions["hwinfo"].toList().last().toMap()["group"].toString(), "Replacement PC");
        local.settings.setValue("sources/hwinfo", false);
        local.shareWizardSuggestions({"ram"}, true);
        QVERIFY(!local.selected.contains("ram"));
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QVERIFY(!local.wizardSuggestions.contains("hwinfo"));
        // Recommendations saved by an old release may include power limits
        // and no longer connected hardware. A manual selection is unchanged
        // until the user explicitly asks for the recommended list.
        local.settings.setValue("sources/hwinfo", true);
        local.catalog["limit"]["recommended"] = true;
        local.catalog["temp"]["recommended"] = true;
        local.reportedReadingIds["hwinfo"] = {"temp2","limit"};
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QVERIFY(local.selected.contains("manual"));
        const auto current = local.wizardSuggestions["hwinfo"].toList();
        QCOMPARE(current.size(), 1);
        QCOMPARE(current.first().toMap()["id"].toString(), "temp2");
        local.selectSensors("recommended");
        QVERIFY(local.selected.contains("temp2"));
        QVERIFY(!local.selected.contains("temp") && !local.selected.contains("limit"));
    }

    void wizardIgnoresRetiredHardwareDuringScan() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        ++local.collectionGeneration;
        local.settings.setValue("sensor_selection_restored", true);
        local.settings.setValue("sources/auto_drives", false);
        local.settings.setValue("sources/hwinfo", true);
        local.selected = {"manual"};
        const auto temperature = [](const QString &id) {
            return QJsonObject{{"id", id}, {"name", "CPU Package"}, {"unit", "°C"},
                               {"value", 42}, {"group", "CPU"}};
        };
        local.mergeReadings("hwinfo", QJsonArray{temperature("removed")});
        const auto ids = [&] {
            QStringList result;
            for (const auto &entry : local.wizardSuggestions.value("hwinfo").toList())
                result.append(entry.toMap().value("id").toString());
            return result;
        };
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids(), QStringList{"removed"});
        // The old hardware remains in the catalogue to preserve saved layouts.
        // It can disappear after the page renders but before the user clicks.
        local.refreshWizardSuggestions();
        local.mergeReadings("hwinfo", QJsonArray{temperature("new_cpu")});
        QVERIFY(local.catalog.contains("removed"));
        local.shareWizardSuggestions({"removed"}, true);
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(local.selected, QSet<QString>{"manual"});
        QCOMPARE(ids(), QStringList{"new_cpu"});
        // Several requests while a scan is pending must include the latest reading.
        local.refreshWizardSuggestions();
        local.mergeReadings("hwinfo", QJsonArray{temperature("last_cpu")});
        for (int i = 0; i < 5; ++i)
            local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids(), QStringList{"last_cpu"});
        local.shareWizardSuggestions(ids(), true);
        QVERIFY(local.selected.contains("last_cpu"));
        QVERIFY(local.selected.contains("manual"));
        local.mergeReadings("hwinfo", QJsonArray{temperature("replacement")});
        local.shareWizardSuggestions(ids(), false);
        QCOMPARE(local.selected, QSet<QString>{"manual"});
    }

    void wizardFiltersRetiredModuleSuggestions() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        ++local.collectionGeneration;
        local.settings.setValue("sensor_selection_restored", true);
        local.settings.setValue("sources/auto_drives", false);
        local.settings.setValue("modules/obs/enabled", true);
        const QSet<QString> original{"manual", "obs_render_skipped"};
        local.selected = original;
        const auto reading = [](const QString &id, const QString &name, const QString &unit) {
            return QJsonObject{{"id",id},{"name",name},{"unit",unit},{"kind","number"},
                               {"group","Fixture"},{"value",42},{"available",true}};
        };
        const auto ids = [&](const QString &source) {
            QStringList result;
            for (const auto &entry : local.wizardSuggestions.value(source).toList())
                result.append(entry.toMap()["id"].toString());
            return result;
        };
        const auto fps = reading("obs_fps", "Frame rate", "fps");
        const auto skipped = reading("obs_render_skipped", "Skipped", "");
        local.mergeReadings("obs", QJsonArray{fps, skipped});
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids("obs"), QStringList({"obs_fps", "obs_render_skipped"}));

        // A nonempty replacement arrives during the scan and before the click.
        // Both retired readings remain in the catalogue for manual selection.
        local.refreshWizardSuggestions();
        local.mergeReadings("obs", QJsonArray{reading("obs_other", "Other", "")});
        local.shareWizardSuggestions({"obs_fps"}, true);
        QTRY_VERIFY(!local.wizardReading);
        QVERIFY(ids("obs").isEmpty());
        QVERIFY(local.catalog.contains("obs_fps") && local.catalog.contains("obs_render_skipped"));
        QCOMPARE(local.selected, original);

        // Two devices with the same ranking and no live values must not let
        // the alphabetically earlier, retired sensor displace its replacement.
        const QString source = Architecture::arm64 ? "hwinfo" : "nvidia";
        const QString setting = Architecture::arm64 ? "sources/hwinfo" : "modules/nvidia/enabled";
        const QString name = Architecture::arm64 ? "CPU Package" : "GPU temperature";
        const QString oldId = source + "_a_temperature", currentId = source + "_z_temperature";
        const auto current = reading(currentId, name, "F");
        local.settings.setValue(setting, true);
        local.mergeReadings(source, QJsonArray{reading(oldId, name, "F")});
        local.mergeReadings(source, QJsonArray{current});
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids(source), QStringList{currentId});
        // An empty hardware poll means disconnected. Only the latest device
        // remains available for offline setup, even across repeated polls.
        local.mergeReadings(source, {});
        local.mergeReadings(source, {});
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids(source), QStringList{currentId});
        QVERIFY(!local.wizardSuggestions.value(source).toList().first().toMap()["available"].toBool());
        local.settings.setValue(setting, false);
        local.mergeReadings(source, {});
        local.settings.setValue(setting, true);
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QVERIFY(ids(source).isEmpty());
        local.mergeReadings(source, QJsonArray{current});
        local.refreshWizardSuggestions();
        QTRY_VERIFY(!local.wizardReading);
        QCOMPARE(ids(source), QStringList{currentId});
        QCOMPARE(local.selected, original);
    }

    void recommendedSensorsExcludeReplacedHardware() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        ++local.collectionGeneration;
        local.settings.setValue("sensor_selection_restored", true);
        local.settings.setValue("sources/auto_drives", false);
        local.settings.setValue("sources/hwinfo", true);
        if (!Architecture::arm64)
            local.settings.setValue("modules/nvidia/enabled", true);
        const auto temperature = [](const QString &id, const QString &name) {
            return QJsonObject{{"id", id}, {"name", name}, {"unit", "°C"}, {"kind", "number"},
                               {"group", "Fixture"}, {"value", 42}, {"available", true}, {"recommended", true}};
        };
        QStringList sources{"hwinfo"};
        if (!Architecture::arm64)
            sources.prepend("nvidia");
        for (const QString &source : sources) {
            const QString name = source == "nvidia" ? "GPU temperature" : "CPU Package";
            const QString oldId = source + "_a_temperature", newId = source + "_z_temperature";
            local.mergeReadings(source, {temperature(oldId, name)});
            local.mergeReadings(source, {temperature(newId, name)});
            QVERIFY(local.catalog.contains(oldId));
            for (const bool disconnected : {false, true}) {
                if (disconnected) {
                    local.mergeReadings(source, {});
                    local.mergeReadings(source, {});
                }
                // A historical reading can still be explicitly selected. Replacing
                // the selection with recommendations should keep only its successor.
                local.setSensorEnabled(oldId, true);
                QVERIFY(local.selected.contains(oldId));
                local.selectSensors("recommended");
                QVERIFY(!local.selected.contains(oldId));
                QVERIFY(local.selected.contains(newId));
                const auto saved = local.settings.value("selected").toStringList();
                QVERIFY(!saved.contains(oldId));
                QVERIFY(saved.contains(newId));
            }
        }
    }

    void wizardRefreshDoesNotShareReplacement() {
        QQmlApplicationEngine engine;
        engine.loadData(R"QML(
            import QtQuick
            import QtQuick.Window
            import "qrc:/qml/pages"
            Window {
                width: 860; height: 440; visible: true
                id: fixture
                property string reading: "gpu1"
                property string device: "GPU"
                property string shared: ""
                QtObject {
                    id: fake
                    property var info: ({hwinfoEnabled:true})
                    property bool wizardReading: false
                    property var wizardSuggestions: ({hwinfo:[{id:fixture.reading, label:"GPU temperature",
                        selected:false, scope:1, unit:"°C", available:true, group:fixture.device}]})
                    signal sensorsChanged()
                    function refreshWizardSuggestions() {}
                    function shareWizardSuggestions(ids, enabled) { fixture.shared = enabled ? ids.join() : "off" }
                }
                WizardSensors {
                    width: parent.width
                    controller: fake
                    features: ["hwinfo"]
                }
            }
        )QML", QUrl("qrc:/qml/suggestion-test.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        const auto check = [&](const char *name) {
            window->setProperty("reading", "gpu1");
            window->setProperty("shared", "");
            auto *item = visualItem(window->contentItem(),name);
            QVERIFY(item && item->isVisible());
            const auto center = item->mapToScene(item->boundingRect().center()).toPoint();
            QTest::mousePress(window, Qt::LeftButton, {}, center);
            QVERIFY(item->property("pressed").toBool());
            window->setProperty("reading", "gpu2");
            QTest::mouseRelease(window, Qt::LeftButton, {}, center);
            QVERIFY(window->property("shared").toString().isEmpty());
            QTest::mousePress(window, Qt::LeftButton, {}, center);
            window->setProperty("device",window->property("device") == "GPU" ? "iGPU" : "GPU");
            QTest::mouseRelease(window, Qt::LeftButton, {}, center);
            QVERIFY(window->property("shared").toString().isEmpty());
            QTest::mouseClick(window, Qt::LeftButton, {}, center);
            QCOMPARE(window->property("shared").toString(), "gpu2");
        };
        check("wizardShareSensor_gpu1");
        check("wizardShare_hwinfo");
        window->hide();
    }

    void wizardReviewFollowsTransport() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        // Discard real startup/shutdown notifications before driving the same signal
        // with synthetic states. A late "stopped" must not replace the fixture.
        QVERIFY(QObject::disconnect(local.server.worker, &NetworkWorker::installationState,
                                    &local.server, &NetworkService::installationState));
        QCoreApplication::sendPostedEvents(&local.server, QEvent::MetaCall);
        auto home = local.installations().first().toMap();
        const auto id = home["id"].toString();
        home["type"] = "mqtt";
        home["mqtt"] = QVariantMap{{"host", "127.0.0.1"}, {"port", 1}, {"tls", false}, {"scope", "local"},
                                   {"username", ""}, {"ca", ""}, {"certificate", ""}, {"key", ""}};
        QVERIFY(local.saveInstallation(home));
        // Supply the worker's status updates without opening a real broker or listener.
        local.settings.setValue("service_enabled", true);
        QVariantMap state{{"clients", 1}, {"activeType", "api"}, {"switching", true}};
        emit local.server.installationState(id, state);
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardReview.qml"));
        std::unique_ptr<QObject> review(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"dirty", false}, {"width", 800}}));
        QVERIFY2(review, qPrintable(component.errorString()));
        auto fields = [&] {
            QVariantMap result;
            const auto sections = engine.newQObject(review.get()).property("sections").toVariant().toList();
            for (const auto &value : sections) {
                const auto section = value.toMap();
                if (section["homeId"].toString() != id) continue;
                for (const auto &row : section["rows"].toList()) {
                    const auto pair = row.toList();
                    result.insert(pair.value(0).toString(), pair.value(1));
                }
            }
            return result;
        };
        QCOMPARE(fields()["Protocol"].toString(), QString("WHAT API"));
        QCOMPARE(fields()["Current status"].toString(), QString("Connected"));
        QCOMPARE(fields()["Checking connection"].toString(), QString("MQTT"));
        state["switching"] = false;
        state["switchError"] = "Kept API";
        emit local.server.installationState(id, state);
        emit local.server.installationTransportFailed(id, "mqtt", "api", "Kept API",
                                                      local.server.transportAttempt(id));
        QTRY_COMPARE(fields()["Connection change"].toString(), QString("Kept API"));
        QCOMPARE(fields()["Protocol"].toString(), QString("WHAT API"));
        QVERIFY(!fields().contains("Checking connection"));
        QVERIFY(!fields().contains("Broker"));

        QVERIFY(local.saveInstallation(home));
        state["switchError"] = "";
        state["switching"] = true;
        emit local.server.installationState(id, state);
        QTRY_COMPARE(fields()["Checking connection"].toString(), QString("MQTT"));
        state["activeType"] = "mqtt";
        state["switching"] = false;
        emit local.server.installationState(id, state);
        QTRY_COMPARE(fields()["Protocol"].toString(), QString("MQTT"));
        QVERIFY(fields().contains("Broker"));
        QVERIFY(!fields().contains("Checking connection"));
        QVERIFY(!fields().contains("Connection change"));
        state["clients"] = 0;
        emit local.server.installationState(id, state);
        QTRY_COMPARE(fields()["Current status"].toString(), QString("Offline"));
        QSignalSpy refreshed(review.get(), SIGNAL(sectionsChanged()));
        state["lastCommunication"] = 125;
        emit local.server.installationState(id, state);
        QCoreApplication::processEvents();
        QCOMPARE(refreshed.size(), 0);
    }

    void wizardReviewFollowsTraySharing() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopTrayConnection();
        local.settings.setValue("port", 0);
        local.startTrayConnection();
        QVERIFY(local.server.isListening());
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardReview.qml"));
        std::unique_ptr<QObject> review(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"dirty", false}, {"width", 800}}));
        QVERIFY2(review, qPrintable(component.errorString()));
        const auto sharing = [&] {
            const auto sections = engine.newQObject(review.get()).property("sections").toVariant().toList();
            for (const auto &row : sections.value(0).toMap().value("rows").toList()) {
                const auto pair = row.toList();
                if (pair.value(0).toString() == "Sharing") return pair.value(1).toString();
            }
            return QString{};
        };
        QCOMPARE(sharing(), QString("Running"));
        local.stopTrayConnection();
        QVERIFY(!local.server.isListening());
        QTRY_COMPARE(sharing(), QString("Stopped"));
        local.startTrayConnection();
        QVERIFY(local.server.isListening());
        QTRY_COMPARE(sharing(), QString("Running"));
    }

    void wizardFilmRespectsViewport() {
        QQmlEngine engine;
        QQuickWindow window;
        window.resize(800, 600);
        const QColor background("#123321");
        window.setColor(background);
        QQuickItem clip;
        clip.setParentItem(window.contentItem());
        clip.setClip(true);
        clip.setPosition({24, 92});
        clip.setSize({700, 360});
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardFilm.qml"));
        std::unique_ptr<QQuickItem> film(qobject_cast<QQuickItem *>(component.createWithInitialProperties(
            {{"desktop", false}, {"mqtt", false}, {"route", 2}, {"inViewport", false}})));
        QVERIFY2(film, qPrintable(component.errorString()));
        film->setParentItem(&clip);
        film->setPosition({32, 20});
        film->setSize({452, 267});
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for (int mode = 0; mode < 3; ++mode) {
            film->setProperty("desktop", mode == 1);
            film->setProperty("mqtt", mode == 2);
            film->setProperty("time", 0.8);
            for (const int height : {360, 94}) {
                clip.setHeight(height);
                QCoreApplication::processEvents();
                const auto frame = window.grabWindow();
                QVERIFY(!frame.isNull());
                const auto sample = [&](int x, int y) {
                    return frame.pixelColor(qRound(x * frame.width() / 800.), qRound(y * frame.height() / 600.));
                };
                // A software layer at 175% left the lower three quarters transparent.
                // Removing the layer alone let Shape paths render over the footer at 100%.
                int highlights = 0;
                for (int y = 120; y < 380; y += 3) {
                    for (int x = 70; x < 490; x += 3) {
                        const auto color = sample(x, y);
                        if (y > 92 + height + 2) {
                            QCOMPARE(color, background);
                        } else if (y < 92 + height - 2) {
                            QVERIFY(color.alpha() > 245 && color != background);
                            highlights += color.blue() > 130;
                        }
                    }
                }
                QVERIFY(highlights > 10);
            }
        }
    }

    void wizardRestoresExistingHomes() {
        QTemporaryDir dir;
        QVariantMap api, mqtt;
        QString first, second;
        {
            Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
            local.finishWizard();
            api = local.installations().first().toMap();
            first = api["id"].toString();
            api["name"] = "House";
            api["url"] = "https://home.example.invalid";
            api["allowLan"] = false;
            QVERIFY(local.saveInstallation(api));
            mqtt = api;
            mqtt.remove("id");
            mqtt["type"] = "mqtt";
            mqtt["enabled"] = false;
            mqtt["controls"] = false;
            mqtt["mqtt"] = QVariantMap{{"host", "broker.example.invalid"}, {"port", 1884}, {"scope", "local"},
                {"tls", false}, {"username", "user"}, {"ca", "ca.pem"}, {"certificate", "client.pem"}, {"key", "client.key"}};
            QVERIFY(local.saveInstallation(mqtt, "hidden-test-password"));
            second = local.installations().last().toMap()["id"].toString();
            QVERIFY(local.setDefaultInstallation(second));
        }
        // Start from the persisted profile with two identically named homes.
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        QCOMPARE(local.defaultInstallationId(), second);
        QQmlEngine engine;
        QQuickItem backdrop;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
        std::unique_ptr<QObject> page(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}}));
        QVERIFY2(page, qPrintable(component.errorString()));
        auto *root = qobject_cast<QQuickItem *>(page.get());
        QVERIFY(root);
        // A Loader may defer deletion of the previous editor until the next event loop.
        const auto field = [&](const char *name) { return visualItem(root, name); };
        const auto choose = [&](const char *name, int index) {
            auto *item = field(name);
            return item && item->setProperty("currentIndex", index) &&
                   QMetaObject::invokeMethod(item, "activated", Q_ARG(int, index));
        };
        QTRY_VERIFY(field("wizardBroker"));
        QCOMPARE(field("wizardHome")->property("currentIndex").toInt(), 1);
        QCOMPARE(field("wizardName")->property("text").toString(), QString("House"));
        QCOMPARE(field("wizardProtocol")->property("currentIndex").toInt(), 1);
        QCOMPARE(field("wizardRoute")->property("currentIndex").toInt(), 0);
        QCOMPARE(field("wizardBroker")->property("text").toString(), QString("broker.example.invalid"));
        QCOMPARE(field("wizardBrokerPort")->property("value").toInt(), 1884);
        QCOMPARE(field("wizardUsername")->property("text").toString(), QString("user"));
        QCOMPARE(field("wizardCa")->property("text").toString(), QString("ca.pem"));
        QCOMPARE(field("wizardCertificate")->property("text").toString(), QString("client.pem"));
        QCOMPARE(field("wizardKey")->property("text").toString(), QString("client.key"));
        QVERIFY(!field("wizardEnabled")->property("checked").toBool());
        QVERIFY(!field("wizardControls")->property("checked").toBool());
        QVERIFY(field("wizardPassword")->property("text").toString().isEmpty());
        QVERIFY(field("wizardPassword")->property("placeholderText").toString().contains("saved"));
        auto *testMqtt = field("wizardMqttTestButton");
        QVERIFY(testMqtt);
        field("wizardCa")->setProperty("text", "other-ca.pem");
        QVERIFY(testMqtt->property("text").toString().contains("saved password"));
        field("wizardCa")->setProperty("text", "ca.pem");
        QVERIFY(choose("wizardRoute", 1));
        QVERIFY(field("wizardTls")->property("checked").toBool());
        QVERIFY(!testMqtt->property("text").toString().contains("saved password"));
        QVERIFY(!field("wizardPassword")->property("placeholderText").toString().contains("saved"));
        QVERIFY(choose("wizardRoute", 0));
        QVERIFY(!field("wizardTls")->property("checked").toBool());
        // Enter Review before the normal UI refresh. The saved switch and both
        // disambiguated home labels must be current on the very first frame.
        const bool restart = !local.uiInfo()["sources"].toMap()["update_restart"].toBool();
        local.saveSources({{"update_restart", restart}});
        page->setProperty("step", 5);
        auto *review = field("wizardReview");
        QVERIFY(review);
        const auto sections = engine.newQObject(review).property("sections").toVariant().toList();
        QHash<QString,QString> titles;
        QVariant reported;
        for (const auto &value : sections) {
            const auto section = value.toMap();
            if (section.contains("homeId"))
                titles.insert(section["homeId"].toString(), section["title"].toString());
            for (const auto &entry : section["rows"].toList()) {
                const auto row = entry.toList();
                if (row.value(0).toString() == "Windows Update restart status") reported = row.value(1);
            }
        }
        QCOMPARE(reported, QVariant(restart));
        QCOMPARE(titles.size(), 2);
        for (const auto &value : local.installationConfiguration()) {
            const auto home = value.toMap();
            const auto label = home["displayName"].toString();
            QVERIFY(label != home["name"].toString());
            QVERIFY(titles.value(home["id"].toString()).startsWith(label));
        }
        page->setProperty("step", 0);
        field("wizardName")->setProperty("text", "Renamed");
        page->setProperty("step", 1);
        QVERIFY(choose("pairingInstallation", 0));
        QCOMPARE(page->property("installationId").toString(), second);
        QCOMPARE(page->property("pairingHomeId").toString(), first);
        QCOMPARE(engine.newQObject(page.get()).property("homeState").property("status").toString(),
                 local.installationStatus()[first].toMap()["status"].toString());
        // Pairing is unloaded on other steps. Returning must keep its own choice.
        page->setProperty("step", 2);
        QCoreApplication::processEvents();
        page->setProperty("step", 1);
        QTRY_VERIFY(field("pairingInstallation"));
        QTRY_COMPARE(field("pairingInstallation")->property("currentValue").toString(), first);
        QCOMPARE(page->property("pairingHomeId").toString(), first);
        QCOMPARE(page->property("installationId").toString(), second);
        page->setProperty("step", 0);
        QCOMPARE(field("wizardName")->property("text").toString(), QString("Renamed"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 1);
        QCOMPARE(page->property("pairingHomeId").toString(), second);
        QCOMPARE(local.installations().size(), 2);
        const auto saved = local.installations().last().toMap();
        QCOMPARE(saved["name"].toString(), QString("Renamed"));
        QVERIFY(saved["hasPassword"].toBool());
        QCOMPARE(saved["mqtt"], mqtt["mqtt"]);
        page->setProperty("step", 0);
        QTRY_VERIFY(field("wizardHome"));
        QVERIFY(choose("wizardHome", 0));
        QCOMPARE(page->property("installationId").toString(), first);
        QVERIFY(QMetaObject::invokeMethod(field("wizardNoConnection"), "clicked"));
        QCOMPARE(page->property("step").toInt(), 2);
        QVERIFY(QMetaObject::invokeMethod(field("wizardBack"), "clicked"));
        QTRY_VERIFY(field("wizardUrl"));
        QCOMPARE(field("wizardHome")->property("currentIndex").toInt(), 0);
        QCOMPARE(field("wizardUrl")->property("text").toString(), api["url"].toString());
        QCOMPARE(field("wizardRoute")->property("currentIndex").toInt(), 1);
        QCOMPARE(local.defaultInstallationId(), second);

        api["name"] = "Changed elsewhere";
        QVERIFY(local.saveInstallation(api));
        QTRY_COMPARE(field("wizardName")->property("text").toString(), api["name"].toString());
        field("wizardName")->setProperty("text", "My draft");
        QVERIFY(choose("wizardHome", 0));
        QCOMPARE(field("wizardName")->property("text").toString(), QString("My draft"));
        api["name"] = "Updated again";
        QVERIFY(local.saveInstallation(api));
        QCOMPARE(field("wizardName")->property("text").toString(), QString("My draft"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 0);
        QVERIFY(QMetaObject::invokeMethod(field("wizardReloadHome"), "clicked"));
        QCOMPARE(field("wizardName")->property("text").toString(), api["name"].toString());
        QVERIFY(local.deleteInstallation(first));
        QTRY_COMPARE(page->property("installationId").toString(), second);
        QCOMPARE(field("wizardName")->property("text").toString(), QString("Renamed"));
        QSignalSpy written(&local, &Controller::installationSaved);
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 1);
        QCOMPARE(written.count(), 0);
        QCOMPARE(local.installations().size(), 1);
    }

    void wizardGuardsHomeDrafts() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        auto home = local.installations().first().toMap();
        const auto originalId = home["id"].toString();
        home["type"] = "mqtt";
        home["mqtt"] = QVariantMap{{"host", "first.example.invalid"}, {"port", 8883},
                                  {"tls", true}, {"scope", "local"}, {"username", "fixture"},
                                  {"ca", ""}, {"certificate", ""}, {"key", ""}};
        QVERIFY(local.saveInstallation(home));
        home.remove("id");
        home["name"] = "Second";
        home["type"] = "api";
        home.remove("mqtt");
        QVERIFY(local.saveInstallation(home));
        const auto otherId = local.installations().last().toMap()["id"].toString();
        QVERIFY(local.setDefaultInstallation(originalId));
        QQmlEngine engine;
        QQuickItem backdrop;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
        std::unique_ptr<QQuickItem> page(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}})));
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto field = [&](const char *name) { return visualItem(page.get(), name); };
        const auto click = [&](const char *name) {
            auto *item = field(name);
            return item && QMetaObject::invokeMethod(item, "clicked");
        };
        auto *choice = field("wizardHome");
        auto *name = field("wizardName");
        auto *password = field("wizardPassword");
        QVERIFY(choice && name && password && field("wizardDiscard"));
        const auto switchHome = [&] {
            choice->setProperty("currentIndex", 1);
            return QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1));
        };
        QSignalSpy written(&local, &Controller::installationSaved);
        QSignalSpy left(page.get(), SIGNAL(leave(int)));
        QVERIFY(left.isValid());
        name->setProperty("text", "Unsaved name");
        QVERIFY(switchHome());
        QCOMPARE(choice->property("currentIndex").toInt(), 0);
        QCOMPARE(name->property("text").toString(), QString("Unsaved name"));
        QVERIFY(field("wizardDiscard")->isVisible());
        QVERIFY(click("wizardDiscard"));
        QCOMPARE(name->property("text").toString(), local.installations().first().toMap()["name"].toString());
        password->setProperty("text", "draft-password");
        QVERIFY(switchHome());
        QVERIFY(click("wizardSkip"));
        QVERIFY(click("wizardNoConnection"));
        QCOMPARE(left.count(), 0);
        QCOMPARE(page->property("step").toInt(), 0);
        QCOMPARE(page->property("installationId").toString(), originalId);
        QCOMPARE(password->property("text").toString(), QString("draft-password"));
        QVERIFY(click("wizardDiscard"));
        QVERIFY(switchHome());
        QCOMPARE(page->property("installationId").toString(), otherId);
        QCOMPARE(name->property("text").toString(), QString("Second"));
        QVERIFY(password->property("text").toString().isEmpty());
        QCOMPARE(local.defaultInstallationId(), originalId);
        QCOMPARE(written.count(), 0);
    }

    void wizardRejectsStaleBrokerPassword() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        auto home = local.installations().first().toMap();
        home["enabled"] = false;
        home["type"] = "mqtt";
        home["mqtt"] = QVariantMap{{"host","broker.example.invalid"},{"port",8883},
            {"tls",true},{"scope","local"},{"username","fixture"},{"ca",""},{"certificate",""},{"key",""}};
        QVERIFY2(local.saveInstallation(home,"original"),qPrintable(local.installationError()));
        home = local.installations().first().toMap();
        QVERIFY(home["hasPassword"].toBool());
        QQmlEngine engine;
        QQuickItem backdrop;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
        std::unique_ptr<QQuickItem> page(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}})));
        QVERIFY2(page, qPrintable(component.errorString()));
        auto *password = visualItem(page.get(), "wizardPassword");
        auto *reload = visualItem(page.get(), "wizardReloadHome");
        QVERIFY(password && reload);
        password->setProperty("text", "draft");
        page->setProperty("step", 1);
        // Re-saving the row alone must not discard a draft. A second editor
        // replacing the password, even with identical public fields, must.
        QVERIFY(local.saveInstallation(home));
        page->setProperty("step", 0);
        QVERIFY(!reload->isVisible());
        QCOMPARE(password->property("text").toString(),QString("draft"));
        page->setProperty("step", 1);
        QVERIFY(local.saveInstallation(home,"replacement"));
        QSignalSpy written(&local, &Controller::installationSaved);
        page->setProperty("step", 0);
        QVERIFY(reload->isVisible());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 0);
        QCOMPARE(written.count(),0);
        QVERIFY(QMetaObject::invokeMethod(reload,"clicked"));
        QVERIFY(!reload->isVisible());
        QVERIFY(password->property("text").toString().isEmpty());
        // A clean editor follows the new password automatically. An older
        // successful connection test must not survive that change.
        auto *test = visualItem(page.get(), "wizardMqttTest");
        QVERIFY(test && test->property("keepsPassword").toBool());
        test->setProperty("pending","old-request");
        test->setProperty("result","previous success");
        QVERIFY(local.saveInstallation(home,"changed-again"));
        QCOMPARE(written.count(),1);
        written.clear();
        emit local.connectionTestFinished("old-request",true,"late success");
        QVERIFY(test->property("pending").toString().isEmpty());
        QVERIFY(test->property("result").toString().isEmpty());
        QVERIFY(!reload->isVisible());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(),1);
        QCOMPARE(written.count(),0);
        const auto saved = local.settings.value("connections/installations").toList().first().toMap();
        QVERIFY(!saved.contains("brokerRevision"));
    }

    void wizardKeepsDraftAcrossHomeLabelChanges() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        auto first = local.installations().first().toMap();
        first["name"] = "Red";
        QVERIFY(local.saveInstallation(first));
        auto other = first;
        other.remove("id");
        other["name"] = "Blue";
        QVERIFY(local.saveInstallation(other));
        other = local.installations().last().toMap();
        const auto id = first["id"].toString();
        QVERIFY(local.setDefaultInstallation(id));
        QQmlEngine engine;
        QQuickItem backdrop;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
        std::unique_ptr<QQuickItem> page(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}})));
        QVERIFY2(page, qPrintable(component.errorString()));
        auto *name = visualItem(page.get(), "wizardName");
        auto *reload = visualItem(page.get(), "wizardReloadHome");
        QVERIFY(name && reload);
        QCOMPARE(name->property("text").toString(), QString("Red"));
        name->setProperty("text", "My draft");
        page->setProperty("step", 1);
        // Only the disambiguating display prefix on the first home changes.
        other["name"] = "Red";
        QVERIFY(local.saveInstallation(other));
        QVERIFY(local.installationConfiguration().first().toMap()["displayName"].toString() != "Red");
        QVERIFY(local.setDefaultInstallation(other["id"].toString()));
        page->setProperty("step", 0);
        QCOMPARE(page->property("installationId").toString(), id);
        QCOMPARE(name->property("text").toString(), QString("My draft"));
        QVERIFY(!reload->isVisible());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 1);
        first = local.installations().first().toMap();
        QCOMPARE(first["name"].toString(), QString("My draft"));
        QCOMPARE(local.installations().last().toMap()["name"].toString(), QString("Red"));

        // A real conflict blocks Save, then clears if the original settings return.
        page->setProperty("step", 0);
        name->setProperty("text", "Next draft");
        auto changed = first;
        changed["controls"] = !first["controls"].toBool();
        QVERIFY(local.saveInstallation(changed));
        QVERIFY(reload->isVisible());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 0);
        QVERIFY(local.saveInstallation(first));
        QVERIFY(!reload->isVisible());
        QCOMPARE(name->property("text").toString(), QString("Next draft"));
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(local.installations().first().toMap()["name"].toString(), QString("Next draft"));

        page->setProperty("step", 0);
        name->setProperty("text", "Removed home");
        QVERIFY(local.deleteInstallation(id));
        QVERIFY(reload->isVisible());
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 0);
        QCOMPARE(local.installations().size(), 1);
        QCOMPARE(local.installations().first().toMap()["name"].toString(), QString("Red"));
    }

    void wizardGuardsModuleDrafts() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        local.newWizardFeatures = {"obs", "haweb", "flux", "desktop"};
        QQmlEngine engine;
        QQuickItem backdrop;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
        std::unique_ptr<QQuickItem> page(qobject_cast<QQuickItem *>(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}})));
        QVERIFY2(page, qPrintable(component.errorString()));
        const auto field = [&](const char *name) { return visualItem(page.get(), name); };
        const auto click = [&](const char *name) {
            auto *item = field(name);
            return item && QMetaObject::invokeMethod(item, "clicked");
        };
        QSignalSpy left(page.get(), SIGNAL(leave(int)));
        QVERIFY(left.isValid());
        QVERIFY(page->property("updatesOnly").toBool());
        auto *obs = field("obsModuleCard");
        auto *port = field("obsPort");
        auto *password = field("obsPassword");
        auto *warning = field("wizardUnsaved");
        QVERIFY(obs && port && password && warning);
        // The controller coalesces UI info updates only for a presented window.
        local.setMainUiPresented(true);
        QTRY_VERIFY(!local.wizardScanning);
        local.setModuleEnabled("obs", false);
        local.wizardDiscovery["obs"] = QVariantMap{{"port",4499}};
        emit local.wizardDiscoveryChanged();
        auto *detected = field("wizardObsDetectedPort");
        QVERIFY(detected && detected->isVisible() && !detected->isEnabled());
        local.setModuleEnabled("obs", true);
        QTRY_VERIFY(detected->isEnabled() && detected->isVisible());
        QVERIFY(click("wizardObsDetectedPort"));
        QCOMPARE(port->property("value").toInt(), 4499);
        QVERIFY(click("wizardDiscard"));
        port->setProperty("value", 4466);
        QVERIFY(click("wizardNext"));
        QCOMPARE(left.count(), 0);
        QVERIFY(local.wizardState()["showOnLaunch"].toBool());
        QVERIFY(obs->property("expanded").toBool());
        QVERIFY(warning->isVisible());
        QVERIFY(warning->property("text").toString().contains("OBS"));
        QCOMPARE(local.info()["obsPort"].toInt(), 4455);
        QVERIFY(click("wizardDiscard"));
        QCOMPARE(port->property("value").toInt(), 4455);
        password->setProperty("text", "draft-only");
        QVERIFY(click("wizardSensors"));
        QVERIFY(click("wizardFullSetup"));
        QCOMPARE(left.count(), 0);
        QCOMPARE(page->property("step").toInt(), 3);
        QCOMPARE(password->property("text").toString(), QString("draft-only"));
        QVERIFY(click("wizardDiscard"));
        QVERIFY(password->property("text").toString().isEmpty());
        QVERIFY(!local.info()["obsHasPassword"].toBool());

        // Each discard acts only on the named module, even if several have edits.
        for (int step : {1, 2, 3})
            QVERIFY(QMetaObject::invokeMethod(field("wizardModuleChoice"), "activated", Q_ARG(int, step)));
        QVERIFY(field("hawebAddress") && field("fluxPort") && field("desktopHotkey"));
        field("hawebAddress")->setProperty("text", "https://example.invalid");
        field("fluxPort")->setProperty("text", "12345");
        field("desktopHotkey")->setProperty("text", "Ctrl+Alt+Q");
        for (const auto &label : {"Home Assistant Web", "f.lux", "WHAT Desktop"}) {
            QVERIFY(click("wizardNext"));
            QCOMPARE(left.count(), 0);
            QVERIFY(warning->property("text").toString().contains(label));
            QVERIFY(click("wizardDiscard"));
        }
        QVERIFY(click("wizardFullSetup"));
        QCOMPARE(page->property("step").toInt(), 0);
        QVERIFY(click("wizardNoConnection"));
        QVERIFY(click("wizardNext"));
        QCOMPARE(page->property("step").toInt(), 3);
        auto keys = local.wizardFeatures;
        keys.removeAll("desktop");
        const int obsIndex = keys.indexOf("obs");
        QVERIFY(QMetaObject::invokeMethod(field("wizardModuleChoice"), "activated", Q_ARG(int, obsIndex)));
        QVERIFY(field("obsPort") && field("obsPort")->isVisible());
        field("obsPort")->setProperty("value", 4466);
        QVERIFY(click("wizardStep2"));
        QCOMPARE(page->property("step").toInt(), 2);
        QVERIFY(click("wizardNext"));
        QCOMPARE(field("obsPort")->property("value").toInt(), 4466);
        QVERIFY(click("wizardStep4"));
        QCOMPARE(page->property("step").toInt(), 4);
        QVERIFY(click("wizardStep5"));
        QVERIFY(click("wizardNext"));
        QCOMPARE(page->property("step").toInt(), 3);
        QVERIFY(click("obsSave"));
        QCOMPARE(local.info()["obsPort"].toInt(), 4466);
        QVERIFY(click("wizardStep5"));
        QVERIFY(click("wizardSensors"));
        QCOMPARE(left.count(), 1);
        QCOMPARE(left.first().first().toInt(), 1);
        QVERIFY(!local.wizardState()["showOnLaunch"].toBool());
    }

    void wizardKeepsSeparateRouteChoices() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        auto row = local.installations().first().toMap();
        const auto id = row["id"].toString();
        row["mqtt"] = QVariantMap{{"host", "127.0.0.1"}, {"port", 1}, {"tls", true}, {"scope", "cloud"},
                                  {"username", "fixture"}, {"ca", ""}, {"certificate", ""}, {"key", ""}};
        row["type"] = "mqtt";
        QVERIFY(local.saveInstallation(row, "test-password"));
        row["type"] = "api";
        row["url"] = "";
        row["allowLan"] = true;
        QVERIFY(local.saveInstallation(row));
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardConnection.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"installationId", id}}));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto *protocol = editor->findChild<QObject *>("wizardProtocol");
        auto *route = editor->findChild<QObject *>("wizardRoute");
        QVERIFY(protocol && route);
        const auto choose = [](QObject *field, int index) {
            field->setProperty("currentIndex", index);
            return QMetaObject::invokeMethod(field, "activated", Q_ARG(int, index));
        };
        QCOMPARE(route->property("currentIndex").toInt(), 0);
        QVERIFY(choose(protocol, 1));
        QCOMPARE(route->property("currentIndex").toInt(), 1);
        QVariant result;
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "save", Q_RETURN_ARG(QVariant, result)));
        QVERIFY(result.toBool());
        auto saved = local.installations().first().toMap();
        QCOMPARE(saved["mqtt"].toMap()["scope"].toString(), QString("cloud"));
        QVERIFY(saved["hasPassword"].toBool());
        QVERIFY(choose(protocol, 0));
        QCOMPARE(route->property("currentIndex").toInt(), 0);
        QVERIFY(choose(route, 2));
        QVERIFY(choose(protocol, 1));
        QCOMPARE(route->property("currentIndex").toInt(), 1);
        QVERIFY(choose(route, 0));
        QVERIFY(choose(protocol, 0));
        QCOMPARE(route->property("currentIndex").toInt(), 2);
        QVERIFY(choose(protocol, 1));
        QCOMPARE(route->property("currentIndex").toInt(), 0);
    }

    void wizardConfirmsRemovalAfterDualSave() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.finishWizard();
        auto row = local.installations().first().toMap();
        const auto id = row["id"].toString();
        row["url"] = "https://example.invalid";
        row["allowLan"] = false;
        QVERIFY(local.saveInstallation(row));
        row["allowLan"] = true;
        QVERIFY(local.saveInstallation(row));
        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardConnection.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({
            {"controller", QVariant::fromValue(&local)}, {"installationId", id}}));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto *route = editor->findChild<QObject *>("wizardRoute");
        auto *consent = editor->findChild<QObject *>("wizardConfirmRoute");
        QVERIFY(route && consent);
        QCOMPARE(route->property("currentIndex").toInt(), 2);
        route->setProperty("currentIndex", 0);
        QVERIFY(editor->property("routeNotice").toString().contains("reconfigure"));
        QVariant result;
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "save", Q_RETURN_ARG(QVariant, result)));
        QVERIFY(!result.toBool());
        QCOMPARE(local.installations().first().toMap()["url"].toString(), row["url"].toString());
        consent->setProperty("checked", true);
        QVERIFY(QMetaObject::invokeMethod(editor.get(), "save", Q_RETURN_ARG(QVariant, result)));
        QVERIFY(result.toBool());
        QVERIFY(local.installations().first().toMap()["url"].toString().isEmpty());
    }

    void offlineChoiceCancelsStartup_data() {
        QTest::addColumn<int>("attempt");
        QTest::newRow("port-in-use") << 0;
        QTest::newRow("pending-identity") << 1;
        QTest::newRow("running-skip") << 2;
    }

    void offlineChoiceCancelsStartup() {
        QFETCH(int, attempt);
        QTemporaryDir dir;
        QTcpServer reserved;
        QVERIFY(reserved.listen(QHostAddress::LocalHost, 0));
        const bool running = attempt == 2;
        {
            Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
            QVERIFY(!local.server.isListening());
            local.settings.setValue("port", running ? 0 : int(reserved.serverPort()));
            if (attempt == 1) local.tlsReady = false;
            QCOMPARE(local.startService(), attempt != 0);
            QCOMPARE(local.server.isListening(), running);
            QQmlEngine engine;
            QQuickItem backdrop;
            QQmlComponent component(&engine, QUrl("qrc:/qml/pages/WizardPage.qml"));
            std::unique_ptr<QObject> page(component.createWithInitialProperties({
                {"controller", QVariant::fromValue(&local)}, {"backdropSource", QVariant::fromValue(&backdrop)}}));
            QVERIFY2(page, qPrintable(component.errorString()));
            auto *option = page->findChild<QObject *>("wizardNoConnection");
            QVERIFY(option);
            QCOMPARE(option->property("text").toString(), running ? QString("Skip pairing") : QString("Set up offline"));
            QVERIFY(QMetaObject::invokeMethod(option, "clicked"));
            QCOMPARE(page->property("step").toInt(), 2);
            QCOMPARE(local.settings.value("service_enabled").toBool(), running);
            QCOMPARE(local.server.isListening(), running);
            local.finishWizard();
        }
        reserved.close();
        Controller reopened(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        QCOMPARE(reopened.settings.value("service_enabled").toBool(), running);
        QCOMPARE(reopened.server.isListening(), running);
    }
