    void liveChartRefreshesAllSeriesTogether()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.cpu"}};
        const QVariantMap graph{{"entities",QVariantList{"sensor.load","sensor.ram","sensor.gpu"}},
            {"update_interval",3600}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto view = [&] { return visualChild(scene.window.contentItem(),"combinedHistory"); };
        QTRY_VERIFY(view());
        QTRY_VERIFY(!requests.isEmpty());
        const auto id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        QVariantList rows;
        for (auto entity : {"cpu","load","ram","gpu"}) {
            rows.append(QVariantMap{{"entity_id","sensor." + QString::fromLatin1(entity)},{"domain","sensor"},
                                    {"state",QString::number(40+rows.size())},{"unit","%"},{"available",true}});
        }
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",id},{"ok",true},{"rows",rows}});
        auto chart = scene.engine.newQObject(view());
        QTRY_COMPARE(chart.property("sources").property("length").toInt(), 4);
        QSignalSpy redraw(view(), SIGNAL(geometryChanged()));
        QVERIFY(redraw.isValid());
        QVERIFY(QMetaObject::invokeMethod(view(), "captureSeries"));
        const auto lines = chart.property("geometry").property("lines");
        QCOMPARE(lines.property("length").toInt(), 4);
        for (int i=0;i<4;++i)
            QCOMPARE(lines.property(i).property("stats").property("last").toInt(), 40+i);
        QCOMPARE(redraw.count(), 1);
        redraw.clear();
        QVERIFY(QMetaObject::invokeMethod(view(), "captureSeries"));
        QCOMPARE(redraw.count(), 0);
        scene.object->setProperty("activeOnBoard", false);
        QTRY_VERIFY(!chart.property("geometry").property("hasData").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void graphStateIndicatorFollowsReading()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.cpu"}};
        const auto graph = QJsonDocument::fromJson(R"({
            "_whatGraphType":"mini-graph-card","type":"history-graph","align_state":"right",
            "show":{"legend":false,"graph":false},
            "entities":[
                {"entity":"sensor.cpu","show_indicator":true,"state_adaptive_color":false,
                 "color_thresholds_transition":"hard","color_thresholds":[
                     {"value":0,"color":"#2468ac"},{"value":70,"color":"#c02040"}]},
                {"static_value":40,"show_state":true,"state_adaptive_color":true,"color":"#127634"},
                {"static_value":60,"show_state":true,"color":"#528103"},
                {"static_value":20,"show_state":false,"show_indicator":true}
            ]
        })").object().toVariantMap();
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"inCard",true},
             {"width",450},{"height",160},{"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto find = [&](const QString &key) { return visualChild(scene.window.contentItem(), key); };
        const auto marker = [&] { return find("graphIndicator-0"); };
        QTRY_VERIFY(marker() && find("graphState-2"));
        QVERIFY(!marker()->isVisible());
        QVERIFY(!find("graphIndicator-3"));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto publish = [&](const QString &value, bool initial = false) {
            const QVariantMap row{{"entity_id","sensor.cpu"},{"domain","sensor"},{"state",value},
                                  {"available",value != "unavailable"},{"unit","%"}};
            home.receiveMessage("home","route",{{"type",initial ? "desktop_result" : "desktop_states"},
                {"id",id},{"ok",true},{"rows",QVariantList{row}}});
        };
        publish("40",true);
        QTRY_VERIFY(marker() && marker()->isVisible() && marker()->x() > 0);
        QCOMPARE(marker()->property("color").value<QColor>(),QColor("#2468ac"));
        const auto plain = find("graphState-2")->property("color").value<QColor>();
        QCOMPARE(find("graphState-0")->property("color").value<QColor>(),plain);
        QCOMPARE(find("graphState-1")->property("color").value<QColor>(),QColor("#127634"));
        QVERIFY(!find("graphIndicator-1") || !find("graphIndicator-1")->isVisible());
        publish("78");
        QTRY_COMPARE(marker()->property("color").value<QColor>(),QColor("#c02040"));
        QCOMPARE(find("graphState-0")->property("color").value<QColor>(),plain);
        scene.object->setProperty("width",90);
        QTRY_VERIFY(!marker()->isVisible());
        scene.object->setProperty("width",450);
        QTRY_VERIFY(marker()->isVisible());
        publish("unavailable");
        QTRY_VERIFY(!marker()->isVisible());
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void incubatedNestedTabKeepsItsHeight()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat","local");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const auto yaml = QStringLiteral(
            "views:\n  - type: panel\n    cards:\n      - type: vertical-stack\n        cards:\n"
            "          - type: custom:tabbed-card\n            options: {defaultTabIndex: 1}\n"
            "            tabs:\n              - card: {type: tile, entity: sensor.one}\n"
            "              - card: {type: tile, entity: sensor.two}\n"
            "          - {type: tile, entity: sensor.below}\n");
        auto doc = profile("Tabs", "dash");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",yaml},
            {"display",QVariantMap{{"installationId","flat"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY(backend.saveProfile("Tabs", doc));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.object->setProperty("editMode", false);
        scene.engine.setIncubationController(scene.window.incubationController());
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        QVERIFY(backend.selectProfile("Tabs"));
        const auto find = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(find("lovelaceLeaf-sensor.two") && find("lovelaceLeaf-sensor.below"));
        const auto separate = [&](const QString &name) {
            auto *current = find("lovelaceLeaf-sensor." + name);
            auto *below = find("lovelaceLeaf-sensor.below");
            return current && below && current->isVisible() && current->height() > 1
                && current->mapToItem(below, QPointF(0,current->height())).y() <= 0.5;
        };
        QTRY_VERIFY(separate("two"));
        auto *first = find("communityTab-0");
        QVERIFY(first && QMetaObject::invokeMethod(first, "clicked"));
        QTRY_VERIFY(separate("one"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void incubatedCardDependencies_data()
    {
        QTest::addColumn<QString>("type");
        for (const auto *name : {"visibility", "caption", "nested"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void incubatedCardDependencies()
    {
        QFETCH(QString, type);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        home.receiveMessage("home","route",{{"type","desktop_ready"},{"widget_templates",true}});
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.engine.setIncubationController(scene.window.incubationController());
        const QString expression = "{{ states('sensor.air') }} %";
        const QVariantMap item{{"type","tile"},{"entity","sensor.air"}};
        QVariantMap card = item;
        if (type == "caption")
            card = {{"type","custom:mushroom-template-card"},{"primary",expression}};
        if (type == "nested")
            card = {{"type","vertical-stack"},{"cards",QVariantList{item}}};
        if (type == "visibility")
            card["visibility"] = QVariantList{QVariantMap{{"condition","state"},{"entity","sensor.guard"},{"state","on"}}};
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "lovelace/LovelaceCard.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QQmlIncubator creation(QQmlIncubator::Asynchronous);
        creation.setInitialProperties({{"board",QVariantMap{{"editing",false}}},{"installationId","home"},
            {"card",card},{"live",true},{"width",400}});
        component.create(creation, scene.engine.rootContext());
        QTRY_VERIFY(!creation.isLoading());
        std::unique_ptr<QObject> root(creation.object());
        QVERIFY(root);
        auto *visual = qobject_cast<QQuickItem *>(root.get());
        QVERIFY(visual);
        visual->setParentItem(scene.window.contentItem());
        const auto leaf = [&] { return visualChild(visual, "lovelaceLeaf-sensor.air"); };
        QTRY_VERIFY(!requests.isEmpty());
        const auto subscription = requests.last()[2].toJsonObject();
        const auto key = subscription["id"].toString();
        const auto state = [](QString entity, QString value) {
            return QVariantMap{{"entity_id",entity},{"domain","sensor"},{"state",value},
                               {"available",true},{"state_present",true}};
        };
        const QVariantMap caption{{"template_id",home.bindingKey({{"template",expression}})},
                                   {"available",true},{"state","47 %"}};
        const QVariantList rows = type == "visibility" ? QVariantList{state("sensor.guard","on")}
            : type == "caption" ? QVariantList{state("sensor.air","47"),caption} : QVariantList{state("sensor.air","47")};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"ok",true},{"id",key},{"rows",rows}});
        if (type == "visibility") {
            QVERIFY(visual->property("matches").toBool());
            QTRY_VERIFY(leaf());
            visual->setProperty("live", false);
            QTRY_VERIFY(!visual->property("matches").toBool());
        } else if (type == "caption") {
            QTRY_VERIFY(leaf());
            QCOMPARE(leaf()->property("title").toString(), "47 %");
            visual->setProperty("reviewRequired", true);
            QTRY_VERIFY(leaf() && leaf()->property("title").toString() != "47 %");
        } else {
            QTRY_VERIFY(leaf());
            QTRY_VERIFY(visual->implicitHeight() > 0);
            QVERIFY(leaf()->setProperty("message", "Feedback"));
            QVERIFY(visual->property("retainOffscreen").toBool());
            leaf()->setProperty("message", QString());
            QVERIFY(!visual->property("retainOffscreen").toBool());
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }
