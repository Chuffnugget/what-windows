    void ddcReadingsAndPermissions() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.setDisplaysEnabled(true);
        QTRY_VERIFY(!local.displayJob.isRunning());
        local.windowsJobsTimer.stop();
        const QString monitor(24, 'a');
        const QJsonObject row{{"id", monitor}, {"name", "DELL P2319H"}, {"connected", true}, {"enabled", true}};
        const QJsonObject topology{{"available", true}, {"monitors", QJsonArray{row}}};
        const QJsonObject panel{{"brightness", 0}, {"contrast", 75}, {"input", 17},
            {"inputs", QJsonArray{QJsonObject{{"value", 17}, {"label", "HDMI 1"}},
                                  QJsonObject{{"value", 15}, {"label", "DisplayPort 1"}}}}};
        local.acceptDisplaySample(topology, Controller::sampleStart());
        QVERIFY(!local.ddcEnabled());
        QVERIFY(!local.ddcJob);
        local.testDdcScan = [=] { return QJsonObject{{monitor, panel}}; };
        local.setDdcEnabled(true);
        QTRY_VERIFY(local.ddcReady());
        const auto snapshot = [&](bool shared) {
            return local.displaysState(shared)["monitors"].toArray().at(0).toObject()["ddc"].toObject();
        };
        const auto controls = [&](bool shared) {
            const auto index = Controller::indexBrowserRows(local.captureBrowserInput()().rows);
            const auto filtered = Controller::filterBrowserIndex(
                index, {{"query", "dell"}, {"selected", shared}, {"unshared", !shared}});
            QSet<QString> result;
            for (const auto &entry : filtered.rows) {
                const auto control = entry.toMap().value("control").toString();
                if (!control.isEmpty())
                    result.insert(control);
            }
            return result;
        };
        QCOMPARE(snapshot(false), panel);
        QVERIFY(snapshot(true).isEmpty());
        QVERIFY(controls(true).isEmpty());
        const QSet<QString> both{"ddc", "display"};
        QCOMPARE(controls(false), both);
        local.setDisplayControl(true);
        QVERIFY(snapshot(true).isEmpty());
        QCOMPARE(controls(true), QSet<QString>{"display"});
        QCOMPARE(controls(false), QSet<QString>{"ddc"});
        local.setDdcControl(true);
        QCOMPARE(controls(true), both);
        QVERIFY(controls(false).isEmpty());
        local.setDisplayControl(false);
        QCOMPARE(controls(true), QSet<QString>{"ddc"});
        QCOMPARE(controls(false), QSet<QString>{"display"});
        QCOMPARE(snapshot(true), panel);
        QVERIFY(!local.displaysState(true)["control_enabled"].toBool());
        const auto prefix = "win_display_" + monitor + "_";
        QCOMPARE(local.catalog.value(prefix + "brightness").value("value").toInt(-1), 0);
        QCOMPARE(local.catalog.value(prefix + "input").value("value").toString(), QString("HDMI 1"));
        const auto index = Controller::indexBrowserRows(local.captureBrowserInput()().rows);
        const auto matches = Controller::filterBrowserIndex(index, {{"query", "dell brightness"}});
        bool found = false;
        for (const auto &item : matches.rows) {
            auto r = item.toMap();
            if (r["control"] == "ddc") {
                QCOMPARE(r["monitor"].toString(), monitor);
                QCOMPARE(r["value"].toString(), QStringLiteral("Brightness, Contrast, Input source"));
                QVERIFY(r["available"].toBool());
                QVERIFY(r["haAllowed"].toBool());
                QVERIFY(!r["cloudAllowed"].toBool());
                found = true;
            }
        }
        QVERIFY(found);
        const auto writes = std::make_shared<std::atomic_int>(0);
        local.testDdcWrite = [=](const QString &id, const QString &feature, int value,
                                 const auto &cancelled, QJsonObject &out) -> QString {
            if (id != monitor || cancelled() || QThread::currentThread() == qApp->thread())
                return "invalid target or thread";
            ++*writes;
            out = panel;
            out[feature] = value;
            return {};
        };
        QVariantMap args{{"operation", "ddc"}, {"monitor", monitor}, {"feature", "brightness"}};
        for (const auto &bad : QVariantList{-1, 101, 30.2, true, "42", QVariant{}}) {
            args["value"] = bad;
            local.localDisplayCommand(args);
            QVERIFY(!local.ddcBusy());
        }
        args["feature"] = "input";
        args["value"] = 19;
        local.localDisplayCommand(args);
        QVERIFY(!local.ddcBusy());
        args["feature"] = "brightness";
        args["value"] = 60;
        local.localDisplayCommand(args);
        QTRY_VERIFY(!local.ddcBusy());
        QCOMPARE(writes->load(), 1);
        QCOMPARE(snapshot(false)["brightness"].toInt(), 60);
        QCOMPARE(local.catalog.value(prefix + "brightness").value("value").toInt(), 60);
        local.setDdcEnabled(false);
        QVERIFY(!local.ddcReady());
        QVERIFY(snapshot(false).isEmpty());
        QVERIFY(!local.readingBrowserEnabled(local.catalog.value(prefix + "brightness")));
        local.localDisplayCommand(args);
        QCOMPARE(writes->load(), 1);
    }

    void ddcWorkerRejectsStaleCommands() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.stopService();
        local.setDisplaysEnabled(true);
        QTRY_VERIFY(!local.displayJob.isRunning());
        local.windowsJobsTimer.stop();
        const QString monitor(24, 'b');
        const QJsonObject row{{"id", monitor}, {"name", "Display"}, {"enabled", true}, {"connected", true}};
        local.acceptDisplaySample({{"available", true}, {"monitors", QJsonArray{row}}}, Controller::sampleStart());
        auto release = std::make_shared<QSemaphore>();
        auto reading = std::make_shared<QSemaphore>();
        auto attempts = std::make_shared<std::atomic_int>(0);
        const QJsonObject sample{{monitor, QJsonObject{{"brightness", 30}}}};
        local.testDdcScan = [=] { return sample; };
        local.setDdcEnabled(true);
        QTRY_VERIFY(local.ddcReady());
        local.testDdcScan = [=] {
            reading->release();
            release->tryAcquire(1, 4000);
            return sample;
        };
        local.testDdcWrite = [=](const QString &, const QString &, int, const auto &, QJsonObject &) {
            ++*attempts;
            return QString{};
        };
        local.pollDdc();
        QTRY_VERIFY(reading->available() > 0);
        const QVariantMap args{{"operation", "ddc"}, {"monitor", monitor}, {"feature", "brightness"}, {"value", 40}};
        local.localDisplayCommand(args);
        QVERIFY(local.ddcBusy());
        const auto busyRows = local.captureBrowserInput()().rows;
        QVERIFY(std::any_of(busyRows.cbegin(), busyRows.cend(), [](const QVariant &entry) {
            const auto row = entry.toMap();
            return row["control"] == "ddc" && row["busy"].toBool() && !row["available"].toBool()
                && row["value"] == "Brightness";
        }));
        local.setDdcEnabled(false);
        QVERIFY(!local.ddcBusy());
        release->release();
        QTRY_VERIFY(!local.ddcJob->isRunning() && !local.ddcBusy());
        QVERIFY(local.ddcValues.isEmpty());
        QCOMPARE(attempts->load(), 0);
        local.testDdcScan = [=] { return sample; };
        local.setDdcEnabled(true);
        QTRY_VERIFY(local.ddcReady());
        local.runDisplayCommand({}, QJsonObject::fromVariantMap(args), {}, QDeadlineTimer(0));
        QVERIFY(!local.ddcBusy());
        auto entered = std::make_shared<QSemaphore>();
        auto cancelledWrite = std::make_shared<std::atomic_bool>(false);
        local.testDdcWrite = [=](const QString &, const QString &, int, const auto &cancelled, QJsonObject &) {
            entered->release();
            release->tryAcquire(1, 4000);
            cancelledWrite->store(cancelled());
            return QString("cancelled");
        };
        local.localDisplayCommand(args);
        QVERIFY(local.ddcBusy());
        QTRY_VERIFY(entered->available() > 0);
        local.invalidateDdc();
        release->release();
        QTRY_VERIFY(!local.ddcBusy());
        QVERIFY(cancelledWrite->load());
        QTRY_VERIFY(local.ddcReady());
        local.testDdcWrite = [](const QString &, const QString &, int, const auto &, QJsonObject &) -> QString {
            throw std::runtime_error("simulated transport error");
        };
        local.localDisplayCommand(args);
        QTRY_VERIFY(!local.ddcBusy());
        QVERIFY(local.ddcStatus.contains("verify"));
        local.testDdcScan = []() -> QJsonObject { throw std::runtime_error("simulated scan error"); };
        local.pollDdc();
        local.localDisplayCommand(args);
        QTRY_VERIFY(!local.ddcJob->isRunning() && !local.ddcBusy());
        QVERIFY(local.ddcValues.isEmpty());
    }

    void ddcCloudScope() {
        QJsonObject panel{{"id", QString(24, 'c')}, {"ddc", QJsonObject{{"contrast", 75}}}};
        QJsonObject display{{"ddc_enabled", true}, {"ddc_control_enabled", true}, {"control_enabled", false},
                            {"ddc_cloud", false}, {"monitors", QJsonArray{panel}}};
        const auto routed = [&](bool cloud) {
            return PublishingPolicy{}.apply({{"displays", display}}, cloud, 0)["displays"].toObject();
        };
        QVERIFY(routed(false)["ddc_control_enabled"].toBool());
        QVERIFY(!routed(true)["ddc_control_enabled"].toBool());
        QVERIFY(!routed(true)["monitors"].toArray().first().toObject().contains("ddc"));
        display["ddc_cloud"] = true;
        QVERIFY(routed(true)["ddc_control_enabled"].toBool());
        QCOMPARE(routed(true)["monitors"].toArray().first().toObject(), panel);
        display["ddc_control_enabled"] = false;
        QVERIFY(!routed(false)["monitors"].toArray().first().toObject().contains("ddc"));
    }
