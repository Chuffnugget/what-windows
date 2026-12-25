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
        emit local.server.installationTransportFailed(id, "mqtt", "api", "Kept API");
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
        page->setProperty("step", 4);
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
        QVERIFY(field("obsPort"));
        field("obsPort")->setProperty("value", 4466);
        QVERIFY(click("wizardBack"));
        QCOMPARE(page->property("step").toInt(), 2);
        QVERIFY(click("wizardNext"));
        QCOMPARE(field("obsPort")->property("value").toInt(), 4466);
        QVERIFY(click("wizardNext"));
        QCOMPARE(page->property("step").toInt(), 4);
        QVERIFY(click("wizardNext"));
        QCOMPARE(page->property("step").toInt(), 3);
        QVERIFY(click("obsSave"));
        QCOMPARE(local.info()["obsPort"].toInt(), 4466);
        QVERIFY(click("wizardNext"));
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
