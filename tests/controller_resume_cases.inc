    static std::unique_ptr<Controller> resumeFixture(const QString &path, bool windows = true) {
        // Start with collection disabled, then arm only the fake readers.
        QSettings settings(SettingsStore::profilePath(path, true), SettingsStore::format());
        settings.setValue("modules/windows/enabled", false);
        settings.setValue("sources/hwinfo", false);
        settings.setValue("service_enabled", false);
        settings.sync();
        auto local = std::make_unique<Controller>(path, true, nullptr, Controller::ProfileMode::Isolated);
        local->sampleTimer.stop();
        local->windowsJobsTimer.stop();
        local->testFastWindows = [](const QJsonObject &) { return QJsonArray{}; };
        local->settings.setValue("modules/windows/enabled", windows);
        return local;
    }

    static void sendPowerTransition(Controller &local, WPARAM kind) {
        MSG event{};
        event.message = WM_POWERBROADCAST;
        event.wParam = kind;
        local.nativeEventFilter({}, &event, nullptr);
    }

    void startupStatusLookupHasDeadline() {
        struct FakeLookup {
            enum class Status { Started, Completed };
            Status status = Status::Started;
            std::chrono::seconds deadline{};
            int cancellations = 0, reads = 0;
            Status wait_for(std::chrono::seconds duration) { deadline = duration; return status; }
            void Cancel() { ++cancellations; }
            int GetResults() { ++reads; return 42; }
        };
        FakeLookup stalled;
        QVERIFY(!StartupRegistration::lookupTask(stalled));
        QCOMPARE(stalled.deadline.count(), 5);
        QCOMPARE(stalled.cancellations, 1);
        QCOMPARE(stalled.reads, 0);
        FakeLookup ready;
        ready.status = FakeLookup::Status::Completed;
        QCOMPARE(StartupRegistration::lookupTask(ready).value_or(0), 42);
        QCOMPARE(ready.cancellations, 0);
        QCOMPARE(ready.reads, 1);
    }

    void windowsSleepRetiresQueuedSnapshots() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto local = resumeFixture(dir.path());
        QVERIFY(!local->moduleEnabled("network") && !local->moduleEnabled("obs"));
        const auto epoch = local->snapshotEpoch;
        local->snapshotTasks.enqueue({local->captureSnapshot(), false, false, epoch});
        local->snapshotPending = true;
        local->windowsClock.start();
        sendPowerTransition(*local, PBT_APMSUSPEND);
        QVERIFY(local->snapshotTasks.isEmpty());
        QVERIFY(!local->snapshotPending);
        QVERIFY(local->snapshotEpoch != epoch);
        QVERIFY(!local->windowsClock.isValid());
        local->sampleFastWindows(local->sourceOptions());
        QVERIFY(!local->windowsJob.isRunning());
        const auto suspended = local->snapshotEpoch;
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        QVERIFY(local->snapshotEpoch != suspended);
        QVERIFY(local->windowsJob.isRunning());
        const auto awake = local->snapshotEpoch;
        sendPowerTransition(*local, PBT_APMRESUMESUSPEND);
        QCOMPARE(local->snapshotEpoch, awake);
        QTRY_VERIFY(!local->windowsJob.isRunning());
    }

    void hardwareResumeDiscardsPriorSamples() {
        QTemporaryDir dir;
        auto local = resumeFixture(dir.path(), false);
        QCOMPARE(local->sourceStatus(), QString("HWiNFO disabled"));
        local->settings.setValue("sources/hwinfo", true);
        local->settings.setValue("modules/nvidia/enabled", true);
        local->settings.setValue("modules/coretemp/enabled", true);
        const auto sample = [&] {
            local->latest.valid = true;
            local->initialAge = 0;
            local->pollClock.start();
            local->nvidiaClock.start();
            local->coretempClock.start();
            local->nvidiaData = local->coretempData = {{"connected", true}, {"status", "Old sample"}};
        };
        sample();
        QVERIFY(local->healthy());
        local->selected.insert("fixture");
        const auto previous = local->collectionGeneration;
        const auto epoch = local->snapshotEpoch;
        sendPowerTransition(*local, PBT_APMSUSPEND);
        local->sampleHwinfo();
        QVERIFY(!local->hwinfoJob.isRunning());
        QVERIFY(!local->healthy());
        QVERIFY(!local->coretempHealthy());
        QVERIFY(!local->nvidiaHealthy());
        QVERIFY(local->snapshotEpoch != epoch);
        QVERIFY(local->collectionGeneration != previous);
        // Some machines only deliver the automatic-resume notification.
        sample();
        const auto generation = local->collectionGeneration;
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        QVERIFY(!local->healthy());
        QVERIFY(!local->coretempHealthy());
        QVERIFY(!local->nvidiaHealthy());
        QVERIFY(local->collectionGeneration != generation);
        QVERIFY(local->selected.contains("fixture"));
        QVERIFY(!local->windowsJob.isRunning());
        if (!Architecture::arm64) {
            QVERIFY(!local->nvidiaClock.isValid());
            QVERIFY(!local->coretempClock.isValid());
            local->nvidiaJob.onStatus("Stale failure");
            local->coretempJob.onStatus("Stale failure");
            QVERIFY(!local->coretempClock.isValid());
            QVERIFY(!local->nvidiaClock.isValid());
        }
        local->hwinfoJob.onStatus("Stale failure");
        QVERIFY(local->latest.status != "Stale failure");
        sample();
        QVERIFY(local->healthy());
        QCOMPARE(local->nvidiaHealthy(), !Architecture::arm64);
        QCOMPARE(local->coretempHealthy(), !Architecture::arm64);
    }

    void windowsResumeRejectsStalePowerPlans() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto local = resumeFixture(dir.path());
        local->settings.setValue("controls/power_plan", true);
        local->powerInfo = {{"active", "previous"}};
        local->powerFreshUntil = QDeadlineTimer(30000);
        const auto samplePower = [&] {
            // Skip native inventory and event collection in this isolated test.
            local->inventorySchedule.start();
            local->slowSchedule.start();
            local->mediaSchedule.start();
            local->sampleWindowsJobs();
        };
        const auto gate = std::make_shared<QSemaphore>();
        const auto unblock = qScopeGuard([gate] { gate->release(); });
        local->testPowerState = [gate] {
            gate->tryAcquire(1, 5000);
            return QJsonObject{{"active", "stale"}};
        };
        samplePower();
        QVERIFY(local->powerJob.isRunning());
        QVERIFY(!local->controlState()["power"].toObject().isEmpty());
        // Modern Standby can deliver automatic resume without prior suspend.
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        QVERIFY(local->controlState()["power"].toObject().isEmpty());
        gate->release();
        QTRY_VERIFY(!local->powerJob.isRunning());
        QVERIFY(local->powerInfo.isEmpty());
        local->testPowerState = [] { return QJsonObject{{"active", "new"}}; };
        samplePower();
        QTRY_COMPARE(local->powerInfo.value("active").toString(), "new");
    }

    void displayResumeCancelsQueuedDdc() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto local = resumeFixture(dir.path());
        local->settings.setValue("modules/windows/displays", true);
        local->settings.setValue("modules/windows/ddc", true);
        const QString monitor(24, 'd');
        const QJsonObject panel{{"id", monitor}, {"name", "Fixture"}, {"enabled", true}, {"connected", true}};
        const QJsonObject topology{{"available", true}, {"monitors", QJsonArray{panel}}};
        const QJsonObject sample{{monitor, QJsonObject{{"brightness", 30}}}};
        local->testDdcScan = [sample] { return sample; };
        local->acceptDisplaySample(topology, Controller::sampleStart());
        QTRY_VERIFY(local->ddcReady());
        const auto gate = std::make_shared<QSemaphore>();
        const auto unblock = qScopeGuard([gate] { gate->release(); });
        const auto writes = std::make_shared<std::atomic_int>(0);
        local->testDdcScan = [gate, sample] {
            gate->tryAcquire(1, 5000);
            return sample;
        };
        local->testDdcWrite = [writes](const QString &, const QString &, int, const auto &, QJsonObject &) {
            ++*writes;
            return QString{};
        };
        local->pollDdc();
        local->localDisplayCommand({{"operation", "ddc"}, {"monitor", monitor}, {"feature", "brightness"}, {"value", 50}});
        QVERIFY(local->ddcBusy());
        sendPowerTransition(*local, PBT_APMSUSPEND);
        QVERIFY(!local->displaysReady() && !local->ddcReady() && !local->ddcBusy());
        local->pollDisplays();
        QVERIFY(!local->displayJob.isRunning());
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        gate->release();
        QTRY_VERIFY(!local->ddcJob->isRunning() && !local->ddcBusy());
        QCOMPARE(writes->load(), 0);
        QVERIFY(local->ddcValues.isEmpty());
        local->testDdcScan = [sample] { return sample; };
        local->acceptDisplaySample(topology, Controller::sampleStart());
        QTRY_VERIFY(local->ddcReady());
    }

    void enablingNetworkDuringSleepWaitsForResume() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto local = resumeFixture(dir.path(), false);
        auto calls = std::make_shared<std::atomic_int>(0);
        local->testNetworkPoll = [calls] {
            ++*calls;
            return QJsonObject{{"connected", true}, {"adapter", "Resume test"}};
        };
        sendPowerTransition(*local, PBT_APMSUSPEND);
        local->setModuleEnabled("network", true);
        local->setPollingInterval("network", 60000);
        local->pollNetwork();
        QVERIFY(!local->networkPoll.isActive());
        QVERIFY(!local->networkJob.isRunning());
        QVERIFY(local->info()["networkStatus"].toString().contains("resume"));
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        QTRY_VERIFY(local->networkHealthy());
        QCOMPARE(calls->load(), 1);
        QCOMPARE(local->info()["networkAdapter"].toString(), "Resume test");
    }

    void networkResumeRetriesFailedPreviousPoll() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto local = resumeFixture(dir.path(), false);
        local->setPollingInterval("network", 60000);
        const auto calls = std::make_shared<std::atomic_int>(0);
        const auto gate = std::make_shared<QSemaphore>();
        const auto unblock = qScopeGuard([gate] { gate->release(); });
        local->testNetworkPoll = [calls, gate] {
            if (++*calls == 1) {
                gate->tryAcquire(1, 5000);
                throw std::runtime_error("retired poll");
            }
            return QJsonObject{{"connected", true}, {"internet", true}, {"adapter", "New adapter"}};
        };
        local->setModuleEnabled("network", true);
        QTRY_COMPARE(calls->load(), 1);
        sendPowerTransition(*local, PBT_APMSUSPEND);
        sendPowerTransition(*local, PBT_APMRESUMEAUTOMATIC);
        gate->release();
        QTRY_VERIFY(local->networkHealthy());
        QCOMPARE(calls->load(), 2);
        QCOMPARE(local->info()["networkAdapter"].toString(), "New adapter");
        QVERIFY(!local->workerErrors.contains("PC connectivity"));
        local->acceptProbe({{"reachable", true}, {"ping_ms", 5}});
        local->testNetworkPoll = []() -> QJsonObject { throw std::runtime_error("current poll"); };
        local->pollNetwork();
        QTRY_VERIFY(!local->networkJob.isRunning());
        QVERIFY(!local->networkHealthy());
        QVERIFY(local->catalog.value("network_internet").value("value").isNull());
        QCOMPARE(local->catalog.value("network_ping_ms").value("value").toInt(), 5);
        QCOMPARE(local->workerErrors.value("PC connectivity"), "current poll");
    }
