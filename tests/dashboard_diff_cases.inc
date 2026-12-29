    void dashboardRefreshDiffSurvivesAsyncValidation()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"name","Flat"},{"enabled",true}}}, "flat");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QString original = "views:\n  - title: Main\n    cards: [{type: tile, entity: sensor.main}]\n";
        auto doc = profile("default", "house");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",original},
                                         {"display",QVariantMap{{"reviewRequired",true}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));
        Scene scene(backend, "Main.qml", {{"visibility",QWindow::Windowed},{"width",1280},{"height",800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(window && editor);
        auto dialog = scene.engine.newQObject(editor);
        dialog.property("begin").callWithInstance(dialog, {"dashboard", "", scene.engine.newArray()});
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *text = visualChild(window->contentItem(), "lovelaceYaml");
        QVERIFY(text);

        // Picker results are prevalidated and cached. Editing the reviewed text
        // creates a different, uncached source above the worker threshold.
        QSignalSpy parsed(&backend, &DesktopBackend::lovelaceParsed);
        const auto ticket = backend.encodeLovelaceAsync(
            QJsonObject::fromVariantMap(backend.parseLovelaceYaml(original)["document"].toMap()));
        QTRY_VERIFY(!parsed.isEmpty());
        const auto reply = parsed.takeFirst();
        QCOMPARE(reply.first().toString(), ticket);
        const auto yaml = reply.last().toMap()["yaml"].toString();
        QVERIFY(!yaml.isEmpty());
        const auto origin = scene.engine.toScriptValue(QVariantMap{{"urlPath","tablet"},{"all",true}});
        const auto warnings = scene.engine.toScriptValue(QStringList{"Keep this warning."});
        dialog.property("acceptImport").callWithInstance(dialog, {yaml, "flat", "Tablet", origin, warnings});
        const auto note = [&] { return editor->property("importNote").toString(); };
        QCOMPARE(note(), QStringLiteral("1 \u2192 1 tabs, 0 new or changed. Keep this warning."));

        const QString large = original + "  - title: Kitchen\n    cards: []\n# " + QString(9000, 'x');
        QVERIFY(text->setProperty("text", large));
        QCOMPARE(note(), QStringLiteral("Keep this warning."));
        QTRY_VERIFY(!parsed.isEmpty());
        QTRY_COMPARE(note(), QStringLiteral("1 \u2192 2 tabs, 1 new or changed. Keep this warning."));

        // Cancel an in-flight comparison. The next review has its own warnings.
        QVERIFY(text->setProperty("text", large + "y"));
        QVERIFY(!dialog.property("check").callWithInstance(dialog).toBool());
        dialog.property("acceptImport").callWithInstance(dialog, {yaml, "flat", "Tablet", origin, scene.engine.newArray()});
        QCOMPARE(note(), QStringLiteral("1 \u2192 1 tabs, 0 new or changed."));
        dialog.property("close").callWithInstance(dialog);
        QTRY_VERIFY(!editor->property("visible").toBool());
        QTRY_VERIFY(note().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardPreviewCancelsLargeDraft()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        QQmlIncubationController pending;
        Scene scene(backend,"Main.qml",{{"visibility",QWindow::Windowed},{"width",1280},{"height",800}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(window && editor);
        auto dialog = scene.engine.newQObject(editor);
        dialog.property("begin").callWithInstance(dialog,{"import","",scene.engine.newArray()});
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *text = visualChild(window->contentItem(),"lovelaceYaml");
        QVERIFY(text);
        scene.engine.setIncubationController(&pending);
        const QString yaml = "title: Kitchen\nviews:\n  - title: Home\n    cards:\n"
            "      - {type: tile, entity: sensor.first}\n# " + QString(18000,'x');
        text->setProperty("text",yaml);
        dialog.property("check").callWithInstance(dialog);
        QTRY_VERIFY(editor->property("newProfile").toBool());
        QTRY_VERIFY(pending.incubatingObjectCount() > 0);
        auto *preview = visualChild(window->contentItem(),"lovelacePreview");
        QVERIFY(preview && !preview->isVisible());
        text->setProperty("text",QString(yaml).replace("sensor.first","sensor.second"));
        QCOMPARE(pending.incubatingObjectCount(),0);
        dialog.property("check").callWithInstance(dialog);
        QTRY_VERIFY(pending.incubatingObjectCount() > 0);
        QVERIFY(Scene::finishPending(pending));
        scene.engine.setIncubationController(window->incubationController());
        QTRY_VERIFY(preview->isVisible() && visualChild(preview,"lovelaceLeaf-sensor.second"));
        QVERIFY(!visualChild(preview,"lovelaceLeaf-sensor.first"));
        dialog.property("showForm").callWithInstance(dialog);
        QVERIFY(editor->property("visual").toBool());
        dialog.setProperty("edits",scene.engine.toScriptValue(QVariantMap{{"title","Updated"}}));
        QVERIFY(dialog.property("apply").callWithInstance(dialog,{false}).toBool());
        QVERIFY(!editor->property("saveTicket").toString().isEmpty());
        auto *cancel = visualChild(window->contentItem(),"lovelaceCancel");
        QVERIFY(cancel && cancel->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(cancel,"clicked"));
        QTRY_VERIFY(!editor->property("visible").toBool());
        QVERIFY(editor->property("saveTicket").toString().isEmpty());
        QCOMPARE(backend.listProfiles(),QStringList{"default"});
        dialog.property("begin").callWithInstance(dialog,{"import","",scene.engine.newArray()});
        QTRY_VERIFY(editor->property("opened").toBool());
        text->setProperty("text",yaml);
        dialog.property("showForm").callWithInstance(dialog);
        QTRY_VERIFY(editor->property("visual").toBool());
        dialog.setProperty("edits",scene.engine.toScriptValue(QVariantMap{{"title","Saved edit"}}));
        QVERIFY(dialog.property("apply").callWithInstance(dialog,{false}).toBool());
        QVERIFY(!editor->property("saveTicket").toString().isEmpty());
        QTRY_VERIFY(!editor->property("visible").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto widgets = backend.loadProfile("Kitchen")["widgets"].toList();
        QCOMPARE(widgets.size(),1);
        const auto saved = widgets.first().toMap()["settings"].toMap()["lovelaceYaml"].toString();
        QCOMPARE(backend.parseLovelaceYaml(saved)["document"].toMap()["title"].toString(),"Saved edit");
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardImportedCardKeepsSourceHome()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        const QVariantMap flat{{"id","flat"},{"name","Flat"},{"enabled",true}};
        const QVariantMap studio{{"id","studio"},{"name","Studio"},{"enabled",true}};
        home.setInstallations({flat, studio}, "flat");
        for (const auto &id : {QStringLiteral("flat"), QStringLiteral("studio")}) {
            home.setRoute(id, "local");
            home.receiveMessage(id, "local", {{"type","desktop_ready"},{"dashboard_import",true}});
        }
        DesktopBackend backend(nullptr, dir.path(), &home);
        Scene scene(backend, "Main.qml", {{"visibility",QWindow::Windowed},{"width",1280},{"height",800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(editor);
        auto *browser = editor->findChild<QObject *>("desktopEntityBrowserDialog");
        QVERIFY(browser);
        auto dialog = scene.engine.newQObject(editor);
        auto picker = scene.engine.newQObject(browser);
        const auto choose = [&](const QVariantMap &installation) {
            return picker.property("chosen").callWithInstance(picker, {
                scene.engine.toScriptValue(installation),
                scene.engine.toScriptValue(QVariantMap{{"entity_id","light.desk"}})});
        };
        const auto start = [&] {
            dialog.property("begin").callWithInstance(dialog, {"import", "", scene.engine.newArray()});
        };
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        start();
        QTRY_VERIFY(editor->property("opened").toBool());
        const QString yaml = "type: tile\nentity: light.original\n"
                             "tap_action: {action: toggle, entity: light.secondary}\n";
        const auto origin = scene.engine.toScriptValue(QVariantMap{{"urlPath","tablet"},{"all",true}});
        dialog.property("acceptImport").callWithInstance(dialog, {yaml, "flat", "Tablet", origin, scene.engine.newArray()});
        dialog.property("showForm").callWithInstance(dialog);
        QVERIFY(editor->property("visual").toBool());
        QVERIFY(!choose(studio).isError());
        QCOMPARE(editor->property("home").toString(), "flat");
        QVERIFY(!editor->property("error").toString().isEmpty());
        QVERIFY(dialog.property("edits").property("entity").isUndefined());
        QVERIFY(!choose(flat).isError());
        QCOMPARE(dialog.property("edits").property("entity").toString(), "light.desk");
        QVERIFY(editor->property("error").toString().isEmpty());

        // Save must check the original source even if another home still has access.
        home.receiveMessage("flat", "local", {{"type","desktop_ready"},{"dashboard_import",false}});
        dialog.setProperty("home", "studio");
        QVERIFY(!dialog.property("apply").callWithInstance(dialog, {false}).toBool());
        QVERIFY(!editor->property("error").toString().isEmpty());
        dialog.setProperty("home", "flat");
        QVERIFY(!dialog.property("apply").callWithInstance(dialog, {false}).toBool());
        QVERIFY(!editor->property("error").toString().isEmpty());
        QVERIFY(backend.loadProfile("default")["widgets"].toList().isEmpty());
        QVERIFY(requests.isEmpty());
        dialog.property("close").callWithInstance(dialog);
        QTRY_VERIFY(!editor->property("visible").toBool());

        // A fresh manual card has no remote binding.
        start();
        QTRY_VERIFY(editor->property("opened").toBool());
        QVERIFY(!choose(studio).isError());
        QCOMPARE(editor->property("home").toString(), "studio");
        dialog.property("close").callWithInstance(dialog);
        QTRY_VERIFY(!editor->property("visible").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }
