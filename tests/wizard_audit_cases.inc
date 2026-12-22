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
        QVERIFY(choose("wizardRoute", 1));
        QVERIFY(field("wizardTls")->property("checked").toBool());
        QVERIFY(choose("wizardRoute", 0));
        QVERIFY(!field("wizardTls")->property("checked").toBool());
        field("wizardName")->setProperty("text", "Renamed");
        QVERIFY(QMetaObject::invokeMethod(page.get(), "next"));
        QCOMPARE(page->property("step").toInt(), 1);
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
        QCOMPARE(page->property("step").toInt(), 3);
        QVERIFY(click("obsSave"));
        QCOMPARE(local.info()["obsPort"].toInt(), 4466);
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
