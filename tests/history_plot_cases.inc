    void graphSeriesHeaderAndSampling_data()
    {
        QTest::addColumn<QString>("mode");
        for (const char *type : {"static","fixed","last","overall","capacity"})
            QTest::newRow(type) << QString::fromLatin1(type);
    }

    void graphSeriesHeaderAndSampling()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.room"}};
        QVariantMap graph;
        QString slot;
        if (mode=="static")
            graph["primary"] = QVariantMap{{"static_value",32},{"unit","°F"}};
        else if (mode=="fixed")
            graph["primary"] = QVariantMap{{"fixed_value",true},{"unit","°F"}};
        else if (mode=="capacity") {
            graph["entities"] = QStringList{"sensor.extra"};
            QVERIFY(home.watch("home",{{"entity_id","sensor.room"}}).contains("handle"));
            for (int i=0; i<127; ++i)
                slot = home.watch("home",{{"entity_id",QString("sensor.lab_%1").arg(i)}})["handle"].toString();
            QVERIFY(!slot.isEmpty());
        } else graph["show"] = QVariantMap{{"state",mode}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto find = [&](const QString &name) {return visualChild(scene.window.contentItem(),name);};
        QTRY_VERIFY(find("combinedHistory") && find("graphState-0"));
        auto *chart = find("combinedHistory");
        const auto label = [&] {return find("graphState-0")->property("text").toString();};
        const auto line = [&] {return scene.engine.newQObject(chart).property("geometry").property("lines").property(0);};
        const bool reference = mode=="static" || mode=="fixed";
        if (mode=="capacity") {
            QVERIFY(!home.houses_["home"].readings.contains("sensor.extra"));
            QVERIFY(chart->property("notice").toString().contains("sensor.extra"));
            home.unwatch(slot);
            QTRY_VERIFY(home.houses_["home"].readings.contains("sensor.extra"));
            QTRY_VERIFY(chart->property("notice").toString().isEmpty());
        } else {
            QTRY_COMPARE(requests.size(),1);
            const auto id = requests.takeFirst()[2].toJsonObject()["id"].toString();
            const QVariantMap row{{"entity_id","sensor.room"},{"domain","sensor"},{"state","0"},
                {"unit",reference ? "°C" : ""},{"available",true}};
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",id},{"ok",true},{"rows",QVariantList{row}}});
            if (reference) {
                QTRY_COMPARE(line().property("stats").property("last").toNumber(),32.);
                QCOMPARE(label(),"32 °F");
                QVERIFY(QMetaObject::invokeMethod(chart,"captureSeries"));
                QCOMPARE(chart->property("sampleRevision").toInt(),0);
                QVERIFY(requests.isEmpty());
            } else {
                QTRY_COMPARE(requests.size(),1);
                const auto history = requests.takeFirst()[2].toJsonObject()["id"].toString();
                const auto end = QDateTime::currentMSecsSinceEpoch()+100;
                const QVariantList points{QVariantMap{{"time",end-60000},{"value",10},{"unit","W"}},
                                          QVariantMap{{"time",end},{"value",20},{"unit","W"}}};
                home.receiveMessage("home","route",{{"type","desktop_result"},{"ok",true},{"id",history},
                    {"data",QVariantMap{{"start",end-3600000},{"end",end},{"points",points}}}});
                QTRY_COMPARE(line().property("unit").toString(),"W");
                QCOMPARE(label(),mode=="last" ? "20 W" : "15 W");
            }
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void historyPlotRetiresPixelsAndKeepsGaps()
    {
        QStringList warnings;
        QQmlEngine engine;
        connect(&engine, &QQmlEngine::warnings, &engine, [&](const QList<QQmlError> &errors) {
            for (const auto &e : errors) warnings.append(e.toString());
        });
        QQuickWindow window;
        window.resize(400, 120);
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import "widgets/homeassistant/details" as Details
            Details.GraphPlot {
                width: 400
                height: 120
                property int mode: 0
                chart: {
                    const a = {key:"primary", id:"cpu", lo:0, hi:100, options:{}};
                    const point = (x, y) => ({x, y, raw:y});
                    const data = mode === 2
                        ? [Array.from({length:720}, (_,i) => point(i/719*100, 10+(i*37)%80))]
                        : [[point(4,30), point(20,25), point(34,40)],
                           [point(64,74), point(90,65)], [point(97,50)]];
                    const spec = {width:3, baseline:0, stroke:true, fill:"fade", points:true,
                        bar:mode===1, buckets:10, stepped:mode===0, smooth:mode===2, color:"#c43575",
                        smoothColors:false, thresholds:mode===0
                            ? [{value:0,color:"#22a87c"},{value:50,color:"#d65338"}] : []};
                    const line = {axis:a, spec, index:0, segments:data};
                    return {period:"hour", sources:[{title:"CPU"}], notice:"", loading:false,
                        options:{show:{}, barSpace:1, card:{}},
                        geometry:{start:0, end:100, axes:[a], hasData:mode!==3, lines:mode===3 ? [] : [line]}};
                }
            })", QUrl(WHAT_DESKTOP_QML_URL "PlotCheck.qml"));
        std::unique_ptr<QObject> item(component.create());
        QVERIFY2(item, qPrintable(component.errorString()));
        qobject_cast<QQuickItem *>(item.get())->setParentItem(window.contentItem());
        auto *plot = item->findChild<QQuickItem *>("historyPlot");
        QVERIFY(plot);
        QSignalSpy drawn(plot, SIGNAL(painted()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto pixels = [&](const QColor &colour, int left, int right) {
            const auto frame = window.grabWindow();
            int total = 0;
            for (int x = frame.width()*left/100; x < frame.width()*right/100; ++x) {
                for (int y = 0; y < frame.height(); ++y) {
                    const auto v = frame.pixelColor(x,y);
                    if (qAbs(v.red()-colour.red()) < 8 && qAbs(v.blue()-colour.blue()) < 8
                            && qAbs(v.green()-colour.green()) < 8) ++total;
                }
            }
            return total;
        };
        const QColor green("#22a87c"), red("#d65338"), pink("#c43575");
        QTRY_VERIFY(pixels(green, 0, 35) > 20);
        QVERIFY(pixels(red, 60, 94) > 20);
        QVERIFY(pixels(red, 95, 100) > 4);
        QCOMPARE(pixels(green, 40, 60) + pixels(red, 40, 60), 0);
        item->setProperty("mode", 1);
        QTRY_VERIFY(pixels(pink, 0, 35) > 500);
        QCOMPARE(pixels(pink, 41, 58), 0);
        plot->setVisible(false);
        QCOMPARE(pixels(pink, 0, 100), 0);
        item->setProperty("mode", 2);
        plot->setVisible(true);
        QTRY_VERIFY(pixels(pink, 41, 58) > 200);
        // Invalidate a submitted image before it can be presented. Neither
        // the last texture nor a late worker result may repopulate the item.
        drawn.clear();
        item->setProperty("width", 390);
        plot->ensurePolished();
        item->setProperty("mode", 3);
        QCOMPARE(pixels(pink, 0, 100), 0);
        QTest::qWait(120);
        QCOMPARE(pixels(pink, 0, 100), 0);
        item->setProperty("mode", 0);
        QTRY_VERIFY(pixels(green, 0, 35) > 20);
        QVERIFY(drawn.isValid() && !drawn.isEmpty());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }
