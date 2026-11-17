#define WHAT_DESKTOP_QML_URL "qrc:/qt/qml/WHAT/Desktop/"
#include <QApplication>
#include <QFile>
#include <QVector4D>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include "modules/desktop/DesktopBackend.h"
#include "modules/desktop/DesktopArchive.h"
#include "modules/desktop/DesktopSettingsStore.h"

namespace {
QByteArray bytes(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}
QVariantMap profile(const QString &name, const QString &id = {})
{
    QVariantList widgets;
    if (!id.isEmpty()) widgets.append(QVariantMap{
        {"idKey", id}, {"kind", "Performance"}, {"title", "Performance"},
        {"posX", 40}, {"posY", 40}, {"w", 320}, {"h", 300}, {"settings", QVariantMap{}}
    });
    return {{"profile", QVariantMap{{"name", name}, {"version", 1}}},
            {"settings", QVariantMap{{"ui.refresh", 1000}, {"ui.accent", "blue"}}}, {"widgets", widgets}};
}
QString firstId(const QVariantMap &document)
{
    const auto widgets = document.value("widgets").toList();
    return widgets.isEmpty() ? QString() : widgets.first().toMap().value("idKey").toString();
}
QQuickItem *visualChild(QQuickItem *parent, const QString &name)
{
    for (auto *child : parent->childItems()) {
        if (child->objectName() == name) return child;
        if (auto *found = visualChild(child, name)) return found;
    }
    return nullptr;
}
struct Scene {
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QObject> object;
    QString errors;
    QStringList warnings;
    Scene(DesktopBackend &backend, const QString &file = "WidgetBoard.qml", const QVariantMap &initial = {})
    {
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &messages) {
            for (const auto &message : messages) warnings.append(message.toString());
        });
        engine.rootContext()->setContextProperty("backendManager", &backend);
        QQmlComponent component(&engine, QUrl(QStringLiteral(WHAT_DESKTOP_QML_URL "") + file));
        object.reset(component.createWithInitialProperties(initial));
        errors = component.errorString();
        if (object && file == "WidgetBoard.qml") object->setProperty("editMode", true);
        if (object && file == "WidgetCard.qml") object->setProperty("editable", true);
        if (auto *item = qobject_cast<QQuickItem *>(object.get())) {
            window.resize(1280, 800);
            item->setParentItem(window.contentItem());
            window.show();
        }
    }
    QJSValue call(const QString &name, const QJSValueList &args = {})
    {
        auto self = engine.newQObject(object.get());
        return self.property(name).callWithInstance(self, args);
    }
};
}

class ChuffHudTests : public QObject
{
    Q_OBJECT
    QTemporaryDir settingsDirectory_;
private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("WhatDesktopTests");
        QCoreApplication::setApplicationName("WhatDesktopTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory_.path());
#ifdef Q_OS_WIN
        // The offscreen platform does not discover Windows system fonts.
        // Load the application's actual fonts without accessing the desktop.
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisb.ttf");
        QFont font("Segoe UI");
        font.setPixelSize(13);
        QApplication::setFont(font);
#endif
    }

    void profileEditorKeepsSelectionWhileNamingCopy() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "widgets/ProfilesWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *name = scene.object->findChild<QObject *>("desktopProfileName");
        auto *copy = scene.object->findChild<QObject *>("desktopDuplicateProfile");
        auto *rename = scene.object->findChild<QObject *>("desktopRenameProfile");
        QVERIFY(name && copy && rename);
        name->setProperty("text", "Copied");
        QCOMPARE(scene.object->property("selectedProfile").toString(), QString("default"));
        QVERIFY(QMetaObject::invokeMethod(copy, "clicked"));
        QTRY_VERIFY(!backend.transferBusy());
        QVERIFY(backend.listProfiles().contains("Copied"));
        scene.object->setProperty("selectedProfile", "Copied");
        name->setProperty("text", "Renamed");
        QVERIFY(QMetaObject::invokeMethod(rename, "clicked"));
        QTRY_VERIFY(!backend.transferBusy());
        QVERIFY(backend.listProfiles().contains("Renamed"));
        QVERIFY(!backend.listProfiles().contains("Copied"));
        QVERIFY(backend.listProfiles().contains("default"));
    }

    void archivesRoundTripEveryProfileAndWidgetState() {
        QTemporaryDir source, restored;
        DesktopBackend backend(nullptr, source.path());
        QVERIFY(backend.saveProfile("Gaming", profile("Gaming", "temp")));
        QVERIFY(backend.saveProfile("Work", profile("Work", "clock")));
        QVERIFY(backend.saveSetting("profile.current", "Gaming"));
        QVERIFY(backend.saveSetting("profile.default", "Work"));
        QVERIFY(backend.flushPendingWrites());
        QSettings state(backend.widgetSettingsFile().toLocalFile(), QSettings::IniFormat);
        state.setValue("WHAT Desktop/Gaming/WidgetCard/temp/collapsed", true);
        state.setValue("WHAT Desktop/Gaming/WidgetCard/temp/expandedHeight", 480);
        state.sync();
        QString error;
        const auto bundle = DesktopArchive::capture(source.path(), error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(DesktopArchive::valid(bundle));
        QCOMPARE(bundle["profiles"].toArray().size(), 3);
        const auto target = restored.filePath("desktop");
        QCOMPARE(DesktopArchive::prepare(target, bundle), QString());
        QCOMPARE(DesktopArchive::capture(target, error), bundle);
        QVERIFY(backend.duplicateProfile("Gaming", "Copied"));
        QTRY_VERIFY(!backend.transferBusy());
        QVERIFY(backend.duplicateProfile("Copied", "Renamed", true));
        QTRY_VERIFY(!backend.transferBusy());
        QVERIFY(!backend.listProfiles().contains("Copied"));
        QVERIFY(backend.listProfiles().contains("Renamed"));
        QSignalSpy completed(&backend, &DesktopBackend::transferResult);
        const auto path = restored.filePath("gaming.whatdesktop");
        backend.exportProfile("Gaming", path);
        QTRY_COMPARE(completed.count(), 1);
        QVERIFY(completed.last()[1].toBool());
        const auto portable = DesktopArchive::readProfile(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(portable["widgetState"].toObject()["temp"].toObject()["collapsed"].toBool());
        backend.importProfile(path);
        QTRY_COMPARE(completed.count(), 2);
        QVERIFY(completed.last()[1].toBool());
        QVERIFY(backend.listProfiles().contains("Gaming 2"));
        QCOMPARE(backend.loadSetting("profile.current").toString(), QString("Gaming"));
        auto invalid = bundle;
        auto entries = invalid["profiles"].toArray();
        auto document = entries.first().toObject();
        document["profile"] = QJsonObject{{"name", "../escape"}, {"version", 1}};
        entries[0] = document; invalid["profiles"] = entries;
        QVERIFY(!DesktopArchive::valid(invalid));
        QVERIFY(!DesktopArchive::prepare(restored.filePath("rejected"), invalid).isEmpty());
        QVERIFY(!QFileInfo::exists(restored.filePath("rejected")));
    }

    void profilesBackUpWithExistingLongNames() {
        QTemporaryDir source, restored;
        DesktopBackend backend(nullptr, source.path());
        const QString name(101, 'a');
        QVERIFY(backend.saveProfile(name, profile(name)));
        QVERIFY(backend.saveSetting("profile.current", name));
        QVERIFY(!backend.saveProfile(QString(251, 'a'), profile("too long")));
        QVERIFY(!backend.saveProfile("CON", profile("reserved")));
        QString error;
        const auto bundle = DesktopArchive::capture(source.path(), error);
        QVERIFY2(DesktopArchive::valid(bundle), qPrintable(error));
        QCOMPARE(bundle["current"].toString(), name);
        const QString target = restored.filePath("desktop");
        QCOMPARE(DesktopArchive::prepare(target, bundle), QString());
        QCOMPARE(DesktopArchive::capture(target, error), bundle);
    }

    void unsupportedProfileDoesNotBlockSharingHealthyLayouts() {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        const QString future = directory.filePath("profiles/Future.yaml");
        const auto document = QJsonObject{{"profile", QJsonObject{{"name","Future"},{"version",2}}},
                                          {"settings",QJsonObject{}}, {"widgets",QJsonArray{}}};
        QFile file(future);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const auto original = QJsonDocument(document).toJson();
        QCOMPARE(file.write(original), original.size());
        file.close();
        QString error;
        QVERIFY(DesktopArchive::capture(directory.path(), error).isEmpty());
        QVERIFY2(error.contains("Future") && error.contains("version"), qPrintable(error));
        QSignalSpy finished(&backend, &DesktopBackend::transferResult);
        backend.exportProfile("default", directory.filePath("good.whatdesktop"));
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.last()[1].toBool());
        QVERIFY(backend.duplicateProfile("default", "Copy"));
        QTRY_COMPARE(finished.size(), 2);
        QVERIFY(finished.last()[1].toBool());
        QVERIFY(backend.duplicateProfile("Copy", "Renamed", true));
        QTRY_COMPARE(finished.size(), 3);
        QVERIFY(finished.last()[1].toBool());
        QVERIFY(backend.listProfiles().contains("Renamed"));
        QVERIFY(!backend.listProfiles().contains("Copy"));
        QCOMPARE(bytes(future), original);
    }

    void renamePreservesEditsMadeWhileReading() {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("Work", profile("Work", "old")));
        QSignalSpy finished(&backend, &DesktopBackend::transferResult);
        QVERIFY(backend.duplicateProfile("Work", "Renamed", true));
        QVERIFY(backend.saveProfile("Work", profile("Work", "new-widget")));
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(!finished.last()[1].toBool());
        QCOMPARE(firstId(backend.loadProfile("Work")), QString("new-widget"));
        QVERIFY(!backend.listProfiles().contains("Renamed"));
    }

    void homeIsUniqueAndLegacyLinksAreRedirected() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto home = scene.call("addWidget", {"HomeMarker"}).toString();
        QCOMPARE(scene.call("addWidget", {"HomeMarker"}).toString(), home);
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().size(), 1);
        QVariantList legacy{
            QVariantMap{{"idKey", "home-a"}, {"kind", "HomeMarker"}},
            QVariantMap{{"idKey", "home-b"}, {"kind", "HomeMarker"}, {"settings", QVariantMap{{"primary", true}}}},
            QVariantMap{{"idKey", "link"}, {"kind", "JumpLink"}, {"settings", QVariantMap{{"targetIdKey", "home-a"}}}}
        };
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(legacy), false});
        const auto normalized = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(normalized.size(), 2);
        QCOMPARE(scene.call("homeMarkerIdKey").toString(), QString("home-b"));
        QCOMPARE(normalized.last().toMap()["settings"].toMap()["targetIdKey"].toString(), QString("home-b"));
    }

    void useModeLocksMovementAndProfileSwitchResetsEditing() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.object->setProperty("editMode", false);
        // Locate the delegate by its public model identity.
        auto *world = scene.object->findChild<QQuickItem *>("world");
        Q_UNUSED(world);
        QQuickItem *item = nullptr;
        auto find = [&](auto &&self, QQuickItem *parent) -> void {
            for (auto *child : parent->childItems()) {
                if (child->property("modelId").toString() == id) item = child;
                self(self, child);
            }
        };
        find(find, qobject_cast<QQuickItem *>(scene.object.get()));
        QVERIFY(item);
        QTRY_VERIFY(item->property("_spawnStarted").toBool());
        QTest::qWait(300);
        const auto original = item->position();
        const auto point = item->mapToScene(QPointF(30, 20)).toPoint();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        QTest::mouseMove(&scene.window, point + QPoint(100, 30), 20);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, point + QPoint(100, 30));
        QCOMPARE(item->position(), original);
        scene.object->setProperty("editMode", true);
        QVERIFY(item->property("editable").toBool());
        QVERIFY(backend.saveProfile("Other", profile("Other", "other")));
        QVERIFY(backend.saveSetting("profile.current", "Other"));
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("Other"));
        QVERIFY(!scene.object->property("editing").toBool());
    }

    void settingChangesAreBatchedAndNoOpsAreSilent()
    {
        QTemporaryDir directory;
        DesktopSettingsStore store(nullptr, directory.path());
        const auto path = store.profileFilePathForName("default");
        const auto original = bytes(path);
        QSignalSpy changed(&store, &DesktopSettingsStore::changed);
        QVERIFY(store.save("ui.refresh", 1000));
        QCOMPARE(changed.count(), 0);
        QVERIFY(store.save("ui.refresh", 200));
        QVERIFY(store.save("ui.refresh", 300));
        QCOMPARE(bytes(path), original);
        QCOMPARE(changed.count(), 2);
        QVERIFY(store.flushPendingWrites());
        const auto written = QJsonDocument::fromJson(bytes(path)).toVariant().toMap();
        QCOMPARE(written.value("settings").toMap().value("ui.refresh").toInt(), 300);
    }

    void corruptProfileIsPreserved()
    {
        QTemporaryDir directory;
        QString path;
        { DesktopSettingsStore store(nullptr, directory.path()); path = store.profileFilePathForName("default"); }
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{broken profile");
        file.close();
        {
            DesktopSettingsStore store(nullptr, directory.path());
            QVERIFY(!store.lastError().isEmpty());
            QVERIFY(!store.save("ui.refresh", 200));
            QVERIFY(!store.saveProfile("default", profile("default")));
        }
        QCOMPARE(bytes(path), QByteArray("{broken profile"));
    }

    void corruptGlobalConfigurationIsPreserved()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath("global.yaml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not json");
        file.close();
        { DesktopSettingsStore store(nullptr, directory.path()); QVERIFY(!store.save("ui.refresh", 50)); }
        QCOMPARE(bytes(file.fileName()), QByteArray("not json"));
    }

    void failedWriteIsReportedAndRetrySucceeds()
    {
        QTemporaryDir directory;
        DesktopSettingsStore store(nullptr, directory.path());
        const auto path = store.profileFilePathForName("default");
        // A directory at the destination makes atomic replacement fail on every platform.
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        QSignalSpy errors(&store, &DesktopSettingsStore::persistenceError);
        QVERIFY(store.save("ui.refresh", 500));
        QVERIFY(!store.flushPendingWrites());
        QVERIFY(errors.count() > 0);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(store.save("ui.refresh", 500));
        QVERIFY(store.flushPendingWrites());
        QCOMPARE(QJsonDocument::fromJson(bytes(path)).toVariant().toMap()
                     .value("settings").toMap().value("ui.refresh").toInt(), 500);
    }

    void deleteActiveDefaultDoesNotRecreateIt()
    {
        QTemporaryDir directory;
        DesktopSettingsStore store(nullptr, directory.path());
        QVERIFY(store.saveProfile("custom", profile("custom", "old-card")));
        QVERIFY(store.save("profile.current", "custom"));
        QVERIFY(store.save("profile.default", "custom"));
        QVERIFY(store.save("ui.refresh", 250));
        QVERIFY(store.deleteProfile("custom"));
        QVERIFY(store.flushPendingWrites());
        QCOMPARE(store.currentProfileName(), QString("default"));
        QCOMPARE(store.load("profile.default").toString(), QString("default"));
        QVERIFY(!QFile::exists(store.profileFilePathForName("custom")));
    }

#ifdef Q_OS_WIN
    void caseVariantsShareOneProfileCache()
    {
        QTemporaryDir directory;
        DesktopSettingsStore store(nullptr, directory.path());
        QVERIFY(store.saveProfile("MixedCase", profile("MixedCase", "keep-me")));
        QVERIFY(store.save("profile.current", "mixedcase"));
        QCOMPARE(store.currentProfileName(), QString("MixedCase"));
        QVERIFY(store.save("ui.refresh", 321));
        QVERIFY(store.save("profile.current", "MIXEDCASE"));
        QCOMPARE(store.load("ui.refresh").toInt(), 321);
        QCOMPARE(store.loadProfile("mixedcase").value("settings").toMap().value("ui.refresh").toInt(), 321);
        QVERIFY(store.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        QCOMPARE(reloaded.load("ui.refresh").toInt(), 321);
        QCOMPARE(firstId(reloaded.loadProfile("MIXEDCASE")), QString("keep-me"));
    }
#endif

    void autosaveCannotCrossProfileBoundary()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("A", profile("A", "a-card")));
        QVERIFY(backend.saveProfile("B", profile("B", "b-card")));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.call("_persistCardMoved", {"a-card", 250, 180});
        QVERIFY(backend.saveSetting("profile.current", "B"));
        QTRY_COMPARE_WITH_TIMEOUT(scene.object->property("_activeProfileName").toString(), QString("B"), 1500);
        QTest::qWait(600);
        QVERIFY(backend.flushPendingWrites());
        QCOMPARE(firstId(backend.loadProfile("A")), QString("a-card"));
        QCOMPARE(firstId(backend.loadProfile("B")), QString("b-card"));
        QVERIFY(backend.loadProfile("A").value("widgets").toList().first().toMap().value("posX").toDouble() > 200);
    }

    void rapidProfileSwitchAppliesLatestDestination()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("A", profile("A", "a-card")));
        QVERIFY(backend.saveProfile("B", profile("B", "b-card")));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QVERIFY(backend.saveSetting("profile.current", "B"));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("_exitRunning").toBool(), 1500);
        QCOMPARE(scene.object->property("_activeProfileName").toString(), QString("A"));
        const auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.first().toMap().value("idKey").toString(), QString("a-card"));
    }

    void autosavePreservesAllSettings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveSetting("ha.host", "https://test.invalid"));
        QVERIFY(backend.saveSetting("ha.token", "test-only-token"));
        QVERIFY(backend.saveSetting("future.setting", "preserve-me"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.call("addWidget", {"Performance"});
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        QCOMPARE(reloaded.load("ha.host").toString(), QString("https://test.invalid"));
        QCOMPARE(reloaded.load("ha.token").toString(), QString("test-only-token"));
        QCOMPARE(reloaded.load("future.setting").toString(), QString("preserve-me"));
    }

    void emptyProfileDoesNotFallBackToDefault()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "default-card")));
        QVERIFY(backend.saveProfile("empty", profile("empty")));
        QVERIFY(backend.saveSetting("profile.current", "empty"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QCOMPARE(scene.object->property("_activeProfileName").toString(), QString("empty"));
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().size(), 0);
    }

    void homeMarkerFollowsItsCurrentPositionIncludingZero()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        QTRY_COMPARE(board.object->property("width").toDouble(), 1280.0);
        const auto id = board.call("addWidget", {"HomeMarker"}).toString();
        auto *card = visualChild(board.window.contentItem(), "card-" + id);
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *marker = loader->property("item").value<QObject *>();
        board.object->setProperty("snapToGrid", false);
        board.call("_persistCardMoved", {id, -board.call("measuredJumpWidth", {"Home"}).toNumber()/2, -272});
        board.call("patchWidgetSettings", {id, board.engine.toScriptValue(QVariantMap{{"homeX", 9000}, {"homeY", 8000}})});
        board.call("centerOnWorldPoint", {700, 500});
        QVERIFY(QMetaObject::invokeMethod(marker, "goHome"));
        QVERIFY(board.object->property("navigationRunning").toBool());
        QTRY_VERIFY(!board.object->property("navigationRunning").toBool());
        QCOMPARE(board.object->property("currentCenterX").toDouble(), 0.0);
        QCOMPARE(board.object->property("currentCenterY").toDouble(), -250.0);
        QVERIFY2(board.warnings.isEmpty(), qPrintable(board.warnings.join('\n')));
    }

    void hiddenPerformanceWidgetStopsSampling()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/HUDPerformanceWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("renderedFrames").toInt() > 0);
        scene.object->setProperty("visible", false);
        const auto frames = scene.object->property("renderedFrames").toInt();
        QTest::qWait(100);
        QCOMPARE(scene.object->property("renderedFrames").toInt(), frames);
    }


    void removalIsSavedBeforeAnimationCompletes()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("A", profile("A", "remove-me")));
        QVERIFY(backend.saveProfile("B", profile("B", "keep-me")));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.call("requestRemoveWidget", {"remove-me"});
        QVERIFY(backend.saveSetting("profile.current", "B"));
        QVERIFY(backend.flushPendingWrites());
        QVERIFY(backend.loadProfile("A").value("widgets").toList().isEmpty());
        QCOMPARE(firstId(backend.loadProfile("B")), QString("keep-me"));
    }

    void removalIsSavedOnImmediateShutdownFlush()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "remove-me")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.call("requestRemoveWidget", {"remove-me"});
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        QVERIFY(backend.loadProfile("default").value("widgets").toList().isEmpty());
    }

    void loadedContentSurvivesPanAndCollapse()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "retained-card")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *card = visualChild(scene.window.contentItem(), "card-retained-card");
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        QPointer<QObject> content = loader->property("item").value<QObject *>();
        scene.call("panBy", {5000, 5000});
        QVERIFY(!card->property("inViewport").toBool());
        QTest::qWait(50);
        QVERIFY(content);
        QCOMPARE(loader->property("item").value<QObject *>(), content.data());
        scene.call("panBy", {-5000, -5000});
        QVERIFY(card->property("inViewport").toBool());
        card->setProperty("collapsed", true);
        QTest::qWait(50);
        QCOMPARE(loader->property("item").value<QObject *>(), content.data());
    }

    void initiallyOffscreenContentLoadsOnlyOnApproach()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "distant-card");
        auto widgets = document.value("widgets").toList();
        auto cardData = widgets.first().toMap();
        cardData.insert("posX", 5000);
        widgets[0] = cardData;
        document.insert("widgets", widgets);
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *card = visualChild(scene.window.contentItem(), "card-distant-card");
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(loader);
        QTest::qWait(50);
        QVERIFY(!loader->property("active").toBool());
        QVERIFY(!loader->property("item").value<QObject *>());
        scene.call("centerOnWorldPoint", {5100, 100});
        QTRY_VERIFY(loader->property("item").value<QObject *>());
    }


    void profileNamesAreCanonicalBeforeOverwriteChecks()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("a_b", profile("a_b", "keep-me")));
        QVERIFY(backend.saveSetting("profile.current", "a_b"));
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        Scene profiles(backend, "widgets/ProfilesWidget.qml", {{"board", QVariant::fromValue(board.object.get())}});
        QVERIFY2(profiles.object, qPrintable(profiles.errors));
        profiles.call("saveProfile", {" a/b "});
        QCOMPARE(firstId(backend.loadProfile("a_b")), QString("keep-me"));
        QCOMPARE(backend.loadSetting("profile.current").toString(), QString("a_b"));
    }

    void accentUpdatesExistingCardsAndControlsAcrossProfiles()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "accent-card")));
        auto second = profile("second", "second-card");
        second["settings"] = QVariantMap{{"ui.accent", "purple"}};
        QVERIFY(backend.saveProfile("second", second));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *card = visualChild(scene.window.contentItem(), "card-accent-card");
        auto *grid = visualChild(scene.window.contentItem(), "boardGrid");
        QVERIFY(card && grid);
        QQmlComponent buttonComponent(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "controls/ActionButton.qml"));
        std::unique_ptr<QObject> button(buttonComponent.createWithInitialProperties({{"primary", true}}));
        QVERIFY2(button, qPrintable(buttonComponent.errorString()));
        auto *background = button->property("background").value<QObject *>();
        QVERIFY(background);
        QCOMPARE(background->property("color").value<QColor>(), backend.accentColor());
        QSignalSpy changes(&backend, &DesktopBackend::accentColorChanged);
        QVERIFY(backend.saveSetting("ui.accent", "green"));
        QCOMPARE(changes.count(), 1);
        const auto green = QColor("#94d4af");
        QCOMPARE(backend.accentColor(), green);
        QCOMPARE(card->property("accent").value<QColor>(), green);
        QCOMPARE(background->property("color").value<QColor>(), green);
        QCOMPARE(grid->property("u_dragLight").value<QVector4D>().toVector3D(), QVector3D(green.redF(), green.greenF(), green.blueF()));
        QVERIFY(backend.saveSetting("ui.accent", "green"));
        QCOMPARE(changes.count(), 1);
        QVERIFY(backend.saveSetting("profile.current", "second"));
        const auto purple = QColor("#c6b2e8");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "card-second-card"));
        card = visualChild(scene.window.contentItem(), "card-second-card");
        QCOMPARE(backend.accentColor(), purple);
        QCOMPARE(card->property("accent").value<QColor>(), purple);
        QCOMPARE(background->property("color").value<QColor>(), purple);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void splashContentIsDestroyedAfterIntro()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *loader = scene.object->findChild<QObject *>("splashVisuals");
        QVERIFY(loader);
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        QVERIFY(!loader->property("active").toBool());
        QVERIFY(!loader->property("item").value<QObject *>());
    }

    void themedWidgetsAndControlsLoadWithoutQmlWarnings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        const QStringList files{
            "widgets/SettingsWidget.qml", "widgets/GridSettingsWidget.qml",
            "widgets/ProfilesWidget.qml",
            "widgets/HomeMarkerWidget.qml", "widgets/JumpLinkWidget.qml",
            "widgets/HUDPerformanceWidget.qml", "controls/ChoiceBox.qml",
            "controls/OptionCheckBox.qml", "controls/ValueSlider.qml",
            "controls/ActionButton.qml", "controls/InputField.qml",
            "contexts/WidgetContext.qml", "contexts/ContextMenu1.qml"
        };
        for (const auto &file : files) {
            Scene scene(backend, file);
            QVERIFY2(scene.object, qPrintable(file + ": " + scene.errors));
            QTest::qWait(30);
            QVERIFY2(scene.warnings.isEmpty(), qPrintable(file + ": " + scene.warnings.join('\n')));
        }
    }

    void legacyDefaultGridAdoptsWhatButCustomGridIsPreserved()
    {
        QTemporaryDir directory;
        {
            DesktopSettingsStore store(nullptr, directory.path());
            auto legacy = profile("legacy");
            QVariantMap colours{{"board.gridBgHex", "#2f2f2f"},
                                {"board.gridMinorHex", "#3a3a3a"},
                                {"board.gridMajorHex", "#444444"}};
            legacy.insert("settings", colours);
            QVERIFY(store.saveProfile("legacy", legacy));
            colours.insert("board.gridBgHex", "#123456");
            legacy.insert("settings", colours);
            QVERIFY(store.saveProfile("custom", legacy));
        }
        DesktopSettingsStore store(nullptr, directory.path());
        const auto legacy = store.loadProfile("legacy").value("settings").toMap();
        QCOMPARE(legacy.value("board.gridBgHex").toString(), QString("#10151e"));
        QCOMPARE(legacy.value("board.gridMinorHex").toString(), QString("#16212b"));
        const auto custom = store.loadProfile("custom").value("settings").toMap();
        QCOMPARE(custom.value("board.gridBgHex").toString(), QString("#123456"));
        QCOMPARE(custom.value("board.gridMinorHex").toString(), QString("#3a3a3a"));
    }

    void configurationToolsMoveToInspectorWithoutLosingSettings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "display-card");
        auto settings = document.value("settings").toMap();
        settings.insert("ha.host", "https://example.invalid");
        settings.insert("board.gridSize", 35);
        settings.insert("custom.keep", "unchanged");
        document.insert("settings", settings);
        auto widgets = document.value("widgets").toList();
        for (const auto &kind : {"Settings", "GridSettings", "Profiles", "HomeAssistant"}) {
            auto config = widgets.first().toMap();
            config.insert("idKey", kind);
            config.insert("kind", kind);
            widgets.append(config);
        }
        document.insert("widgets", widgets);
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().size(), 2);
        QVERIFY(scene.call("addWidget", {"HomeAssistant"}).toString().isEmpty());
        QVERIFY(backend.metaObject()->indexOfProperty("haStatus") < 0);
        QVERIFY(backend.metaObject()->indexOfMethod("connectHomeAssistant(QString,QString)") < 0);
        scene.call("addWidget", {"Settings"});
        QCOMPARE(scene.object->property("inspectorPage").toString(), QString("settings"));
        QVERIFY(scene.object->property("inspectorOpen").toBool());
        QCOMPARE(scene.object->property("widgetCount").toInt(), 2);
        QTest::qWait(450);
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default");
        QCOMPARE(saved.value("widgets").toList().size(), 2);
        for (auto it = settings.cbegin(); it != settings.cend(); ++it)
            QCOMPARE(saved.value("settings").toMap().value(it.key()), it.value());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void addedWidgetsAvoidOccupiedSpaceIncludingTallCards()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "large-card");
        auto widgets = document.value("widgets").toList();
        auto large = widgets.first().toMap();
        large.insert("posX", 0); large.insert("posY", 0);
        large.insert("w", 1200); large.insert("h", 1600);
        widgets[0] = large; document.insert("widgets", widgets);
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        for (int i = 0; i < 7; ++i) QVERIFY(!scene.call("addWidget", {"JumpLink"}).toString().isEmpty());
        widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), 8);
        for (int i = 0; i < widgets.size(); ++i) {
            const auto a = widgets[i].toMap();
            const QRectF ra(a["posX"].toDouble(), a["posY"].toDouble(), a["w"].toDouble(), a["h"].toDouble());
            for (int j = i + 1; j < widgets.size(); ++j) {
                const auto b = widgets[j].toMap();
                const QRectF rb(b["posX"].toDouble(), b["posY"].toDouble(), b["w"].toDouble(), b["h"].toDouble());
                QVERIFY2(!ra.intersects(rb), "New widgets must not overlap existing cards");
            }
        }
    }

    void tidyUndoAndInspectorGeometrySurviveManualDrag()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto first = scene.call("addWidget", {"Performance"}).toString();
        scene.call("addWidget", {"JumpLink"});
        auto *card = visualChild(scene.window.contentItem(), "card-" + first);
        QVERIFY(card);
        card->setX(97); card->setY(211);
        QVERIFY(QMetaObject::invokeMethod(card, "moved", Q_ARG(qreal, 97), Q_ARG(qreal, 211)));
        scene.call("selectWidget", {first});
        scene.call("sizeSelected", {480, 320});
        QCOMPARE(card->width(), 480.0);
        QCOMPARE(card->height(), 320.0);
        const auto original = scene.call("getWidgetsSnapshot").toVariant().toList();
        scene.call("tidyLayout");
        const auto tidy = scene.call("getWidgetsSnapshot").toVariant().toList();
        QVERIFY(tidy != original);
        QCOMPARE(card->x(), tidy.first().toMap()["posX"].toDouble());
        scene.call("undoTidyLayout");
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList(), original);
        QCOMPARE(card->x(), original.first().toMap()["posX"].toDouble());
        scene.call("moveSelected", {720, 440});
        QCOMPARE(card->x(), 720.0); QCOMPARE(card->y(), 440.0);
        card->setProperty("collapsed", true);
        QTRY_COMPARE(card->height(), card->property("headerHeight").toDouble());
        scene.call("sizeSelected", {320, 400});
        QCOMPARE(card->height(), card->property("headerHeight").toDouble());
        card->setProperty("collapsed", false);
        QTRY_COMPARE(card->height(), 400.0);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default").value("widgets").toList().first().toMap();
        QCOMPARE(saved["posX"].toDouble(), 720.0);
        QCOMPARE(saved["h"].toDouble(), 400.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void inspectorCannotCommitAnOldEditToANewSelection()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        const auto first = board.call("addWidget", {"HomeMarker"}).toString();
        const auto second = board.call("addWidget", {"JumpLink"}).toString();
        board.call("selectWidget", {first});
        // QML objects with JavaScript properties must share the application's engine.
        QQmlComponent component(&board.engine, QUrl(QStringLiteral(WHAT_DESKTOP_QML_URL "WidgetInspector.qml")));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({{"board", QVariant::fromValue(board.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        QVERIFY(panel);
        panel->setParentItem(board.window.contentItem());
        panel->setSize(QSizeF(344, 800));
        auto *field = inspector->findChild<QQuickItem *>("inspectorTitle");
        QVERIFY(field);
        field->forceActiveFocus();
        QTRY_VERIFY(field->property("currentTarget").toBool());
        field->setProperty("text", "Old draft");
        board.call("selectWidget", {second});
        QVERIFY(!field->property("currentTarget").toBool());
        QVERIFY(QMetaObject::invokeMethod(field, "editingFinished"));
        QCOMPARE(board.call("titleForWidgetId", {second}).toString(), QString("Jump Link"));
        board.window.contentItem()->forceActiveFocus();
        field->forceActiveFocus();
        QVERIFY(field->property("currentTarget").toBool());
        field->setProperty("text", "Destinations");
        QVERIFY(QMetaObject::invokeMethod(field, "editingFinished"));
        QCOMPARE(board.call("titleForWidgetId", {second}).toString(), QString("Destinations"));
        QVERIFY2(board.warnings.isEmpty(), qPrintable(board.warnings.join('\n')));
    }

    void sidebarSettingsClickAndInspectorPagesWorkAtBothWindowSizes()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *sidebar = visualChild(window->contentItem(), "workspaceSidebar");
        auto *inspector = visualChild(window->contentItem(), "boardInspector");
        QVERIFY(board && sidebar && inspector);
        QVERIFY(!visualChild(window->contentItem(), "workspaceToolbar"));
        QCOMPARE(sidebar->property("board").value<QObject *>(), board);
        QCOMPARE(inspector->property("board").value<QObject *>(), board);
        auto *settingsButton = visualChild(sidebar, "sidebarSettingsButton");
        QVERIFY(settingsButton);
        for (int width : {1280, 780}) {
            window->resize(width, 800);
            QTRY_COMPARE(sidebar->x(), width - 52.0);
            QCOMPARE(sidebar->y(), 0.0);
            QCOMPARE(board->mapToScene(QPointF()).y(), 0.0);
            QTRY_COMPARE(board->height(), 800.0);
            QCOMPARE(inspector->height(), 800.0);
            board->setProperty("inspectorOpen", false);
            QTRY_COMPARE(board->width(), width - 52.0);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                             settingsButton->mapToScene(QPointF(settingsButton->width()/2, settingsButton->height()/2)).toPoint());
            QTRY_VERIFY(board->property("inspectorOpen").toBool());
            QCOMPARE(board->property("inspectorPage").toString(), QString("settings"));
            QTRY_VERIFY(inspector->isVisible());
            QTRY_COMPARE(inspector->property("reveal").toDouble(), 1.0);
            QTRY_VERIFY(settingsButton->property("checked").toBool());
            QCOMPARE(inspector->property("heading").toString(), QString("Settings"));
            QTRY_COMPARE(board->width(), width - 52.0);
            QCOMPARE(inspector->x() + inspector->width(), sidebar->x());
            auto *loader = visualChild(inspector, "inspector-settings");
            QVERIFY(loader);
            QTRY_VERIFY(loader->property("item").value<QObject *>());
            auto *toggle = loader->property("item").value<QObject *>()->findChild<QQuickItem *>("menuAnimationsToggle");
            QVERIFY(toggle);
            QVERIFY(toggle->isVisible() && toggle->width() > 60 && toggle->height() >= 28);
            const auto previous = toggle->property("checked").toBool();
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                             toggle->mapToScene(QPointF(15, toggle->height()/2)).toPoint());
            QCOMPARE(backend.loadSetting("ui.menuAnimations").toBool(), !previous);
            QVERIFY(backend.saveSetting("ui.menuAnimations", true));
        }
        for (const auto &page : {"widget", "board", "profiles", "settings"}) {
            board->setProperty("inspectorPage", page);
            QTRY_COMPARE(inspector->property("displayedPage").toString(), QString(page));
            QTRY_COMPARE(inspector->property("reveal").toDouble(), 1.0);
            auto *loader = visualChild(inspector, "inspector-" + QString(page));
            QVERIFY(loader);
            QTRY_VERIFY(loader->property("item").value<QObject *>());
            auto *content = qobject_cast<QQuickItem *>(loader->property("item").value<QObject *>());
            QVERIFY(content);
            QCOMPARE(content->property("board").value<QObject *>(), board);
            QVERIFY(content->width() > 0 && content->height() > 0 && content->isVisible());
        }
        window->resize(780, 520);
        QTRY_COMPARE(sidebar->height(), 520.0);
        QVERIFY(settingsButton->mapToScene(QPointF(0, settingsButton->height())).y() <= 520);
        QTRY_COMPARE(board->height(), 520.0);
        QCOMPARE(inspector->height(), 520.0);
        auto api = scene.engine.newQObject(board);
        api.property("addWidget").callWithInstance(api, {"Performance"});
        api.property("addWidget").callWithInstance(api, {"HomeMarker"});
        auto *editButton = visualChild(sidebar, "desktopEditButton");
        QVERIFY(editButton);
        QVERIFY(QMetaObject::invokeMethod(editButton, "clicked"));
        QVERIFY(board->property("editing").toBool());
        api.property("tidyLayout").callWithInstance(api);
        auto *undo = visualChild(sidebar, "undoTidyButton");
        QVERIFY(undo);
        QTRY_VERIFY(undo->isVisible());
        QTest::qWait(50); // Let the Column place the newly visible button.
        QTRY_VERIFY(settingsButton->mapToScene(QPointF(0, settingsButton->height())).y() <= 520);
        auto *top = visualChild(sidebar, "sidebarAddGroup");
        auto *middle = visualChild(sidebar, "sidebarNavigationGroup");
        auto *bottom = visualChild(sidebar, "sidebarSettingsGroup");
        QVERIFY(top && middle && bottom);
        QVERIFY(top->y() + top->height() < middle->y());
        QVERIFY(middle->y() + middle->height() < bottom->y());
        QCOMPARE(bottom->y() + bottom->height(), sidebar->height() - 8);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, undo->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(!undo->isVisible());
        QVERIFY(board->property("tidyUndo").value<QJSValue>().toVariant().toList().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dragLightingTracksTheCardAndShowsBothAxes()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        auto *vertical = visualChild(scene.window.contentItem(), "verticalDragGuide");
        auto *horizontal = visualChild(scene.window.contentItem(), "horizontalDragGuide");
        auto *grid = visualChild(scene.window.contentItem(), "boardGrid");
        QVERIFY(card && vertical && horizontal && grid);
        scene.object->setProperty("gridSize", 40);
        QCOMPARE(grid->property("u_dragRadius").toDouble(), 0.0);
        QTest::qWait(250);
        for (const auto &delta : {QPoint(100, 0), QPoint(0, 100)}) {
            const auto start = card->mapToScene(QPointF(50, 18)).toPoint();
            QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
            QTest::mouseMove(&scene.window, start + delta/3, 25);
            QTest::mouseMove(&scene.window, start + delta, 25);
            QTRY_VERIFY(scene.object->property("widgetDragging").toBool());
            const auto initialReach = grid->property("u_dragRadius").toDouble();
            QVERIFY(initialReach >= 0 && initialReach < 30);
            QTest::qWait(140);
            const auto expandingReach = grid->property("u_dragRadius").toDouble();
            QVERIFY(expandingReach > initialReach && expandingReach < 60);
            // Position reports while dragging must not restart the spread.
            scene.call("showAlignmentGuides", {id, card->x(), card->y(), card->width(), card->height()});
            QVERIFY(grid->property("u_dragRadius").toDouble() >= expandingReach);
            QTRY_COMPARE(grid->property("u_dragRadius").toDouble(), 60.0);
            QVERIFY(vertical->isVisible() && horizontal->isVisible());
            QTRY_COMPARE(scene.object->property("dragRect").toRectF().topLeft(), card->position());
            const auto bounds = scene.object->property("dragRect").toRectF();
            QCOMPARE(bounds.topLeft(), card->position());
            QCOMPARE(bounds.size(), card->size());
            QTRY_VERIFY(scene.object->property("dragGlow").toDouble() > 0.95);
            QCOMPARE(grid->property("u_dragRect").value<QVector4D>(), QVector4D(bounds.x(), bounds.y(), bounds.width(), bounds.height()));
            QVERIFY(grid->z() < card->parentItem()->z());
            QVERIFY(vertical->z() < card->parentItem()->z());
            QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, start + delta);
            QVERIFY(!scene.object->property("widgetDragging").toBool());
            QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
            QVERIFY(scene.object->property("placementHolding").toBool());
            QVERIFY(card->property("placementConfirmed").toBool());
            QCOMPARE(scene.object->property("dragRect").toRectF().topLeft(), card->position());
            QTest::qWait(350);
            QVERIFY(scene.object->property("placementHolding").toBool());
            QVERIFY(scene.object->property("dragGlow").toDouble() > 0.99);
            QCOMPARE(scene.object->property("dragLightColor").value<QColor>(), QColor("#f4f7fb"));
            auto *outline = visualChild(card, "cardOutline");
            QVERIFY(outline);
            const auto border = scene.engine.newQObject(outline).property("border");
            QCOMPARE(border.property("color").toVariant().value<QColor>(), QColor("#f4f7fb"));
            QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("placementHolding").toBool(), 300);
            QVERIFY(!card->property("placementConfirmed").toBool());
            QTest::qWait(140);
            const auto shrinkingReach = grid->property("u_dragRadius").toDouble();
            QVERIFY(shrinkingReach > 0 && shrinkingReach < 55);
            QVERIFY(scene.object->property("dragGlow").toDouble() > 0.4);
            QCOMPARE(scene.object->property("dragLightColor").value<QColor>(), QColor("#f4f7fb"));
            QTRY_COMPARE(scene.object->property("dragGlow").toDouble(), 0.0);
            QCOMPARE(grid->property("u_dragRadius").toDouble(), 0.0);
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void expandingWidgetRevealsItsBottom()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"Performance", 400, 260}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QTest::qWait(300);
        scene.call("cancelZoom");
        scene.object->setProperty("offsetY", 0);
        card->setProperty("collapsed", true);
        QTRY_COMPARE(card->height(), card->property("headerHeight").toDouble());
        card->setPosition({100, 700});
        card->setProperty("expandedHeight", 320);
        card->setProperty("collapsed", false);
        QTRY_COMPARE(card->height(), 320.0);
        QVERIFY(scene.object->property("offsetY").toDouble() > 200);
        QVERIFY(card->mapToScene({0, 0}).y() >= 23);
        QVERIFY(card->mapToScene({0, card->height()}).y() <= 777);
        QVERIFY(!scene.object->property("edgePanning").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetEdgePanning_data()
    {
        QTest::addColumn<bool>("resize");
        QTest::addColumn<double>("zoom");
        QTest::addColumn<bool>("leadingEdge");
        for (double zoom : {0.75, 1.5}) {
            for (bool leading : {false, true})
                QTest::newRow(qPrintable(QString("drag-%1-%2").arg(zoom).arg(leading))) << false << zoom << leading;
            QTest::newRow(qPrintable(QString("resize-%1").arg(zoom))) << true << zoom << false;
        }
    }

    void widgetEdgePanning()
    {
        QFETCH(bool, resize);
        QFETCH(double, zoom);
        QFETCH(bool, leadingEdge);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"Performance", 400, 260}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QTest::qWait(300);
        scene.call("cancelZoom");
        scene.object->setProperty("zoom", zoom);
        scene.object->setProperty("offsetX", 0);
        scene.object->setProperty("offsetY", 0);
        card->setPosition({180, 130});
        card->setSize({300, 260});
        const auto originalPosition = card->position();
        const auto start = resize
            ? visualChild(card, "resizeHandle")->mapToScene({18, 18}).toPoint()
            : card->mapToScene({70, 18}).toPoint();
        // Keep resizing below its maximum size at either zoom level.
        const QPoint edge = leadingEdge ? QPoint(8, 8) : QPoint(1272, 792);
        if (resize && zoom < 1) {
            scene.object->setProperty("offsetX", -400);
        }
        const auto actualStart = resize
            ? visualChild(card, "resizeHandle")->mapToScene({18, 18}).toPoint() : start;
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, actualStart);
        QTest::mouseMove(&scene.window, actualStart + QPoint(25, 25), 25);
        QTest::mouseMove(&scene.window, edge, 25);
        QTRY_VERIFY(scene.object->property("edgePanning").toBool());
        const auto offset = QPointF(scene.object->property("offsetX").toDouble(), scene.object->property("offsetY").toDouble());
        const auto tracked = resize ? card->mapToScene({card->width(), card->height()}) : card->mapToScene({70, 18});
        // No more mouse events: panning must continue and keep the grip/header
        // under the stationary pointer instead of moving it away with the camera.
        QTest::qWait(180);
        const auto nextOffset = QPointF(scene.object->property("offsetX").toDouble(), scene.object->property("offsetY").toDouble());
        QVERIFY(leadingEdge ? nextOffset.x() < offset.x() - 15 : nextOffset.x() > offset.x() + 15);
        QVERIFY(leadingEdge ? nextOffset.y() < offset.y() - 15 : nextOffset.y() > offset.y() + 15);
        const auto nextTracked = resize ? card->mapToScene({card->width(), card->height()}) : card->mapToScene({70, 18});
        QVERIFY2(QLineF(tracked, nextTracked).length() < 2, "Panning detached the widget from the pointer");
        if (resize) QCOMPARE(card->position(), originalPosition);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, edge);
        QTRY_VERIFY(!scene.object->property("edgePanning").toBool());
        const auto stopped = scene.object->property("offsetX");
        QTest::qWait(100);
        QCOMPARE(scene.object->property("offsetX"), stopped);
        const auto saved = scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
        QCOMPARE(saved[resize ? "w" : "posX"].toDouble(), resize ? card->width() : card->x());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void cornerHandleResizesWithoutPanningOrMovingTheCard()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        auto *handle = visualChild(card, "resizeHandle");
        QVERIFY(handle);
        QTest::qWait(250);
        QVERIFY(handle->isVisible());
        const auto position = card->position();
        const auto size = card->size();
        const auto offsetX = scene.object->property("offsetX");
        const auto offsetY = scene.object->property("offsetY");
        const auto start = handle->mapToScene(QPointF(18, 18)).toPoint();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&scene.window, start + QPoint(25, 25), 25);
        QTest::mouseMove(&scene.window, start + QPoint(100, 80), 25);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, start + QPoint(100, 80));
        QVERIFY(card->width() > size.width() && card->height() > size.height());
        QCOMPARE(card->position(), position);
        QCOMPARE(scene.object->property("offsetX"), offsetX);
        QCOMPARE(scene.object->property("offsetY"), offsetY);
        const auto saved = scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
        QCOMPARE(saved["w"].toDouble(), card->width());
        QCOMPARE(saved["h"].toDouble(), card->height());
        QVERIFY(!scene.object->property("widgetDragging").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void profileSwitchClearsInspectorDraftsAndBoardSelection()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto a = profile("A", "a");
        auto b = profile("B", "b");
        auto settings = b["settings"].toMap(); settings.insert("ui.accent", "#123456"); b["settings"] = settings;
        QVERIFY(backend.saveProfile("A", a)); QVERIFY(backend.saveProfile("B", b));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        board.call("selectWidget", {"a"}); board.call("tidyLayout");
        board.call("openInspector", {"settings"});
        Scene inspector(backend, "BoardInspector.qml", {{"board", QVariant::fromValue(board.object.get())}, {"width", 344}, {"height", 650}});
        QVERIFY2(inspector.object, qPrintable(inspector.errors));
        auto *panel = qobject_cast<QQuickItem *>(inspector.object.get());
        auto *loader = visualChild(panel, "inspector-settings");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        QPointer<QObject> oldPage = loader->property("item").value<QObject *>();
        auto *input = oldPage->findChild<QObject *>("accentHexInput");
        QVERIFY(input); input->setProperty("text", "#654321");
        QVERIFY(backend.saveSetting("profile.current", "B"));
        QTRY_COMPARE_WITH_TIMEOUT(board.object->property("_activeProfileName").toString(), QString("B"), 1500);
        QVERIFY(board.object->property("selectedWidgetId").toString().isEmpty());
        QCOMPARE(board.object->property("tidyUndo").value<QJSValue>().property("length").toInt(), 0);
        QTRY_VERIFY(oldPage.isNull());
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *newInput = loader->property("item").value<QObject *>()->findChild<QObject *>("accentHexInput");
        QVERIFY(newInput);
        QCOMPARE(newInput->property("text").toString(), QString("#123456"));
        QCOMPARE(backend.loadSetting("ui.accent").toString(), QString("#123456"));
        QVERIFY2(inspector.warnings.isEmpty(), qPrintable(inspector.warnings.join('\n')));
    }

    void homeAndZoomKeepExactMarkerCoordinates()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        QTRY_COMPARE(board.object->property("width").toDouble(), 1280.0);
        const auto id = board.call("addWidget", {"HomeMarker"}).toString();
        board.object->setProperty("snapToGrid", false);
        board.call("_persistCardMoved", {id, -board.call("measuredJumpWidth", {"Home"}).toNumber()/2, -22});
        board.call("recenterView");
        QCOMPARE(board.object->property("currentCenterX").toDouble(), 0.0);
        QCOMPARE(board.object->property("currentCenterY").toDouble(), 0.0);
        board.call("setViewZoom", {2.0});
        QCOMPARE(board.object->property("currentCenterX").toDouble(), 0.0);
        QCOMPARE(board.object->property("currentCenterY").toDouble(), 0.0);
        board.call("fitToWidgets");
        QVERIFY(board.object->property("zoom").toDouble() <= 1.0);
        const auto card = board.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
        QCOMPARE(board.object->property("currentCenterX").toDouble(), card["posX"].toDouble() + card["w"].toDouble() / 2);
    }

    void draggingCardDoesNotPanCanvasOrLeavePanActive()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QTest::qWait(250);
        const auto offsetX = scene.object->property("offsetX");
        const auto offsetY = scene.object->property("offsetY");
        const auto start = card->mapToScene(QPointF(50, 18)).toPoint();
        const auto position = card->position();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&scene.window, start + QPoint(30, 30), 25);
        QTest::mouseMove(&scene.window, start + QPoint(100, 100), 25);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, start + QPoint(100, 100));
        QVERIFY2(card->position() != position, qPrintable(QString("start=%1,%2 size=%3,%4 offsets=%5,%6")
                 .arg(start.x()).arg(start.y()).arg(card->width()).arg(card->height())
                 .arg(scene.object->property("offsetX").toDouble()).arg(scene.object->property("offsetY").toDouble())));
        QCOMPARE(scene.object->property("offsetX"), offsetX);
        QCOMPARE(scene.object->property("offsetY"), offsetY);
        QTest::mouseMove(&scene.window, QPoint(1000, 700), 25);
        QCOMPARE(scene.object->property("offsetX"), offsetX);
        QCOMPARE(scene.object->property("offsetY"), offsetY);
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), id);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dragGuidesKeepOneAnchorNearCompetingEdges()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto other = scene.call("addWidget", {"Performance"}).toString();
        scene.call("_persistCardMoved", {other, 400, 400});
        const auto moving = scene.call("addWidget", {"HomeMarker"}).toString();
        // At x=80 the moving card's right edge matches the other card's left.
        // The previous guide jumped between that match (400) and its own left.
        for (int x : {78, 79, 80, 81, 84, 87, 89, 90, 87, 84, 81, 80, 79}) {
            scene.call("showAlignmentGuides", {moving, x, 43, 320, 200});
            const auto axes = scene.engine.newQObject(scene.object.get()).property("alignment");
            QCOMPARE(axes.property("x").toNumber(), double(x));
            QCOMPARE(axes.property("y").toNumber(), 43.0);
        }
        for (int y : {198, 199, 200, 201, 204, 208, 204, 201, 200}) {
            scene.call("showAlignmentGuides", {moving, 85, y, 320, 200});
            const auto axes = scene.engine.newQObject(scene.object.get()).property("alignment");
            QCOMPARE(axes.property("x").toNumber(), 85.0);
            QCOMPARE(axes.property("y").toNumber(), double(y));
        }
        scene.call("clearAlignmentGuides");
    }

    void scrollbarAndResizeHandleHaveSeparateSpace()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *content = qobject_cast<QQuickItem *>(loader->property("item").value<QObject *>());
        auto *bar = visualChild(content, "widgetScrollBar");
        auto *handle = visualChild(card, "resizeHandle");
        auto *glyph = visualChild(handle, "resizeGlyph");
        QVERIFY(bar && handle && glyph);
        scene.call("sizeSelected", {320, 400});
        QTRY_VERIFY(!bar->isVisible());
        scene.call("sizeSelected", {320, 180});
        QTRY_VERIFY(bar->isVisible());
        const auto barBottom = bar->mapToItem(card, QPointF(0, bar->height())).y();
        const auto handleTop = handle->mapToItem(card, QPointF()).y();
        QVERIFY(barBottom <= handleTop);
        const auto barCentre = bar->mapToItem(card, QPointF(bar->width()/2, 0)).x();
        const auto glyphCentre = glyph->mapToItem(card, QPointF(glyph->width()/2, 0)).x();
        QVERIFY(qAbs(barCentre - glyphCentre) <= 1.0);
        auto *outline = visualChild(card, "cardOutline");
        auto *header = visualChild(card, "cardHeader");
        QVERIFY(outline && header);
        QCOMPARE(outline->size(), card->size());
        QVERIFY(outline->z() > header->parentItem()->z());
        card->setProperty("collapsed", true);
        QTRY_COMPARE(card->height(), card->property("headerHeight").toDouble());
        QCOMPARE(outline->height(), card->height());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void legacyJumpLinksBecomeCompactWithoutLosingDestinations()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "jump-destination");
        auto widgets = document["widgets"].toList();
        widgets.append(QVariantMap{{"idKey", "old-jump"}, {"kind", "JumpLink"}, {"title", "Jump Link #1"},
                                   {"posX", 440}, {"posY", 80}, {"w", 480}, {"h", 300},
                                   {"settings", QVariantMap{{"targetIdKey", "jump-destination"}, {"custom.keep", 7}}}});
        document["widgets"] = widgets;
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        auto *chip = visualChild(scene.window.contentItem(), "card-old-jump");
        QVERIFY(chip);
        QVERIFY(chip->property("compactNavigation").toBool());
        QTRY_COMPARE(chip->width(), scene.call("measuredJumpWidth", {"Performance"}).toNumber());
        QCOMPARE(chip->height(), 44.0);
        QCOMPARE(chip->position(), QPointF(440, 80));
        QVERIFY(!visualChild(chip, "cardHeader")->isVisible());
        QVERIFY(!visualChild(chip, "resizeHandle")->isVisible());
        auto *loader = visualChild(chip, "widgetContent");
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *label = visualChild(qobject_cast<QQuickItem *>(loader->property("item").value<QObject *>()), "jumpShortcutLabel");
        QVERIFY(label);
        QCOMPARE(label->property("text").toString(), QString("Performance"));
        scene.call("updateWidgetTitle", {"old-jump", "Engine room"});
        QCOMPARE(label->property("text").toString(), QString("Engine room"));
        QTRY_COMPARE(chip->width(), scene.call("measuredJumpWidth", {"Engine room"}).toNumber());
        const auto fittedWidth = chip->width();
        QVERIFY(!label->property("truncated").toBool());
        scene.call("tidyLayout");
        QCOMPARE(chip->size(), QSizeF(fittedWidth, 44));
        scene.call("undoTidyLayout");
        QCOMPARE(chip->position(), QPointF(440, 80));
        QTest::qWait(20);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default")["widgets"].toList()[1].toMap();
        QCOMPARE(saved["w"].toDouble(), fittedWidth); QCOMPARE(saved["h"].toInt(), 44);
        QCOMPARE(saved["settings"].toMap()["targetIdKey"].toString(), QString("jump-destination"));
        QCOMPARE(saved["settings"].toMap()["custom.keep"].toInt(), 7);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void jumpShortcutsChooseNavigateAndDragWithoutAccidentalActivation()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto targetId = scene.call("addWidget", {"Performance"}).toString();
        const auto jumpId = scene.call("addWidget", {"JumpLink"}).toString();
        auto *target = visualChild(scene.window.contentItem(), "card-" + targetId);
        auto *chip = visualChild(scene.window.contentItem(), "card-" + jumpId);
        QVERIFY(target && chip);
        auto *loader = visualChild(chip, "widgetContent");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        QTest::qWait(250);
        const auto clickPoint = chip->mapToScene(QPointF(60, 22)).toPoint();
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, clickPoint);
        QTRY_VERIFY(scene.object->property("linkPicking").toBool());
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, target->mapToScene(QPointF(50, 18)).toPoint());
        QTRY_VERIFY(!scene.object->property("linkPicking").toBool());
        QCOMPARE(loader->property("item").value<QObject *>()->property("targetIdKey").toString(), targetId);
        const auto offsetX = scene.object->property("offsetX");
        const auto offsetY = scene.object->property("offsetY");
        const auto original = chip->position();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, clickPoint);
        QTest::mouseMove(&scene.window, clickPoint + QPoint(30, 30), 25);
        QTest::mouseMove(&scene.window, clickPoint + QPoint(100, 80), 25);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, clickPoint + QPoint(100, 80));
        QVERIFY(chip->position() != original);
        QCOMPARE(scene.object->property("offsetX"), offsetX);
        QCOMPARE(scene.object->property("offsetY"), offsetY);
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, chip->mapToScene(QPointF(60, 22)).toPoint());
        QTRY_COMPARE(scene.object->property("currentCenterX").toDouble(), target->x() + target->width()/2);
        QTRY_COMPARE(scene.object->property("currentCenterY").toDouble(), target->y() + target->height()/2);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void placementFeedbackCancelsOnRegrabRemovalAndProfileSwitch()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("second", profile("second", "new-card")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto first = scene.call("addWidget", {"HomeMarker"}).toString();
        const auto second = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("showAlignmentGuides", {first, 40, 40, 220, 44});
        scene.call("finishWidgetDrag", {first, 40, 40, 220, 44});
        QVERIFY(scene.object->property("placementHolding").toBool());
        QTest::qWait(100);
        scene.call("showAlignmentGuides", {second, 80, 80, 220, 44});
        QVERIFY(!scene.object->property("placementHolding").toBool());
        QVERIFY(scene.object->property("placedWidgetId").toString().isEmpty());
        QCOMPARE(scene.object->property("dragLightColor").value<QColor>(), backend.accentColor());
        QTest::qWait(500);
        QVERIFY(scene.object->property("widgetDragging").toBool());
        QCOMPARE(scene.object->property("dragGlow").toDouble(), 1.0);
        scene.call("finishWidgetDrag", {second, 80, 80, 220, 44});
        scene.call("requestRemoveWidget", {second});
        QVERIFY(!scene.object->property("placementHolding").toBool());
        scene.call("showAlignmentGuides", {first, 40, 40, 220, 44});
        scene.call("finishWidgetDrag", {first, 40, 40, 220, 44});
        QVERIFY(backend.saveSetting("profile.current", "second"));
        QVERIFY(!scene.object->property("placementHolding").toBool());
        QCOMPARE(scene.object->property("dragGlow").toDouble(), 0.0);
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "card-new-card"));
        QVERIFY(scene.object->property("placedWidgetId").toString().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void regrabbingDuringGlowRetractionReversesWithoutResetting()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.call("showAlignmentGuides", {id, 40, 40, 220, 44});
        QTRY_COMPARE(scene.object->property("dragGlowSpread").toDouble(), 1.0);
        scene.call("finishWidgetDrag", {id, 40, 40, 220, 44});
        QTRY_VERIFY(!scene.object->property("placementHolding").toBool());
        QTest::qWait(140);
        const auto spread = scene.object->property("dragGlowSpread").toDouble();
        const auto opacity = scene.object->property("dragGlow").toDouble();
        QVERIFY(spread > 0 && spread < 0.95);
        scene.call("showAlignmentGuides", {id, 40, 40, 220, 44});
        QCOMPARE(scene.object->property("dragGlowSpread").toDouble(), spread);
        QCOMPARE(scene.object->property("dragGlow").toDouble(), opacity);
        QTest::qWait(100);
        QVERIFY(scene.object->property("dragGlowSpread").toDouble() > spread);
        QTRY_COMPARE(scene.object->property("dragGlowSpread").toDouble(), 1.0);
        scene.call("finishWidgetDrag", {id, 40, 40, 220, 44});
        QTRY_COMPARE(scene.object->property("dragGlowSpread").toDouble(), 0.0);
        QTRY_COMPARE(scene.object->property("dragGlow").toDouble(), 0.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void whatDesktopLogoAnimatesAsVectorsAndStopsWhenHidden()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "controls/WhatDesktopLogo.qml", {{"animationDuration", 240}, {"pauseDuration", 10}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QCOMPARE(scene.object->objectName(), QString("whatDesktopLogo"));
        scene.object->setProperty("animationsEnabled", false);
        const auto resting = scene.object->property("vectorFrame").value<QJSValue>().property("fill").toString();
        QVERIFY(!resting.isEmpty());
        scene.object->setProperty("animationsEnabled", true);
        QTRY_VERIFY(scene.object->property("progress").toDouble() > 0.05);
        QVERIFY(scene.object->property("vectorFrame").value<QJSValue>().property("fill").toString() != resting);
        scene.object->setProperty("visible", false);
        QVERIFY(!scene.object->property("animating").toBool());
        QCOMPARE(scene.object->property("progress").toDouble(), 0.0);
        scene.object->setProperty("visible", true);
        scene.call("playOnce");
        QTRY_VERIFY(scene.object->property("animating").toBool());
        QTRY_VERIFY(!scene.object->property("animating").toBool());
        QCOMPARE(scene.object->property("vectorFrame").value<QJSValue>().property("fill").toString(), resting);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void rgbaBackgroundPersistsValidatesAndResetsWithoutFadingWidgets()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        QCOMPARE(window->color().alpha(), 0);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        QVERIFY(board);
        auto api = scene.engine.newQObject(board);
        api.property("openInspector").callWithInstance(api, {"settings"});
        auto *loader = visualChild(window->contentItem(), "inspector-settings");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *editor = loader->property("item").value<QObject *>()->findChild<QObject *>("backgroundColorEditor");
        QVERIFY(editor);
        auto *input = editor->findChild<QQuickItem *>("backgroundRgbaInput");
        auto *reset = editor->findChild<QObject *>("backgroundDefaultButton");
        auto *dialog = editor->findChild<QObject *>("backgroundColorDialog");
        auto *grid = visualChild(board, "boardGrid");
        QVERIFY(input && reset && dialog && grid);
        auto edit = scene.engine.newQObject(editor);
        input->setProperty("text", "rgba(20, 40, 60, 0.35)");
        edit.property("applyRgba").callWithInstance(edit);
        QCOMPARE(backend.loadSetting("board.gridBgHex").toString(), QString("#14283c"));
        QVERIFY(qAbs(backend.loadSetting("board.gridBgAlpha").toDouble() - 0.35) < 0.0001);
        const auto color = board->property("gridBgColor").value<QColor>();
        QCOMPARE(color.red(), 20);
        QVERIFY(qAbs(grid->property("u_bgColor").value<QVector4D>().w() - 0.35) < 0.0001);
        input->setProperty("text", "rgba(300, 40, 60, 2)");
        edit.property("applyRgba").callWithInstance(edit);
        QVERIFY(editor->property("invalidInput").toBool());
        QCOMPARE(board->property("gridBgColor").value<QColor>(), color);
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend restored(nullptr, directory.path());
        QCOMPARE(restored.loadSetting("board.gridBgHex"), backend.loadSetting("board.gridBgHex"));
        QCOMPARE(restored.loadSetting("board.gridBgAlpha"), backend.loadSetting("board.gridBgAlpha"));
        dialog->setProperty("color", QColor::fromRgbF(0.2, 0.4, 0.6, 0.2));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
        QVERIFY(qAbs(board->property("gridBgAlpha").toDouble() - 0.2) < 0.0001);
        input->setProperty("text", "rgba(20, 40, 60, 0)");
        edit.property("applyRgba").callWithInstance(edit);
        QCOMPARE(board->property("gridBgColor").value<QColor>().alpha(), 0);
        QCOMPARE(board->opacity(), 1.0);
        auto *inspector = visualChild(window->contentItem(), "boardInspector");
        QVERIFY(inspector);
        QCOMPARE(inspector->property("color").value<QColor>().alpha(), 255);
        QVERIFY(QMetaObject::invokeMethod(reset, "clicked"));
        QCOMPARE(board->property("gridBgColor").value<QColor>(), QColor("#10151e"));
        QVERIFY(!editor->property("invalidInput").toBool());
        QCOMPARE(input->property("text").toString(), QString("rgba(16, 21, 30, 1)"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void homeShortcutsMigrateNavigateAndConfigureWithoutLosingSettings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default");
        document["widgets"] = QVariantList{QVariantMap{
            {"idKey", "old-home"}, {"kind", "HomeMarker"}, {"title", "Home Marker #1"},
            {"posX", 40}, {"posY", 80}, {"w", 480}, {"h", 300},
            {"settings", QVariantMap{{"homeX", 0}, {"homeY", 0}, {"primary", true}, {"custom.keep", 7}}}}};
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        auto *chip = visualChild(scene.window.contentItem(), "card-old-home");
        QVERIFY(chip);
        QVERIFY(chip->property("compactNavigation").toBool());
        QTRY_COMPARE(chip->size(), QSizeF(scene.call("measuredJumpWidth", {"Home"}).toNumber(), 44));
        QCOMPARE(chip->position(), QPointF(40, 80));
        QVERIFY(!visualChild(chip, "cardHeader")->isVisible());
        QVERIFY(!visualChild(chip, "resizeHandle")->isVisible());
        auto *loader = visualChild(chip, "widgetContent");
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *label = visualChild(chip, "homeShortcutLabel");
        QVERIFY(label);
        QCOMPARE(label->property("text").toString(), QString("Home"));
        scene.call("updateWidgetTitle", {"old-home", "Workshop"});
        QCOMPARE(label->property("text").toString(), QString("Workshop"));
        const auto homeWidth = scene.call("measuredJumpWidth", {"Workshop"}).toNumber();
        QTRY_COMPARE(chip->width(), homeWidth);
        scene.call("selectWidget", {"old-home"});
        scene.call("sizeSelected", {480, 320});
        QCOMPARE(chip->size(), QSizeF(homeWidth, 44));
        scene.call("tidyLayout");
        QCOMPARE(chip->size(), QSizeF(homeWidth, 44));
        scene.call("undoTidyLayout");
        QCOMPARE(chip->position(), QPointF(40, 80));
        QTest::qWait(250);
        const auto start = chip->mapToScene(QPointF(60, 22)).toPoint();
        const auto offsetX = scene.object->property("offsetX");
        const auto offsetY = scene.object->property("offsetY");
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&scene.window, start + QPoint(30, 30), 25);
        QTest::mouseMove(&scene.window, start + QPoint(100, 80), 25);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, start + QPoint(100, 80));
        QVERIFY(chip->position() != QPointF(40, 80));
        QCOMPARE(scene.object->property("offsetX"), offsetX);
        QCOMPARE(scene.object->property("offsetY"), offsetY);
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, chip->mapToScene(QPointF(60, 22)).toPoint());
        QTRY_COMPARE(scene.object->property("currentCenterX").toDouble(), chip->x() + chip->width()/2);
        QTRY_COMPARE(scene.object->property("currentCenterY").toDouble(), chip->y() + chip->height()/2);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default")["widgets"].toList().first().toMap();
        QCOMPARE(saved["w"].toDouble(), homeWidth); QCOMPARE(saved["h"].toInt(), 44);
        QCOMPARE(saved["title"].toString(), QString("Workshop"));
        QCOMPARE(saved["settings"].toMap()["homeX"].toInt(), 0);
        QCOMPARE(saved["settings"].toMap()["homeY"].toInt(), 0);
        QCOMPARE(saved["settings"].toMap()["primary"].toBool(), true);
        QCOMPARE(saved["settings"].toMap()["custom.keep"].toInt(), 7);
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(QVariantList{saved}), false});
        scene.call("centerOnWorldPoint", {-800, -600});
        scene.call("returnHome");
        QVERIFY(scene.object->property("navigationRunning").toBool());
        QTRY_VERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), saved["posX"].toDouble() + homeWidth/2);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), saved["posY"].toDouble() + 22);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void shortcutPanUsesItsOwnDurationAndCanBeDisabled()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto targetId = scene.call("addWidget", {"Performance"}).toString();
        const auto jumpId = scene.call("addWidget", {"JumpLink"}).toString();
        const auto homeId = scene.call("addWidget", {"HomeMarker"}).toString();
        auto *target = visualChild(scene.window.contentItem(), "card-" + targetId);
        auto *jump = visualChild(scene.window.contentItem(), "card-" + jumpId);
        auto *home = visualChild(scene.window.contentItem(), "card-" + homeId);
        QVERIFY(target && jump && home);
        scene.call("fitToWidgets");
        QTRY_VERIFY(visualChild(jump, "widgetContent")->property("item").value<QObject *>());
        QTRY_VERIFY(visualChild(home, "widgetContent")->property("item").value<QObject *>());
        scene.call("patchWidgetSettings", {jumpId, scene.engine.toScriptValue(QVariantMap{{"targetIdKey", targetId}, {"panDurationMs", 800}})});
        scene.call("patchWidgetSettings", {homeId, scene.engine.toScriptValue(QVariantMap{{"homeX", -300}, {"homeY", 0}, {"panDurationMs", 150}})});
        scene.call("centerOnWorldPoint", {-800, -600});
        const auto startX = scene.object->property("currentCenterX").toDouble();
        const auto startY = scene.object->property("currentCenterY").toDouble();
        QVERIFY(QMetaObject::invokeMethod(jump, "activated"));
        QVERIFY(scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("navigationDurationMs").toInt(), 800);
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), startX);
        QTest::qWait(250);
        QVERIFY(scene.object->property("navigationRunning").toBool());
        const auto destinationX = target->x() + target->width()/2;
        const auto destinationY = target->y() + target->height()/2;
        QVERIFY(scene.object->property("currentCenterX").toDouble() > startX);
        QVERIFY(scene.object->property("currentCenterX").toDouble() < destinationX);
        QVERIFY(scene.object->property("currentCenterY").toDouble() > startY);
        QVERIFY(scene.object->property("currentCenterY").toDouble() < destinationY);
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("navigationRunning").toBool(), 1000);
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), destinationX);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), destinationY);
        QVERIFY(QMetaObject::invokeMethod(home, "activated"));
        QVERIFY(scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("navigationDurationMs").toInt(), 150);
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("navigationRunning").toBool(), 500);
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), home->x() + home->width()/2);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), home->y() + home->height()/2);
        scene.call("patchWidgetSettings", {jumpId, scene.engine.toScriptValue(QVariantMap{{"panAnimated", false}})});
        QVERIFY(QMetaObject::invokeMethod(jump, "activated"));
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), destinationX);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), destinationY);
        QCOMPARE(scene.call("navigationDurationFor", {scene.engine.toScriptValue(QVariantMap{{"panDurationMs", -10}})}).toInt(), 100);
        QCOMPARE(scene.call("navigationDurationFor", {scene.engine.toScriptValue(QVariantMap{{"panDurationMs", 90000}})}).toInt(), 3000);
        QCOMPARE(scene.call("navigationDurationFor", {scene.engine.toScriptValue(QVariantMap{{"panDurationMs", "bad"}})}).toInt(), 550);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void navigationPanRetargetsAndYieldsToManualCameraAndProfiles()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("next", profile("next")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto options = scene.engine.toScriptValue(QVariantMap{{"panDurationMs", 500}});
        scene.call("centerOnWorldPoint", {0, 0});
        scene.call("centerOnWorldPoint", {1000, 600, options});
        QTest::qWait(150);
        const auto interruptedX = scene.object->property("currentCenterX").toDouble();
        scene.call("centerOnWorldPoint", {-400, -800, options});
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), interruptedX);
        scene.window.resize(1100, 720);
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1100.0);
        QTRY_VERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), -400.0);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), -800.0);
        scene.call("centerOnWorldPoint", {1000, 600, options});
        QTest::qWait(100);
        scene.call("panBy", {50, -20});
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        const auto manualX = scene.object->property("offsetX");
        const auto manualY = scene.object->property("offsetY");
        QTest::qWait(550);
        QCOMPARE(scene.object->property("offsetX"), manualX);
        QCOMPARE(scene.object->property("offsetY"), manualY);
        scene.call("centerOnWorldPoint", {1000, 600, options});
        scene.call("queueWheelZoom", {120, 200, 200});
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        scene.call("centerOnWorldPoint", {1000, 600, options});
        scene.call("wheelZoomImmediateAt", {1.1, 200, 200});
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        scene.call("centerOnWorldPoint", {1000, 600, options});
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.call("centerOnWorldPoint", {1000, 600, options});
        scene.call("showAlignmentGuides", {id, 40, 40, 220, 44});
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        scene.call("clearAlignmentGuides");
        scene.call("centerOnWorldPoint", {1000, 600, options});
        QVERIFY(backend.saveSetting("profile.current", "next"));
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("next"));
        QCOMPARE(scene.object->property("offsetX").toDouble(), 0.0);
        QCOMPARE(scene.object->property("offsetY").toDouble(), 0.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void shortcutInspectorKeepsMotionSettingsPerItemAndPersistsThem()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto first = scene.call("addWidget", {"JumpLink"}).toString();
        const auto second = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.call("selectWidget", {first});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize(QSizeF(344, 800));
        auto *toggle = inspector->findChild<QQuickItem *>("shortcutAnimatePan");
        auto *duration = inspector->findChild<QQuickItem *>("shortcutPanDuration");
        QVERIFY(toggle && duration);
        QVERIFY(toggle->property("checked").toBool());
        QCOMPARE(duration->property("text").toString(), QString("550"));
        duration->forceActiveFocus();
        QTRY_VERIFY(duration->property("currentTarget").toBool());
        duration->setProperty("text", "1100");
        QVERIFY(QMetaObject::invokeMethod(duration, "editingFinished"));
        toggle->setProperty("checked", false);
        QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
        QVERIFY(!duration->isEnabled());
        scene.call("selectWidget", {second});
        QVERIFY(toggle->property("checked").toBool());
        QVERIFY(duration->isEnabled());
        QCOMPARE(duration->property("text").toString(), QString("550"));
        duration->forceActiveFocus();
        QTRY_VERIFY(duration->property("currentTarget").toBool());
        duration->setProperty("text", "275");
        QVERIFY(QMetaObject::invokeMethod(duration, "editingFinished"));
        // A draft on one shortcut cannot overwrite another after selection changes.
        duration->setProperty("text", "1900");
        scene.call("selectWidget", {first});
        QVERIFY(QMetaObject::invokeMethod(duration, "editingFinished"));
        QCOMPARE(duration->property("text").toString(), QString("1100"));
        QVERIFY(!toggle->property("checked").toBool());
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        const auto saved = reloaded.loadProfile("default")["widgets"].toList();
        QCOMPARE(saved[0].toMap()["settings"].toMap()["panDurationMs"].toInt(), 1100);
        QCOMPARE(saved[0].toMap()["settings"].toMap()["panAnimated"].toBool(), false);
        QCOMPARE(saved[1].toMap()["settings"].toMap()["panDurationMs"].toInt(), 275);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetPickerSupportsTilesSearchKeyboardAndBothEntryPoints()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 780}, {"height", 520}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *add = visualChild(window->contentItem(), "addWidgetButton");
        QVERIFY(board && add);
        auto *picker = board->findChild<QObject *>("widgetPicker");
        QVERIFY(picker);
        auto *search = picker->findChild<QQuickItem *>("widgetPickerSearch");
        auto *grid = picker->findChild<QQuickItem *>("widgetPickerGrid");
        QVERIFY(search && grid);
        auto api = scene.engine.newQObject(board);
        auto snapshot = [&]() { return api.property("getWidgetsSnapshot").callWithInstance(api).toVariant().toList(); };
        const QStringList kinds = {"Performance", "HomeMarker", "JumpLink", "Profiles"};
        QStringList icons;
        int count = 0;
        for (const auto &kind : kinds) {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
            QTRY_VERIFY(picker->property("opened").toBool());
            QTest::qWait(50); // Popup opening precedes the GridView's layout polish.
            QVERIFY(!picker->property("placeAtPointer").toBool());
            QCOMPARE(grid->property("count").toInt(), 4);
            QVERIFY(picker->property("x").toDouble() >= 0);
            QVERIFY(picker->property("y").toDouble() >= 0);
            QVERIFY(picker->property("x").toDouble() + picker->property("width").toDouble() <= window->width());
            QVERIFY(picker->property("y").toDouble() + picker->property("height").toDouble() <= window->height());
            auto *tile = visualChild(window->contentItem(), "pickerItem-" + kind);
            QVERIFY(tile);
            icons.append(tile->property("glyphName").toString());
            QVERIFY(tile->isVisible() && tile->width() >= 160 && tile->height() >= 120);
            const auto bottom = tile->mapToItem(grid, QPointF(0, tile->height())).y();
            QVERIFY(bottom <= grid->height());
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, tile->mapToScene(QPointF(tile->width()/2, tile->height()/2)).toPoint());
            QTRY_VERIFY(!picker->property("visible").toBool());
            QCOMPARE(snapshot().size(), ++count);
            QCOMPARE(snapshot().last().toMap()["kind"].toString(), kind);
        }
        icons.removeDuplicates();
        QCOMPARE(icons.size(), 4);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        search->setProperty("text", "no-such-widget");
        QTRY_COMPARE(grid->property("count").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(snapshot().size(), count);
        QVERIFY(picker->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(grid->property("currentIndex").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QCOMPARE(snapshot().size(), count); // Existing Home is reused.
        api.property("applyWidgetsSnapshot").callWithInstance(api, {scene.engine.newArray(), false});
        api.property("centerOnWorldPoint").callWithInstance(api, {board->width()/2, board->height()/2});
        const auto position = QPointF(50, 490);
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, board->mapToScene(position).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        QVERIFY(picker->property("placeAtPointer").toBool());
        QCOMPARE(picker->property("spawnPosition").toPointF(), position);
        QVERIFY(picker->property("y").toDouble() + picker->property("height").toDouble() <= window->height());
        search->setProperty("text", "jump");
        QTRY_COMPARE(grid->property("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QCOMPARE(snapshot().size(), 1);
        QCOMPARE(snapshot().first().toMap()["kind"].toString(), QString("JumpLink"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void contextMenuGuidesFollowTheClickedWorldPointAndClearOnClose()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveSetting("ui.accent", "green"));
        QVERIFY(backend.saveProfile("next", profile("next")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        auto *picker = scene.object->findChild<QObject *>("widgetPicker");
        auto *vertical = visualChild(scene.window.contentItem(), "verticalDragGuide");
        auto *horizontal = visualChild(scene.window.contentItem(), "horizontalDragGuide");
        QVERIFY(picker && vertical && horizontal);
        scene.call("setViewZoom", {0.67});
        scene.call("centerOnWorldPoint", {-450, 900});
        const auto point = QPoint(1230, 770);
        const auto zoom = scene.object->property("zoom").toDouble();
        const auto worldPoint = QPointF((point.x() + scene.object->property("offsetX").toDouble())/zoom,
                                       (point.y() + scene.object->property("offsetY").toDouble())/zoom);
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, point);
        QTRY_VERIFY(picker->property("opened").toBool());
        QVERIFY(vertical->isVisible() && horizontal->isVisible());
        QCOMPARE(vertical->x(), double(point.x()));
        QCOMPARE(horizontal->y(), double(point.y()));
        QCOMPARE(vertical->property("color").value<QColor>(), backend.accentColor());
        QVERIFY(picker->property("x").toDouble() < point.x());
        QCOMPARE(picker->property("worldPosition").toPointF(), worldPoint);
        scene.call("setViewZoom", {1.25});
        QCOMPARE(vertical->x(), worldPoint.x()*1.25 - scene.object->property("offsetX").toDouble());
        QCOMPARE(horizontal->y(), worldPoint.y()*1.25 - scene.object->property("offsetY").toDouble());
        QTest::keyClick(&scene.window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        scene.call("showWidgetMenu");
        QTRY_VERIFY(picker->property("opened").toBool());
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        QTest::keyClick(&scene.window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, QPoint(300, 300));
        QTRY_VERIFY(picker->property("opened").toBool());
        QVERIFY(vertical->isVisible());
        QVERIFY(backend.saveSetting("profile.current", "next"));
        QTRY_VERIFY(!picker->property("visible").toBool());
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void pickerAndInspectorDrawersAnimateWithGlowWithoutMovingTheBoard()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveSetting("ui.accent", "green"));
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *panel = visualChild(window->contentItem(), "boardInspector");
        QVERIFY(board && panel);
        auto api = scene.engine.newQObject(board);
        auto *picker = board->findChild<QObject *>("widgetPicker");
        auto *menuGlow = board->findChild<QObject *>("pickerGridGlow");
        auto *panelGlow = board->findChild<QObject *>("inspectorGridGlow");
        QVERIFY(picker && menuGlow && panelGlow);
        const auto width = board->width();
        const auto offset = board->property("offsetX");
        api.property("showWidgetMenu").callWithInstance(api);
        QTRY_VERIFY(picker->property("opened").toBool());
        QTRY_COMPARE(menuGlow->property("spread").toDouble(), 1.0);
        QVERIFY(menuGlow->property("strength").toDouble() > 0.99);
        QCOMPARE(picker->property("glowRect").toRectF().width(), picker->property("width").toDouble());
        QVERIFY(QMetaObject::invokeMethod(picker, "close"));
        QTest::qWait(100);
        QVERIFY(menuGlow->property("spread").toDouble() > 0 && menuGlow->property("spread").toDouble() < 1);
        QTRY_COMPARE(menuGlow->property("strength").toDouble(), 0.0);
        api.property("openInspector").callWithInstance(api, {"settings"});
        QTest::qWait(80);
        QVERIFY(panel->property("reveal").toDouble() > 0 && panel->property("reveal").toDouble() < 1);
        QVERIFY(panel->x() > width - panel->width() && panel->x() < width);
        QTRY_COMPARE(panel->property("reveal").toDouble(), 1.0);
        QTRY_COMPARE(panelGlow->property("strength").toDouble(), 1.0);
        QCOMPARE(scene.engine.newQObject(panel).property("border").property("width").toInt(), 0);
        api.property("openInspector").callWithInstance(api, {"profiles"});
        QTest::qWait(70);
        QCOMPARE(panel->property("displayedPage").toString(), QString("settings"));
        QVERIFY(panel->property("reveal").toDouble() < 1);
        api.property("openInspector").callWithInstance(api, {"board"});
        QTRY_COMPARE(panel->property("displayedPage").toString(), QString("board"));
        QTRY_COMPARE(panel->property("reveal").toDouble(), 1.0);
        board->setProperty("inspectorOpen", false);
        QTest::qWait(70);
        const auto closing = panel->property("reveal").toDouble();
        QVERIFY(closing > 0 && closing < 1);
        board->setProperty("inspectorOpen", true);
        QCOMPARE(panel->property("reveal").toDouble(), closing);
        QTRY_COMPARE(panel->property("reveal").toDouble(), 1.0);
        board->setProperty("inspectorOpen", false);
        QTRY_COMPARE(panel->property("reveal").toDouble(), 0.0);
        QVERIFY(!panel->isVisible());
        QTRY_COMPARE(panelGlow->property("spread").toDouble(), 0.0);
        QCOMPARE(board->width(), width);
        QCOMPARE(board->property("offsetX"), offset);
        api.property("openInspector").callWithInstance(api, {"settings"});
        QTRY_COMPARE(panel->property("reveal").toDouble(), 1.0);
        board->setProperty("inspectorOpen", false);
        QTRY_COMPARE(panel->property("reveal").toDouble(), 0.0);
        QTest::keyClick(window, Qt::Key_I, Qt::ControlModifier);
        QTRY_COMPARE(board->property("inspectorPage").toString(), QString("widget"));
        QVERIFY(board->property("inspectorOpen").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void jumpWidthsFollowTextAndAnimateIconOnlyWithoutLosingSettings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto target = scene.call("addWidget", {"Performance"}).toString();
        const auto id = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"targetIdKey", target}, {"panDurationMs", 325}})});
        auto *chip = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(chip);
        QTRY_COMPARE(chip->width(), scene.call("measuredJumpWidth", {scene.call("titleForWidgetId", {target})}).toNumber());
        QTest::qWait(250);
        const auto narrow = chip->width();
        const QString longTitle = "A much longer destination label for this shortcut";
        scene.call("updateWidgetTitle", {target, longTitle});
        const auto wide = scene.call("measuredJumpWidth", {longTitle}).toNumber();
        QTest::qWait(70);
        QVERIFY(chip->width() > narrow && chip->width() < wide);
        QTRY_COMPARE(chip->width(), wide);
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"iconOnly", true}})});
        QTest::qWait(70);
        QVERIFY(chip->width() > 44 && chip->width() < wide);
        QTRY_COMPARE(chip->width(), 44.0);
        QTRY_VERIFY(!visualChild(chip, "cardMenuButton")->isVisible());
        QCOMPARE(chip->property("shortcutLabel").toString(), longTitle);
        scene.call("tidyLayout");
        QCOMPARE(chip->width(), 44.0);
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"iconOnly", false}})});
        QTest::qWait(70);
        QVERIFY(chip->width() > 44 && chip->width() < wide);
        QTRY_COMPARE(chip->width(), wide);
        scene.call("updateWidgetTitle", {target, "A"});
        QTRY_COMPARE(chip->width(), scene.call("measuredJumpWidth", {"A"}).toNumber());
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default")["widgets"].toList();
        const auto link = saved[1].toMap();
        QCOMPARE(link["w"].toDouble(), chip->width());
        QCOMPARE(link["settings"].toMap()["targetIdKey"].toString(), target);
        QCOMPARE(link["settings"].toMap()["panDurationMs"].toInt(), 325);
        QVERIFY(!link["settings"].toMap()["iconOnly"].toBool());
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(saved), false});
        auto *restored = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(restored);
        QTRY_COMPARE(restored->width(), link["w"].toDouble());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void sidebarBackgroundIsIndependentAndConfigurableWithItsOwnDefault()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveSetting("board.gridBgAlpha", 0));
        QVERIFY(backend.saveProfile("fresh", profile("fresh")));
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *sidebar = visualChild(window->contentItem(), "workspaceSidebar");
        auto *inspector = visualChild(window->contentItem(), "boardInspector");
        QVERIFY(board && sidebar && inspector);
        QCOMPARE(board->property("gridBgColor").value<QColor>().alpha(), 0);
        QCOMPARE(sidebar->property("color").value<QColor>(), QColor("#131b27"));
        QCOMPARE(inspector->property("color").value<QColor>(), sidebar->property("color").value<QColor>());
        auto api = scene.engine.newQObject(board);
        api.property("openInspector").callWithInstance(api, {"settings"});
        auto *loader = visualChild(window->contentItem(), "inspector-settings");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto *editor = loader->property("item").value<QObject *>()->findChild<QObject *>("sidebarColorEditor");
        QVERIFY(editor);
        auto *input = editor->findChild<QObject *>("backgroundRgbaInput");
        auto *reset = editor->findChild<QObject *>("backgroundDefaultButton");
        QVERIFY(input && reset);
        input->setProperty("text", "rgba(40, 50, 60, 0.7)");
        auto edit = scene.engine.newQObject(editor);
        edit.property("applyRgba").callWithInstance(edit);
        QCOMPARE(sidebar->property("color").value<QColor>().red(), 40);
        QVERIFY(qAbs(sidebar->property("color").value<QColor>().alphaF() - 0.7) < 0.0001);
        QCOMPARE(inspector->property("color").value<QColor>(), sidebar->property("color").value<QColor>());
        QCOMPARE(board->property("gridBgColor").value<QColor>().alpha(), 0);
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend restored(nullptr, directory.path());
        QCOMPARE(restored.loadSetting("ui.sidebarBgHex").toString(), QString("#28323c"));
        QVERIFY(QMetaObject::invokeMethod(reset, "clicked"));
        QCOMPARE(sidebar->property("color").value<QColor>(), QColor("#131b27"));
        QCOMPARE(inspector->property("color").value<QColor>(), sidebar->property("color").value<QColor>());
        QCOMPARE(board->property("gridBgColor").value<QColor>().alpha(), 0);
        QVERIFY(backend.saveSetting("ui.sidebarBgAlpha", 0.2));
        QVERIFY(backend.saveSetting("profile.current", "fresh"));
        QTRY_COMPARE(sidebar->property("color").value<QColor>(), QColor("#131b27"));
        QCOMPARE(inspector->property("color").value<QColor>(), sidebar->property("color").value<QColor>());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void mdiCatalogPreservesIdsAliasesPathsAndLicenceExclusions()
    {
        DesktopIconLibrary library;
        QTRY_VERIFY(library.ready());
        QVERIFY(library.count() > 0);
        QCOMPARE(library.search("").size(), library.count());
        QCOMPARE(library.canonicalId(" MDI:LIGHTBULB "), QString("mdi:lightbulb"));
        QCOMPARE(library.canonicalId("mdi:user"), QString("mdi:account"));
        QCOMPARE(library.search("user").first(), QString("mdi:account"));
        QCOMPARE(library.search("mdi:lightbulb").first(), QString("mdi:lightbulb"));
        QVERIFY(library.search("lightbulb outline").contains("mdi:lightbulb-outline"));
        QVERIFY(library.search("no-such-icon-123456").isEmpty());
        QVERIFY(library.pathFor("mdi:missing-icon-123456").isEmpty());
        const auto source = QJsonDocument::fromJson(bytes(":/what/desktop/mdi/catalog.json")).object();
        QCOMPARE(library.version(), source["version"].toString());
        QCOMPARE(library.count(), source["icons"].toArray().size());
        for (const auto &value : source["icons"].toArray()) {
            const auto entry = value.toObject();
            const auto id = "mdi:" + entry["name"].toString();
            QCOMPARE(library.canonicalId(id), id);
            QCOMPARE(library.pathFor(id), entry["path"].toString());
            QVERIFY(!library.pathFor(id).isEmpty());
        }
        const auto provenance = QJsonDocument::fromJson(bytes(":/what/desktop/mdi/provenance.json")).object();
        QCOMPARE(provenance["included"].toInt(), library.count());
        for (const auto &excluded : provenance["excluded"].toArray())
            QVERIFY2(library.canonicalId(excluded.toString()).isEmpty(), qPrintable(excluded.toString()));
        QVERIFY(!bytes(":/what/desktop/mdi/licenses/Apache-2.0.txt").isEmpty());
        QVERIFY(!bytes(":/what/desktop/mdi/licenses/NOTICE.txt").isEmpty());
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 100; ++i) library.search("lightbulb outline");
        qInfo() << "100 MDI catalogue searches (ms):" << timer.elapsed();
    }

    void iconPickerSearchSelectionResetAndPersistenceAreScopedToTheWidget()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto first = scene.call("addWidget", {"Performance"}).toString();
        const auto second = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("selectWidget", {first});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize(QSizeF(344, 800));
        auto *browse = inspector->findChild<QObject *>("browseWidgetIcons");
        auto *picker = inspector->findChild<QObject *>("iconPicker");
        auto *input = inspector->findChild<QQuickItem *>("widgetIconInput");
        auto *reset = inspector->findChild<QObject *>("resetWidgetIcon");
        QVERIFY(browse && picker && input && reset);
        auto *search = picker->findChild<QQuickItem *>("iconSearchInput");
        auto *grid = picker->findChild<QQuickItem *>("iconResultsGrid");
        QVERIFY(search && grid);
        QVERIFY(QMetaObject::invokeMethod(browse, "clicked"));
        QTRY_VERIFY(picker->property("opened").toBool());
        QTRY_VERIFY(backend.iconLibrary()->ready());
        QTRY_COMPARE(grid->property("count").toInt(), backend.iconLibrary()->count());
        // A large catalogue must create only the visible cells, not thousands of shapes.
        auto *content = grid->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        QVERIFY(content->childItems().size() < 150);
        search->setProperty("text", "mdi:lightbulb");
        QTest::keyClick(&scene.window, Qt::Key_Return); // Flush pending search before choosing.
        QTRY_VERIFY(!picker->property("visible").toBool());
        QCOMPARE(input->property("text").toString(), QString("mdi:lightbulb"));
        auto *card = visualChild(scene.window.contentItem(), "card-" + first);
        QVERIFY(card);
        QCOMPARE(card->property("iconName").toString(), QString("mdi:lightbulb"));
        auto *glyph = visualChild(card, "widgetHeaderIcon");
        QVERIFY(glyph);
        QCOMPARE(glyph->property("svgPath").toString(), backend.iconLibrary()->pathFor("mdi:lightbulb"));
        QVERIFY(QMetaObject::invokeMethod(browse, "clicked"));
        QTRY_VERIFY(picker->property("opened").toBool());
        search->setProperty("text", "no-such-icon-123456");
        QTRY_COMPARE(grid->property("count").toInt(), 0);
        QTest::keyClick(&scene.window, Qt::Key_Return);
        QVERIFY(picker->property("opened").toBool());
        scene.call("selectWidget", {second});
        QTRY_VERIFY(!picker->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(picker, "chosen", Q_ARG(QString, "mdi:fan")));
        QVERIFY(input->property("text").toString().isEmpty());
        input->forceActiveFocus();
        QTRY_VERIFY(input->property("currentTarget").toBool());
        input->setProperty("text", "mdi:user");
        QVERIFY(QMetaObject::invokeMethod(input, "editingFinished"));
        QCOMPARE(input->property("text").toString(), QString("mdi:account"));
        auto *link = visualChild(scene.window.contentItem(), "card-" + second);
        QVERIFY(link);
        QTRY_VERIFY(visualChild(link, "shortcutIcon"));
        QCOMPARE(visualChild(link, "shortcutIcon")->property("name").toString(), QString("mdi:account"));
        input->setProperty("text", "mdi:apple");
        QVERIFY(QMetaObject::invokeMethod(input, "editingFinished"));
        QCOMPARE(visualChild(link, "shortcutIcon")->property("name").toString(), QString("mdi:account"));
        scene.call("selectWidget", {first});
        QCOMPARE(input->property("text").toString(), QString("mdi:lightbulb"));
        QVERIFY(QMetaObject::invokeMethod(reset, "clicked"));
        QCOMPARE(card->property("iconName").toString(), QString("mdi:chart-line"));
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        const auto saved = reloaded.loadProfile("default")["widgets"].toList();
        QVERIFY(saved[0].toMap()["settings"].toMap()["icon"].toString().isEmpty());
        QCOMPARE(saved[1].toMap()["settings"].toMap()["icon"].toString(), QString("mdi:account"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void whatBlueAccentSupportsCustomColoursAndReset()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QCOMPARE(backend.accentColor(), QColor("#1eb9e8"));
        Scene scene(backend, "controls/AccentColorEditor.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *input = scene.object->findChild<QObject *>("accentHexInput");
        auto *reset = scene.object->findChild<QObject *>("resetAccentButton");
        QVERIFY(input && reset);
        scene.call("save", {"#BA31CF"});
        QCOMPARE(backend.accentColor(), QColor("#ba31cf"));
        QCOMPARE(input->property("text").toString(), QString("#ba31cf"));
        scene.call("save", {"invalid"});
        QVERIFY(scene.object->property("invalidInput").toBool());
        QCOMPARE(backend.accentColor(), QColor("#ba31cf"));
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reloaded(nullptr, directory.path());
        QCOMPARE(reloaded.accentColor(), QColor("#ba31cf"));
        QVERIFY(QMetaObject::invokeMethod(reset, "clicked"));
        QCOMPARE(backend.accentColor(), QColor("#1eb9e8"));
        QVERIFY(!scene.object->property("invalidInput").toBool());
        QVERIFY(backend.saveSetting("ui.accent", "purple"));
        QCOMPARE(input->property("text").toString(), QString("#c6b2e8"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetIconsAndColoursAreIndependentAcrossKindsAndPersist()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const QStringList kinds{"Performance", "Performance", "HomeMarker", "JumpLink"};
        const QStringList colours{"#e4358f", "#ffb045", "#78dd34", "#ac67ff"};
        QStringList ids;
        for (const auto &kind : kinds) ids.append(scene.call("addWidget", {kind}).toString());
        scene.call("selectWidget", {ids[0]});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize(QSizeF(344, 800));
        auto *iconInput = inspector->findChild<QQuickItem *>("widgetIconInput");
        auto *colourInput = inspector->findChild<QQuickItem *>("widgetIconColorInput");
        auto *preview = inspector->findChild<QObject *>("widgetIconPreview");
        auto *reset = inspector->findChild<QObject *>("resetWidgetIconColor");
        auto *picker = inspector->findChild<QObject *>("iconPicker");
        QVERIFY(iconInput && colourInput && preview && reset && picker);
        for (int i = 0; i < ids.size(); ++i) {
            scene.call("selectWidget", {ids[i]});
            iconInput->forceActiveFocus();
            QTRY_VERIFY(iconInput->property("currentTarget").toBool());
            iconInput->setProperty("text", "mdi:lightbulb");
            QVERIFY(QMetaObject::invokeMethod(iconInput, "editingFinished"));
            colourInput->forceActiveFocus();
            QTRY_VERIFY(colourInput->property("currentTarget").toBool());
            colourInput->setProperty("text", colours[i].toUpper());
            QVERIFY(QMetaObject::invokeMethod(colourInput, "textEdited"));
            QVERIFY(QMetaObject::invokeMethod(colourInput, "editingFinished"));
            QCOMPARE(preview->property("ink").value<QColor>(), QColor(colours[i]));
            QCOMPARE(picker->property("iconColor").value<QColor>(), QColor(colours[i]));
            auto *card = visualChild(scene.window.contentItem(), "card-" + ids[i]);
            QVERIFY(card);
            QTRY_VERIFY(visualChild(card, i < 2 ? "widgetHeaderIcon" : "shortcutIcon"));
            auto *glyph = visualChild(card, i < 2 ? "widgetHeaderIcon" : "shortcutIcon");
            QCOMPARE(glyph->property("name").toString(), QString("mdi:lightbulb"));
            QCOMPARE(glyph->property("ink").value<QColor>(), QColor(colours[i]));
            QCOMPARE(card->property("accent").value<QColor>(), backend.accentColor());
        }
        scene.call("patchWidgetSettings", {ids[3], scene.engine.toScriptValue(QVariantMap{{"iconOnly", true}, {"panDurationMs", 375}, {"targetIdKey", ids[0]}})});
        auto *link = visualChild(scene.window.contentItem(), "card-" + ids[3]);
        QTRY_COMPARE(link->width(), 44.0);
        QCOMPARE(visualChild(link, "shortcutIcon")->property("ink").value<QColor>(), QColor(colours[3]));
        scene.call("selectWidget", {ids[0]});
        QCOMPARE(colourInput->property("text").toString(), colours[0]);
        colourInput->forceActiveFocus();
        colourInput->setProperty("text", "invalid");
        QVERIFY(QMetaObject::invokeMethod(colourInput, "textEdited"));
        QVERIFY(QMetaObject::invokeMethod(colourInput, "editingFinished"));
        QCOMPARE(preview->property("ink").value<QColor>(), QColor(colours[0]));
        QVERIFY(QMetaObject::invokeMethod(reset, "clicked"));
        QCOMPARE(preview->property("ink").value<QColor>(), backend.accentColor());
        // Merely focusing/leaving the field must not freeze the inherited accent.
        QVERIFY(QMetaObject::invokeMethod(colourInput, "editingFinished"));
        QVERIFY(backend.saveSetting("ui.accent", "#1279ad"));
        QCOMPARE(preview->property("ink").value<QColor>(), QColor("#1279ad"));
        QCOMPARE(visualChild(link, "shortcutIcon")->property("ink").value<QColor>(), QColor(colours[3]));
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        const auto saved = reloaded.loadProfile("default")["widgets"].toList();
        QCOMPARE(saved.size(), 4);
        for (int i = 0; i < saved.size(); ++i) {
            const auto settings = saved[i].toMap()["settings"].toMap();
            QCOMPARE(settings["icon"].toString(), QString("mdi:lightbulb"));
            QCOMPARE(settings["iconColor"].toString(), i == 0 ? QString() : colours[i]);
        }
        QCOMPARE(saved[3].toMap()["settings"].toMap()["panDurationMs"].toInt(), 375);
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(saved), false});
        auto *restored = visualChild(scene.window.contentItem(), "card-" + ids[3]);
        QTRY_VERIFY(visualChild(restored, "shortcutIcon"));
        QCOMPARE(visualChild(restored, "shortcutIcon")->property("ink").value<QColor>(), QColor(colours[3]));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void iconColourDraftsAndDialogResultsCannotLeakAcrossSelectionsOrProfiles()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "shared-id")));
        QVERIFY(backend.saveProfile("second", profile("second", "shared-id")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "card-shared-id"));
        const auto other = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.call("selectWidget", {"shared-id"});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "controls/WidgetIconColorEditor.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto *item = qobject_cast<QQuickItem *>(editor.get());
        item->setParentItem(scene.window.contentItem());
        item->setSize(QSizeF(300, 180));
        auto *input = editor->findChild<QQuickItem *>("widgetIconColorInput");
        auto *dialog = editor->findChild<QObject *>("widgetIconColorDialog");
        QVERIFY(input && dialog);
        editor->setProperty("dialogTarget", "shared-id");
        editor->setProperty("dialogProfile", "default");
        dialog->setProperty("color", QColor("#eb3499"));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
        QCOMPARE(editor->property("displayColor").value<QColor>(), QColor("#eb3499"));
        input->forceActiveFocus();
        QTRY_VERIFY(input->property("currentTarget").toBool());
        input->setProperty("text", "#dcba98");
        QVERIFY(QMetaObject::invokeMethod(input, "textEdited"));
        scene.call("selectWidget", {other});
        QVERIFY(QMetaObject::invokeMethod(input, "editingFinished"));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
        QCOMPARE(editor->property("displayColor").value<QColor>(), backend.accentColor());
        scene.call("selectWidget", {"shared-id"});
        QCOMPARE(editor->property("displayColor").value<QColor>(), QColor("#eb3499"));
        QVERIFY(backend.saveSetting("profile.current", "second"));
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("second"));
        scene.call("selectWidget", {"shared-id"});
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
        QCOMPARE(editor->property("displayColor").value<QColor>(), backend.accentColor());
        auto api = scene.engine.newQObject(editor.get());
        api.property("saveColor").callWithInstance(api, {"#654321", "shared-id", "second"});
        QCOMPARE(editor->property("displayColor").value<QColor>(), QColor("#654321"));
        QVERIFY(backend.saveSetting("profile.current", "default"));
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("default"));
        scene.call("selectWidget", {"shared-id"});
        QCOMPARE(editor->property("displayColor").value<QColor>(), QColor("#eb3499"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void sidebarHomeFollowsMovedPrimaryAndSharesAnimationSettings()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto first = scene.call("addWidget", {"HomeMarker"}).toString();
        const auto second = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.object->setProperty("snapToGrid", false);
        const auto halfHomeWidth = scene.call("measuredJumpWidth", {"Home"}).toNumber()/2;
        scene.call("_persistCardMoved", {first, -halfHomeWidth, -22});
        scene.call("_persistCardMoved", {second, -400-halfHomeWidth, 278});
        scene.call("patchWidgetSettings", {second, scene.engine.toScriptValue(QVariantMap{{"homeX", 9999}, {"homeY", 9999}, {"panDurationMs", 200}})});
        QCOMPARE(second, first); // A grid has exactly one Home.
        QCOMPARE(scene.call("homeMarkerIdKey").toString(), second);
        scene.call("setViewZoom", {1.6});
        scene.call("centerOnWorldPoint", {700, 600});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "AppSidebar.qml"));
        std::unique_ptr<QObject> sidebar(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(sidebar, qPrintable(component.errorString()));
        auto *rail = qobject_cast<QQuickItem *>(sidebar.get());
        rail->setParentItem(scene.window.contentItem());
        rail->setSize(QSizeF(52, 800)); rail->setX(1228);
        auto *home = visualChild(rail, "sidebarHomeButton");
        QVERIFY(home);
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, home->mapToScene(QPointF(20, 20)).toPoint());
        QVERIFY(scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("navigationDurationMs").toInt(), 200);
        // Input delivery may advance the animation by a frame on a busy runner.
        QVERIFY(scene.object->property("currentCenterX").toDouble() <= 700.0);
        QVERIFY(scene.object->property("currentCenterX").toDouble() > -400.0);
        QTRY_VERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), -400.0);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), 300.0);
        QCOMPARE(scene.object->property("zoom").toDouble(), 1.6);
        scene.call("_persistCardMoved", {second, 320-halfHomeWidth, -222});
        scene.call("patchWidgetSettings", {second, scene.engine.toScriptValue(QVariantMap{{"panAnimated", false}})});
        QVERIFY(QMetaObject::invokeMethod(home, "clicked"));
        QVERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), 320.0);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), -200.0);
        scene.call("requestRemoveWidget", {second});
        QCOMPARE(scene.call("homeMarkerIdKey").toString(), QString());
        scene.call("returnHome");
        QTRY_VERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), 0.0);
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), 0.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetPickerReanchorsOnRepeatedRightClickAndInterruptedClose()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        auto *picker = scene.object->findChild<QObject *>("widgetPicker");
        auto *search = picker->findChild<QQuickItem *>("widgetPickerSearch");
        auto *motion = picker->findChild<QObject *>("menuMotion");
        QVERIFY(picker && search && motion);
        for (const auto &point : {QPoint(100, 100), QPoint(700, 200), QPoint(150, 180)}) {
            const auto wasOpen = picker->property("opened").toBool();
            const auto oldX = picker->property("x").toDouble();
            QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, point);
            if (wasOpen) {
                QTest::qWait(70);
                const auto movingX = picker->property("x").toDouble();
                QVERIFY(movingX > qMin(oldX, double(point.x())) && movingX < qMax(oldX, double(point.x())));
                QCOMPARE(picker->property("glowRect").toRectF().x(), movingX);
            }
            QTRY_VERIFY(picker->property("opened").toBool());
            QTRY_COMPARE(picker->property("spawnPosition").toPointF(), QPointF(point));
            QTRY_COMPARE(picker->property("x").toDouble(), double(point.x()));
            QTRY_COMPARE(picker->property("y").toDouble(), double(point.y()));
            QVERIFY(!motion->property("active").toBool());
        }
        search->setProperty("text", "jump");
        QTest::qWait(40);
        search->setProperty("text", "");
        QTest::qWait(40);
        QCOMPARE(picker->property("y").toDouble(), 180.0);
        QTest::keyClick(&scene.window, Qt::Key_Escape);
        QTest::qWait(60);
        const auto closing = picker->property("reveal").toDouble();
        QVERIFY(closing > 0 && closing < 1);
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, QPoint(750, 120));
        QTRY_VERIFY(picker->property("opened").toBool());
        QCOMPARE(picker->property("spawnPosition").toPointF(), QPointF(750, 120));
        QCOMPARE(picker->property("reveal").toDouble(), 1.0);
        QVERIFY(QMetaObject::invokeMethod(picker, "close"));
        QTRY_VERIFY(!picker->property("visible").toBool());
        QVERIFY(!motion->property("active").toBool());
        QVERIFY(backend.saveSetting("ui.menuAnimations", false));
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, QPoint(300, 300));
        QTRY_VERIFY(picker->property("opened").toBool());
        QCOMPARE(picker->property("reveal").toDouble(), 1.0);
        QVERIFY(!motion->property("active").toBool());
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, QPoint(100, 150));
        QTRY_COMPARE(picker->property("x").toDouble(), 100.0);
        QCOMPARE(picker->property("y").toDouble(), 150.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetContextAndIconMenusAnimateAndReleaseTheirEffect()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        for (const auto &file : {QString("contexts/WidgetContext.qml"), QString("controls/IconPicker.qml")}) {
            QQmlComponent component(&scene.engine, QUrl(QString(WHAT_DESKTOP_QML_URL "") + file));
            QVariantMap initial{{"parent", QVariant::fromValue(scene.window.contentItem())}};
            if (file.contains("IconPicker")) initial["library"] = QVariant::fromValue(backend.iconLibrary());
            std::unique_ptr<QObject> popup(component.createWithInitialProperties(initial));
            QVERIFY2(popup, qPrintable(component.errorString()));
            auto *motion = popup->findChild<QObject *>("menuMotion");
            QVERIFY(motion);
            QVERIFY(QMetaObject::invokeMethod(popup.get(), "open"));
            QTest::qWait(60);
            QVERIFY(popup->property("reveal").toDouble() > 0 && popup->property("reveal").toDouble() < 1);
            QTRY_VERIFY(popup->property("opened").toBool());
            QCOMPARE(popup->property("reveal").toDouble(), 1.0);
            QVERIFY(!motion->property("active").toBool());
            QVERIFY(QMetaObject::invokeMethod(popup.get(), "close"));
            QTest::qWait(60);
            QVERIFY(popup->property("reveal").toDouble() > 0 && popup->property("reveal").toDouble() < 1);
            QTRY_VERIFY(!popup->property("visible").toBool());
            QVERIFY(!motion->property("active").toBool());
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void homeWidthsAndIconOnlyControlsMatchLinkersAndPersist()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"HomeMarker"}).toString();
        auto *chip = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(chip);
        QTRY_VERIFY(visualChild(chip, "homeShortcutLabel"));
        QTest::qWait(250);
        const auto shortWidth = chip->width();
        const QString label = "Home in the far corner of the workshop";
        scene.call("updateWidgetTitle", {id, label});
        const auto fullWidth = scene.call("measuredJumpWidth", {label}).toNumber();
        QTest::qWait(70);
        QVERIFY(chip->width() > shortWidth && chip->width() < fullWidth);
        QTRY_COMPARE(chip->width(), fullWidth);
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"primary", true}, {"panDurationMs", 250}, {"iconColor", "#ff9988"}})});

        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize(QSizeF(344, 800)); panel->setX(900);
        auto *toggle = inspector->findChild<QQuickItem *>("shortcutIconOnly");
        QVERIFY(toggle && toggle->isVisible());
        toggle->setProperty("checked", true);
        QVERIFY(QMetaObject::invokeMethod(toggle, "toggled"));
        QTest::qWait(70);
        QVERIFY(chip->width() > 44 && chip->width() < fullWidth);
        QTRY_COMPARE(chip->width(), 44.0);
        QTRY_VERIFY(!visualChild(chip, "homeShortcutLabel")->isVisible());
        QTRY_VERIFY(!visualChild(chip, "cardMenuButton")->isVisible());
        QCOMPARE(chip->property("shortcutLabel").toString(), label);
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, chip->mapToScene(QPointF(22, 22)).toPoint());
        auto *menu = chip->findChild<QObject *>("widgetContextMenu");
        QVERIFY(menu);
        QTRY_VERIFY(menu->property("opened").toBool());
        QObject *showLabel = nullptr;
        for (auto *child : menu->findChildren<QObject *>())
            if (child->property("text").toString() == "Show label" && child->metaObject()->indexOfSignal("triggered()") >= 0)
                showLabel = child;
        QVERIFY(showLabel);
        QVERIFY(QMetaObject::invokeMethod(showLabel, "triggered"));
        QTRY_COMPARE(chip->width(), fullWidth);
        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        toggle->setProperty("checked", true);
        QVERIFY(QMetaObject::invokeMethod(toggle, "toggled"));
        QTRY_COMPARE(chip->width(), 44.0);
        scene.call("centerOnWorldPoint", {-900, -600});
        scene.call("returnHome");
        QTRY_VERIFY(!scene.object->property("navigationRunning").toBool());
        QCOMPARE(scene.object->property("currentCenterX").toDouble(), chip->x() + 22);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default")["widgets"].toList();
        const auto settings = saved.first().toMap()["settings"].toMap();
        QVERIFY(settings["iconOnly"].toBool());
        QVERIFY(settings["primary"].toBool());
        QCOMPARE(settings["panDurationMs"].toInt(), 250);
        QCOMPARE(settings["iconColor"].toString(), QString("#ff9988"));
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(saved), false});
        auto *restored = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(restored);
        QTRY_COMPARE(restored->width(), 44.0);
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"iconOnly", false}})});
        QTRY_COMPARE(restored->width(), fullWidth);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetContextLightsGridAndGuidesUntilClosedOrRemoved()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("next", profile("next")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        scene.call("setViewZoom", {0.67});
        scene.call("centerOnWidgetId", {id});
        QTest::qWait(250);
        auto *chip = visualChild(scene.window.contentItem(), "card-" + id);
        auto *button = visualChild(chip, "cardMenuButton");
        auto *menu = chip->findChild<QObject *>("widgetContextMenu");
        auto *glow = scene.object->findChild<QObject *>("pickerGridGlow");
        auto *grid = scene.object->findChild<QObject *>("boardGrid");
        auto *vertical = visualChild(scene.window.contentItem(), "verticalDragGuide");
        auto *horizontal = visualChild(scene.window.contentItem(), "horizontalDragGuide");
        QVERIFY(button && menu && glow && grid && vertical && horizontal);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(menu->property("opened").toBool());
        QTRY_COMPARE(glow->property("strength").toDouble(), 1.0);
        QTRY_COMPARE(glow->property("spread").toDouble(), 1.0);
        QVERIFY(vertical->isVisible() && horizontal->isVisible());
        QVERIFY(chip->property("selected").toBool());
        QCOMPARE(vertical->x(), chip->x()*0.67-scene.object->property("offsetX").toDouble());
        QCOMPARE(horizontal->y(), chip->y()*0.67-scene.object->property("offsetY").toDouble());
        const auto lightRect = grid->property("u_menuRect").value<QVector4D>();
        QVERIFY(qAbs(lightRect.x()-menu->property("x").toDouble()) < 0.01);
        QVERIFY(qAbs(lightRect.y()-menu->property("y").toDouble()) < 0.01);
        QCOMPARE(vertical->property("color").value<QColor>(), backend.accentColor());
        const auto light = grid->property("u_menuLight").value<QVector4D>();
        QVERIFY(qAbs(light.x()-backend.accentColor().redF()) < 0.001);
        QCOMPARE(light.w(), 1.0f);
        scene.call("setViewZoom", {1.25});
        QCOMPARE(vertical->x(), chip->x()*1.25-scene.object->property("offsetX").toDouble());
        QTest::keyClick(&scene.window, Qt::Key_Escape);
        QTest::qWait(80);
        QVERIFY(glow->property("strength").toDouble() > 0 && glow->property("strength").toDouble() < 1);
        QTRY_COMPARE(glow->property("strength").toDouble(), 0.0);
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        scene.call("centerOnWidgetId", {id});
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, chip->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
        QTRY_COMPARE(glow->property("strength").toDouble(), 1.0);
        const auto lastRect = scene.object->property("widgetMenuGlowRect").toRectF();
        scene.call("requestRemoveWidget", {id});
        QTRY_VERIFY(scene.object->property("widgetContextMenu").isNull());
        QTRY_COMPARE(glow->property("strength").toDouble(), 0.0);
        QCOMPARE(scene.object->property("widgetMenuGlowRect").toRectF(), lastRect);
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        const auto home = scene.call("addWidget", {"HomeMarker"}).toString();
        chip = visualChild(scene.window.contentItem(), "card-" + home);
        button = visualChild(chip, "cardMenuButton");
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(scene.object->property("widgetMenuVisible").toBool());
        QVERIFY(backend.saveSetting("profile.current", "next"));
        QTRY_VERIFY(!scene.object->property("widgetMenuVisible").toBool());
        QTRY_COMPARE(glow->property("strength").toDouble(), 0.0);
        QVERIFY(!vertical->isVisible() && !horizontal->isVisible());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void linkPickingCannotCrossProfilesOrSurviveSourceRemoval()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto source = scene.call("addWidget", {"JumpLink"}).toString();
        const auto target = scene.call("addWidget", {"HomeMarker"}).toString();
        QVERIFY(scene.call("flushAutoSave").toBool());
        auto copy = backend.loadProfile("default");
        QVERIFY(backend.saveProfile("copy", copy));
        scene.call("beginLinkPick", {source, "targetIdKey"});
        QVERIFY(scene.object->property("linkPicking").toBool());
        QVERIFY(backend.saveSetting("profile.current", "copy"));
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("copy"));
        QVERIFY(!scene.object->property("linkPicking").toBool());
        scene.call("pickLinkTarget", {target});
        auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QVERIFY(widgets.first().toMap()["settings"].toMap()["targetIdKey"].toString().isEmpty());
        scene.call("beginLinkPick", {source, "targetIdKey"});
        scene.call("requestRemoveWidget", {source});
        QVERIFY(!scene.object->property("linkPicking").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void customWidgetTitlesSurviveSnapshotMigration()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        for (const auto &title : {QString("Widget temperatures"), QString("Widgets upstairs"), QString("Widget-maker")}) {
            scene.call("updateWidgetTitle", {id, title});
            const auto snapshot = scene.call("getWidgetsSnapshot");
            scene.call("applyWidgetsSnapshot", {snapshot, false});
            QCOMPARE(scene.call("titleForWidgetId", {id}).toString(), title);
        }
    }

    void undoTidyKeepsCurrentDerivedShortcutWidths()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto target = scene.call("addWidget", {"Performance"}).toString();
        const auto link = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("patchWidgetSettings", {link, scene.engine.toScriptValue(QVariantMap{{"targetIdKey", target}})});
        scene.call("tidyLayout");
        scene.call("patchWidgetSettings", {link, scene.engine.toScriptValue(QVariantMap{{"iconOnly", true}})});
        scene.call("undoTidyLayout");
        auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.last().toMap()["w"].toInt(), 44);
        scene.call("patchWidgetSettings", {link, scene.engine.toScriptValue(QVariantMap{{"iconOnly", false}})});
        scene.call("tidyLayout");
        scene.call("updateWidgetTitle", {target, "A much longer destination description"});
        const auto expected = scene.call("getWidgetsSnapshot").toVariant().toList().last().toMap()["w"];
        scene.call("undoTidyLayout");
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().last().toMap()["w"], expected);
    }

    void iconPickerHasContentDuringEntry()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "controls/IconPicker.qml"));
        std::unique_ptr<QObject> picker(component.createWithInitialProperties({
            {"parent", QVariant::fromValue(scene.window.contentItem())}, {"library", QVariant::fromValue(backend.iconLibrary())}}));
        QVERIFY2(picker, qPrintable(component.errorString()));
        QVERIFY(QMetaObject::invokeMethod(picker.get(), "open"));
        QTest::qWait(40);
        QVERIFY(!picker->property("opened").toBool());
        auto *grid = picker->findChild<QObject *>("iconResultsGrid");
        QVERIFY(grid);
        QVERIFY(grid->property("count").toInt() > 1000);
    }

    void invalidProfileVersionTypesAreRejectedAndPreserved()
    {
        for (const auto &version : {QVariant("2"), QVariant(1.5), QVariant(true), QVariant()}) {
            QTemporaryDir directory;
            QString path;
            { DesktopSettingsStore store(nullptr, directory.path()); path = store.profileFilePathForName("default"); }
            auto document = profile("default", "keep-me");
            document["profile"] = QVariantMap{{"name", "default"}, {"version", version}};
            const auto original = QJsonDocument::fromVariant(document).toJson();
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(original), original.size());
            file.close();
            { DesktopSettingsStore store(nullptr, directory.path());
              QVERIFY(!store.lastError().isEmpty());
              QVERIFY(!store.saveProfile("default", profile("default"))); }
            QCOMPARE(bytes(path), original);
        }
    }

    void pickerPlacementKeepsClickedWorldPointAcrossCameraChanges()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QTRY_COMPARE(scene.object->property("width").toDouble(), 1280.0);
        scene.object->setProperty("snapToGrid", false);
        auto *picker = scene.object->findChild<QObject *>("widgetPicker");
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, QPoint(350, 240));
        QTRY_VERIFY(picker->property("opened").toBool());
        const auto expected = picker->property("worldPosition").toPointF();
        scene.call("setViewZoom", {1.5});
        scene.call("centerOnWorldPoint", {640, 400});
        auto popup = scene.engine.newQObject(picker);
        popup.property("activateIndex").callWithInstance(popup, {1});
        const auto widget = scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
        QCOMPARE(widget["posX"].toDouble(), expected.x());
        QCOMPARE(widget["posY"].toDouble(), expected.y());
    }

    void gridColourOpacityAndZoomBoundsMatchTheRenderer()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/GridSettingsWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *input = scene.object->findChild<QObject *>("defaultZoomInput");
        QVERIFY(input);
        for (const auto &entry : QList<QPair<QString, double>>{{"0.1", 0.3}, {"5", 4}, {"invalid", 1}, {"1.25", 1.25}}) {
            input->setProperty("text", entry.first);
            scene.call("_applyDefaultZoom");
            QCOMPARE(backend.loadSetting("board.defaultZoom").toDouble(), entry.second);
            QCOMPARE(scene.object->property("defaultZoom").toDouble(), entry.second);
        }
        for (const auto &kind : {QString("Minor"), QString("Major")}) {
            auto *dialog = scene.object->findChild<QObject *>(kind.toLower() + "LineColorDialog");
            QVERIFY(dialog);
            dialog->setProperty("color", QColor::fromRgbF(0.2, 0.4, 0.6, 0.25));
            QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
            QCOMPARE(backend.loadSetting("board.grid" + kind + "Hex").toString(), QString("#336699"));
            QVERIFY(qAbs(backend.loadSetting("board.grid" + kind + "Alpha").toDouble() - 0.25) < 0.001);
        }
        QVERIFY(backend.flushPendingWrites());
        DesktopSettingsStore reloaded(nullptr, directory.path());
        QVERIFY(qAbs(reloaded.load("board.gridMinorAlpha").toDouble() - 0.25) < 0.001);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void activeProfileIsNotOfferedAsAReloadAction()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene board(backend);
        Scene profiles(backend, "widgets/ProfilesWidget.qml", {{"board", QVariant::fromValue(board.object.get())}});
        QVERIFY2(profiles.object, qPrintable(profiles.errors));
        auto *load = profiles.object->findChild<QObject *>("loadProfileButton");
        QVERIFY(load);
        QVERIFY(!load->property("enabled").toBool());
        profiles.call("loadProfile", {"default"});
        QVERIFY(profiles.object->property("toastText").toString().startsWith("Already active:"));
        QVERIFY(!profiles.object->property("toastError").toBool());
        QVERIFY2(profiles.warnings.isEmpty(), qPrintable(profiles.warnings.join('\n')));
    }

    void smallSettingsCardsKeepControlsScrollable()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/GridSettingsWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.window.resize(320, 240);
        auto *scroll = scene.object->findChild<QObject *>("widgetScroll");
        QVERIFY(scroll);
        QTRY_VERIFY(scroll->property("contentHeight").toDouble() > scroll->property("availableHeight").toDouble());
        QVERIFY(scroll->property("contentWidth").toDouble() <= scroll->property("availableWidth").toDouble());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }
};

QTEST_MAIN(ChuffHudTests)
#include "desktop_tests.moc"
