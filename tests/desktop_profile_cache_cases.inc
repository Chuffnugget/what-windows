    void cachedProfileSelectionRevalidatesChangedFiles()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        QVERIFY(store.saveProfile("B", profile("B", "before")));
        const auto path = store.profileFilePathForName("B");
        const auto replace = [&](const QString &id) {
            const auto document = QJsonObject::fromVariantMap(profile("B", id));
            return DesktopLayoutYaml::write(path, DesktopLayoutYaml::profileDocument(document)).isEmpty();
        };
        QVERIFY(replace("new-card"));
        QVERIFY(store.selectProfile("B"));
        QCOMPARE(firstId(store.loadProfile("B")), "new-card");
        QVERIFY(store.selectProfile("default"));

        // A same-size edit should also refresh. Give it a distinct time even on coarse filesystems.
        const auto previous = QFileInfo(path).lastModified();
        const auto previousSize = QFileInfo(path).size();
        QVERIFY(replace("old-card"));
        QCOMPARE(QFileInfo(path).size(), previousSize);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(previous.addDays(-1), QFileDevice::FileModificationTime));
        file.close();
        QVERIFY(store.selectProfile("B"));
        QCOMPARE(firstId(store.loadProfile("B")), "old-card");
        QVERIFY(store.save("ui.refresh", 750));
        QVERIFY(store.selectProfile("default"));
        QVERIFY(store.flushPendingWrites());

        const QByteArray broken("{broken profile");
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(broken), broken.size());
        file.close();
        QVERIFY(!store.selectProfile("B"));
        QCOMPARE(store.currentProfileName(), "default");
        QVERIFY(store.flushPendingWrites());
        QCOMPARE(bytes(path), broken);
        QVERIFY(replace("repaired"));
        QVERIFY(store.selectProfile("B"));
        QCOMPARE(firstId(store.loadProfile("B")), "repaired");
        QVERIFY(store.selectProfile("default"));
        QVERIFY(QFile::remove(path));
        QVERIFY(!store.selectProfile("B"));
        QVERIFY(!QFileInfo::exists(path));
    }

    void cachedProfileSelectionKeepsUncommittedEdits()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        QVERIFY(store.saveProfile("B", profile("B", "initial")));
        const auto path = store.profileFilePathForName("B");
        QVERIFY(store.queueProfileSave("B", profile("B", "pending")));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QSemaphore release;
        std::atomic_bool timedOut = false;
        QMetaObject::invokeMethod(store.writer_, [&] {
            if (!release.tryAcquire(1, 3000)) timedOut = true;
        }, Qt::QueuedConnection);
        const bool retained = store.selectProfile("B") && store.selectProfile("default")
            && store.selectProfile("B") && firstId(store.loadProfile("B")) == "pending";
        release.release();
        QVERIFY(store.flushPendingWrites());
        QVERIFY(retained && !timedOut);

        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        QVERIFY(store.queueProfileSave("B", profile("B", "retry")));
        QVERIFY(store.selectProfile("default"));
        QVERIFY(!store.flushPendingWrites());
        QVERIFY(QDir().rmdir(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(store.selectProfile("B"));
        QCOMPARE(firstId(store.loadProfile("B")), "retry");
        QVERIFY(store.flushPendingWrites());
        QString error;
        QCOMPARE(firstId(DesktopLayoutYaml::readLocalProfile(path, error).toVariantMap()), "retry");
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void dashboardReplacementPreservesExternalEdits()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        const auto path = store.profileFilePathForName("default");
        QVERIFY(store.saveProfile("default", profile("default", "reviewed")));
        const auto stamp = QFileInfo(path).lastModified();
        const auto original = bytes(path);
        const auto replacement = profile("default", "from-ha");
        // A second editor can preserve both the size and the file modification time.
        const auto edited = QByteArray(original).replace("reviewed", "external");
        QVERIFY(edited != original);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(edited), edited.size());
        file.close();
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(stamp, QFileDevice::FileModificationTime));
        file.close();
        QCOMPARE(QFileInfo(path).lastModified(), stamp);
        QVERIFY(!store.saveProfile("default", replacement));
        QVERIFY(store.lastError().contains("outside WHAT"));
        QVERIFY(store.flushPendingWrites());
        QCOMPARE(bytes(path), edited);
        QCOMPARE(firstId(store.loadProfile("default")), "reviewed");

        // A detected conflict invalidates even a matching navigation stamp.
        QVERIFY(store.saveProfile("other", profile("other", "other-id")));
        QVERIFY(store.selectProfile("other"));
        QVERIFY(store.selectProfile("default"));
        QCOMPARE(firstId(store.loadProfile("default")), "external");
        QVERIFY(store.saveProfile("default", replacement));
        QCOMPARE(firstId(store.loadProfile("default")), "from-ha");
    }

    void queuedAutosavePreservesExternalEdits()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        const auto path = store.profileFilePathForName("default");
        QVERIFY(store.queueProfileSave("default", profile("default", "local")));
        // A save barrier must not silently discard malformed edits either.
        const QByteArray broken("{incomplete");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(broken), broken.size());
        file.close();
        QVERIFY(!store.flushPendingWrites());
        QVERIFY(!store.saveProfile("default", profile("default", "replacement")));
        QCOMPARE(bytes(path), broken);
        QCOMPARE(firstId(store.loadProfile("default")), "local");
        QVERIFY(file.rename(path + ".external"));
        QVERIFY(store.flushPendingWrites());
        QString error;
        QCOMPARE(firstId(DesktopLayoutYaml::readLocalProfile(path, error).toVariantMap()), "local");
        QCOMPARE(bytes(path + ".external"), broken);
    }

    void profileWriteRetryDiscardsObsoleteErrors()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        const auto path = store.profileFilePathForName("default");
        QSignalSpy errors(&store, &DesktopSettingsStore::persistenceError);
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        QVERIFY(store.save("ui.refresh", 200));
        QVERIFY(!store.flushPendingWrites());
        QVERIFY(!errors.isEmpty());
        QVERIFY(QDir().rmdir(path));
        QVERIFY(store.flushPendingWrites());
        errors.clear();
        QCoreApplication::sendPostedEvents(&store, QEvent::MetaCall);
        QVERIFY(errors.isEmpty());

        // A later write to another path must not mask a genuine error.
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        QVERIFY(store.save("ui.refresh", 300));
        store.dispatchPendingWrites();
        QVERIFY(store.queueProfileSave("B", profile("B", "other")));
        store.dispatchPendingWrites();
        QMetaObject::invokeMethod(store.writer_, [] {}, Qt::BlockingQueuedConnection);
        QCoreApplication::sendPostedEvents(&store, QEvent::MetaCall);
        QCOMPARE(errors.size(), 1);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(store.flushPendingWrites());
    }
