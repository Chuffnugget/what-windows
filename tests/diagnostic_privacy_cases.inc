    void diagnosticExportsSaveTheChosenSnapshot() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        QSignalSpy completed(&local, &Controller::diagnosticSaveResult);
        QSignalSpy changed(&local, &Controller::diagnosticSavingChanged);
        using Kind = Controller::DiagnosticFile;
        local.writeDiagnosticFile({}, "cancelled", Kind::Report);
        QVERIFY(!local.diagnosticSaving());
        QVERIFY(changed.isEmpty() && completed.isEmpty());
        const auto path = dir.filePath("report.txt");
        const auto ignored = dir.filePath("ignored.txt");
        const QString preview = QString::fromUtf8("CPU 74 \xc2\xb0" "C\r\nSecond line\n");
        local.reportText = preview;
        local.writeDiagnosticFile(path, local.reportText, Kind::Report);
        QVERIFY(local.diagnosticSaving());
        local.reportText = "regenerated";
        local.writeDiagnosticFile(ignored, "overlap", Kind::Activity);
        QTRY_COMPARE(completed.size(), 1);
        QVERIFY(completed.takeFirst().at(0).toBool());
        QVERIFY(!local.diagnosticSaving());
        QCOMPARE(changed.size(), 2);
        QVERIFY(!QFile::exists(ignored));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), preview.toUtf8());
        file.close();

        const auto missing = dir.filePath("privateSample/missing.txt");
        local.writeDiagnosticFile(missing, preview, Kind::Activity);
        QTRY_COMPARE(completed.size(), 1);
        const auto failure = completed.takeFirst();
        QVERIFY(!failure.at(0).toBool());
        QVERIFY(failure.at(1).toString().contains("activity log"));
        QVERIFY(!failure.at(1).toString().contains("privateSample"));
        QVERIFY(!local.diagnosticSaving());
        local.writeDiagnosticFile(path, "paused activity", Kind::Activity);
        QTRY_COMPARE(completed.size(), 1);
        QVERIFY(completed.takeFirst().at(0).toBool());
        QCOMPARE(changed.size(), 6);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("paused activity"));
    }

    void diagnosticPrivacyBoundaries_data() {
        QTest::addColumn<QString>("message");
        QTest::addColumn<QString>("privatePart");
        QTest::newRow("socket") << "Disconnected wss://fixture.example/what" << "fixture.example";
        QTest::newRow("broker") << "mqtts://fixture:sample-pass@my-broker.invalid:1883/" << "sample-pass";
        QTest::newRow("camera") << "rtsp://user:local-password@camera.invalid/stream" << "local-password";
        QTest::newRow("short-ipv6") << "Connection to [fd00::9] failed" << "fd00::9";
        QTest::newRow("link-local") << "Connection to [fe80::6%17] failed" << "fe80::6%17";
        QTest::newRow("ipv6-mapped") << "Peer ::ffff:192.168.0.42 disconnected" << "168.0.42";
        QTest::newRow("quoted") << R"({"access_token":"sampleTokenValue"})" << "sampleTokenValue";
        QTest::newRow("nested") << R"({"mqtt_username":"fixtureAccount"})" << "fixtureAccount";
        QTest::newRow("local-path") << R"(Device \\my-host\Family Photos\sample-file.txt)" << "sample-file.txt";
        QTest::newRow("http-auth") << "Authorization: Bearer colourSample" << "colourSample";
        QTest::newRow("settings-code") << "pairing code=379042" << "379042";
        QTest::newRow("assignment") << "api_key=opaqueSample" << "opaqueSample";
        QTest::newRow("user") << "mqtt username=accountSample" << "accountSample";
        QTest::newRow("short-secret") << "password=smallSample" << "smallSample";
        QTest::newRow("key-on-detail") << "Client secret: sampleValue" << "sampleValue";
        QTest::newRow("bearer") << "Bearer fixture-value" << "fixture-value";
        QTest::newRow("private-pin") << "pin: 1234" << "1234";
        QTest::newRow("file") << "file:///C:/Data/sample.pdf" << "sample.pdf";
    }

    void diagnosticPrivacyBoundaries() {
        QFETCH(QString, message);
        QFETCH(QString, privatePart);
        QVERIFY(!DiagnosticReport::activity(message).contains(privatePart));
        const auto log = QJsonArray{message, "2026-11-15T08:07:06 [WHAT] " + message,
                                    "2026-11-15T08:07:07 [WHAT] Connection recovered"};
        const auto report = DiagnosticReport::build({{"logs", log}, {"details", message},
            {"state", QJsonObject{{"status", message}}}});
        QVERIFY(!report.contains(privatePart));
        QVERIFY(report.contains("08:07:07"));
        QVERIFY(report.contains("Connection recovered"));
    }

    void preparedReportOnlyIncludesApprovedSettingsAndConnectionFields() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.settings.setValue("modules/custom/notForDiagnostics", 349293);
        local.settings.setValue("sources/unknownPrivateSource", true);
        local.settings.setValue("modules/obs/poll_ms", 2170);
        local.settings.setValue("sources/media", false);
        local.nvidiaData["devices"] = QJsonArray{QJsonObject{{"name", "Example GPU"}, {"readings", 4},
            {"uuid", "uniqueGpuValue"}, {"private", "sensitiveGpuValue"}}};
        auto homes = local.settings.value("connections/installations").toList();
        QVERIFY(!homes.isEmpty());
        const auto id = homes.first().toMap().value("id").toString();
        auto first = homes.first().toMap();
        first["mqtt"] = QVariantMap{{"username", "fixtureAccount"}, {"host", "fixtureBroker"}};
        first["url"] = "https://fixturehost.invalid";
        homes[0] = first;
        local.settings.setValue("connections/installations", homes);
        local.logLines.append("Failed for fixtureAccount on fixtureBroker / fixturehost.invalid");
        local.installationStates[id] = {{"clients", 1}, {"attemptAt", 111}, {"activeType", "mqtt"},
                                        {"unexpected", "opaqueUserSetting"}};
        local.prepareDiagnosticReport();
        QTRY_VERIFY_WITH_TIMEOUT(!local.diagnosticReportBusy(), 7000);
        const auto text = local.diagnosticReport();
        QVERIFY(text.contains("modules/obs/poll_ms"));
        QVERIFY(text.contains("sources/media"));
        QVERIFY(text.contains("activeType"));
        QVERIFY(text.contains("Example GPU"));
        QVERIFY(!text.contains("uniqueGpuValue"));
        QVERIFY(!text.contains("sensitiveGpuValue"));
        QVERIFY(!text.contains("notForDiagnostics"));
        QVERIFY(!text.contains("unknownPrivateSource"));
        QVERIFY(!text.contains("opaqueUserSetting"));
        QVERIFY(!text.contains("fixtureAccount"));
        QVERIFY(!text.contains("fixtureBroker"));
        QVERIFY(!text.contains("fixturehost.invalid"));
    }

    void diagnosticOptOutReconcilesStaleFiles() {
        QTemporaryDir dir;
        const auto writeMarkers = [&] {
            for (auto key : {"logging.enabled", "dumps.enabled"}) {
                QFile file(dir.filePath(key));
                QVERIFY(file.open(QIODevice::WriteOnly));
            }
        };
        writeMarkers();
        LocalDiagnostics logs(dir.path());
        QVERIFY(logs.setEnabled(false));
        QVERIFY(!QFileInfo::exists(dir.filePath("logging.enabled")));
        QVERIFY(!QFileInfo::exists(dir.filePath("dumps.enabled")));
        writeMarkers();
        QVERIFY(logs.setEnabled(true));
        QVERIFY(!QFileInfo::exists(dir.filePath("dumps.enabled")));
        QVERIFY(logs.setDumpsEnabled(true));
        QVERIFY(QFileInfo::exists(dir.filePath("dumps.enabled")));
        QVERIFY(logs.setEnabled(false));
        QVERIFY(!QFileInfo::exists(dir.filePath("logging.enabled")));
        QVERIFY(!QFileInfo::exists(dir.filePath("dumps.enabled")));
    }

    void diagnosticOptOutRetriesAfterLockedFile() {
        QTemporaryDir dir;
        LocalDiagnostics logs(dir.path());
        const auto file = dir.filePath("dumps.enabled").toStdWString();
        const auto handle = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(handle != INVALID_HANDLE_VALUE);
        const auto result = logs.setEnabled(false);
        CloseHandle(handle);
        QVERIFY(!result);
        QVERIFY(logs.setDumpsEnabled(false));
        QVERIFY(!QFileInfo::exists(dir.filePath("dumps.enabled")));
        QVERIFY(logs.setEnabled(false));
    }

    void diagnosticDirectoryIsNotConsent() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir("logging.enabled"));
        const auto path = dir.path().toStdWString();
        QVERIFY(!CrashDiagnostics::enabled(path.c_str(), L"logging.enabled"));
        CrashDiagnostics::appendAt(path.c_str(), "Windows", "INFO", "disabled");
        QVERIFY(!QFileInfo::exists(dir.filePath("activity.log")));
        LocalDiagnostics logs(dir.path());
        QVERIFY(!logs.setEnabled(true));
        QVERIFY(QFileInfo(dir.filePath("logging.enabled")).isDir());
    }

    void diagnosticPoliciesEndWithSession() {
        QTemporaryDir dir;
        const auto folder = dir.path().toStdWString();
        {
            LocalDiagnostics logs(dir.path());
            QVERIFY(logs.setEnabled(true));
            QVERIFY(logs.setDumpsEnabled(true));
            QVERIFY(CrashDiagnostics::enabled(folder.c_str(), L"logging.enabled"));
            QVERIFY(CrashDiagnostics::enabled(folder.c_str(), L"dumps.enabled"));
        }
        QVERIFY(!CrashDiagnostics::enabled(folder.c_str(), L"logging.enabled"));
        QVERIFY(!CrashDiagnostics::enabled(folder.c_str(), L"dumps.enabled"));
        QCOMPARE(QDir(dir.path()).entryList({"session-*.log"}, QDir::Files).size(), 1);
    }

    void diagnosticDumpConsentRequiresLocalLogging() {
        QTemporaryDir dir;
        Controller local(dir.path(), true, nullptr, Controller::ProfileMode::Isolated);
        local.setCrashDumpsEnabled(true);
        QVERIFY(!local.crashDumpsEnabled());
        local.setDiagnosticLogging(true);
        local.setCrashDumpsEnabled(true);
        QVERIFY(local.crashDumpsEnabled());
        local.setDiagnosticLogging(false);
        QVERIFY(!local.crashDumpsEnabled());
        local.setDiagnosticLogging(true);
        QVERIFY(!local.crashDumpsEnabled());
    }

    void diagnosticActivityRespectsLastBytes() {
        QTemporaryDir dir;
        LocalDiagnostics logs(dir.path());
        QVERIFY(logs.setEnabled(true));
        QFile file(dir.filePath("activity.log"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(4 * 1024 * 1024 - 1));
        file.close();
        CrashDiagnostics::appendAt(dir.path().toStdWString().c_str(), "WHAT", "INFO", "fixture");
        QCOMPARE(file.size(), 4 * 1024 * 1024 - 1);
    }
