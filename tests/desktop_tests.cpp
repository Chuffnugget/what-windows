#define WHAT_DESKTOP_QML_URL "qrc:/qt/qml/WHAT/Desktop/"
#include <QApplication>
#include <QAccessible>
#include <QBuffer>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QPdfWriter>
#include <QPainter>
#include <QImage>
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
#include <QQmlIncubationController>
#include <QQmlProperty>
#include <QPointer>
#include <QQuickItem>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QWheelEvent>
#include <QRegularExpression>
#include <QSettings>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <utility>
#include "modules/desktop/DesktopBackend.h"
#include "modules/desktop/DesktopDocuments.h"
#include "modules/desktop/DesktopFrameMeter.h"
#include "modules/desktop/DesktopPageViewport.h"
#include "modules/desktop/DesktopHomeAssistant.h"
#include "modules/desktop/DesktopArchive.h"
#include "modules/desktop/DesktopLayoutYaml.h"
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
    // Keep the warning sink alive through object, window and engine teardown.
    QStringList warnings;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QObject> object;
    QString errors;

    static bool finishPending(QQmlIncubationController &controller)
    {
        // A replacement controller is not notified about work already queued
        // on its predecessor. Pump in slices, yielding for async component loads.
        return QTest::qWaitFor([&] {
            if (controller.incubatingObjectCount()) controller.incubateFor(10);
            return controller.incubatingObjectCount() == 0;
        }, 5000);
    }
    Scene(DesktopBackend &backend, const QString &file = "WidgetBoard.qml", const QVariantMap &initial = {})
    {
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &messages) {
            for (const auto &message : messages) warnings.append(message.toString());
        });
        engine.rootContext()->setContextProperty("backendManager", &backend);
        auto graphics = window.graphicsConfiguration();
        graphics.setTimestamps(true);
        window.setGraphicsConfiguration(graphics);
        window.resize(1280, 800);
        window.contentItem()->setSize(window.size());
        auto properties = initial;
        if (file == "WidgetBoard.qml")
            properties.insert("parent", QVariant::fromValue(window.contentItem()));
        QQmlComponent component(&engine, QUrl(QStringLiteral(WHAT_DESKTOP_QML_URL "") + file));
        object.reset(component.createWithInitialProperties(properties));
        errors = component.errorString();
        if (object && file == "WidgetBoard.qml") object->setProperty("editMode", true);
        if (object && file == "WidgetCard.qml") object->setProperty("editable", true);
        if (auto *item = qobject_cast<QQuickItem *>(object.get())) {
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
#ifdef Q_MOC_RUN
    void directDashboardSelection();
    void dashboardButtonSpacingAndStateBadge();
    void dashboardButtonRowPreservesFractionalColumns();
    void dashboardButtonSpacingFallback();
    void dashboardNativeStyleHints();
    void dashboardSensorRingUsesGrantedReadings();
    void dashboardBlindKeepsOptionsAndPermissions();
    void dashboardNestedEditorHints();
    void dashboardLabelAndIconKeyboard();
    void dashboardChipRowsAndNativeOptions();
    void dashboardCaptionStylesStayLiteral();
    void cameraStreamDeliveryStatus_data();
    void cameraStreamDeliveryStatus();
    void cameraSnapshotFallbackStatus();
    void cameraManualPlaybackRequiresFreshPlay();
    void cameraDuplicateConsumers();
    void cameraLateConsumerCredits();
    void cameraConsumersRespectSession();
    void cameraBackpressureAndHandover();
    void cameraRegistryRenameKeepsOneStream();
    void dashboardSelectionPreservesSource();
    void dashboardRefreshDiffSurvivesAsyncValidation();
    void dashboardPreviewCancelsLargeDraft();
    void dashboardImportedCardKeepsSourceHome();
    void cachedProfileSelectionRevalidatesChangedFiles();
    void cachedProfileSelectionKeepsUncommittedEdits();
    void dashboardReplacementPreservesExternalEdits();
    void queuedAutosavePreservesExternalEdits();
    void profileWriteRetryDiscardsObsoleteErrors();
    void incubatedCardDependencies_data();
    void incubatedCardDependencies();
    void incubatedNestedTabKeepsItsHeight();
    void liveChartRefreshesAllSeriesTogether();
    void graphStateIndicatorFollowsReading();
    void graphSeriesHeaderAndSampling_data();
    void graphSeriesHeaderAndSampling();
    void historyPlotRetiresPixelsAndKeepsGaps();
#else
#include "history_plot_cases.inc"
#include "incubated_card_cases.inc"
#include "desktop_profile_cache_cases.inc"
#include "dashboard_selection_cases.inc"
#include "dashboard_style_cases.inc"
#include "camera_status_cases.inc"
#include "camera_consumer_cases.inc"
#include "dashboard_refresh_cases.inc"
#include "dashboard_diff_cases.inc"
#endif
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

    void deleteOnlyTheConfirmedSelectedProfile() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVERIFY(backend.saveProfile("Studio", profile("Studio")));
        QVERIFY(backend.saveProfile("Gaming", profile("Gaming")));
        Scene scene(backend, "widgets/ProfilesWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *name = scene.object->findChild<QObject *>("desktopProfileName");
        auto *remove = scene.object->findChild<QObject *>("desktopDeleteProfile");
        auto *confirmation = scene.object->findChild<QObject *>("desktopProfileDeleteConfirmation");
        QVERIFY(name && remove && confirmation);
        scene.object->setProperty("selectedProfile", "Studio");
        name->setProperty("text", "Gaming");
        QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
        QTRY_VERIFY(confirmation->property("opened").toBool());
        QCOMPARE(confirmation->property("profileName").toString(), QString("Studio"));
        QVERIFY(backend.listProfiles().contains("Studio"));
        auto *cancel = visualChild(scene.window.contentItem(), "desktopCancelProfileDelete");
        QVERIFY(cancel && QMetaObject::invokeMethod(cancel, "clicked"));
        QTRY_VERIFY(!confirmation->property("visible").toBool());
        QVERIFY(backend.listProfiles().contains("Studio"));
        QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
        QTRY_VERIFY(confirmation->property("opened").toBool());
        auto *confirm = visualChild(scene.window.contentItem(), "desktopConfirmProfileDelete");
        QVERIFY(confirm && QMetaObject::invokeMethod(confirm, "clicked"));
        QVERIFY(!backend.listProfiles().contains("Studio"));
        QVERIFY(backend.listProfiles().contains("Gaming"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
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

    void profileWidgetLimitMatchesExport()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("Capacity", "w0");
        auto widgets = document.value("widgets").toList();
        auto widget = widgets.first().toMap();
        for (int i = 1; i < backend.maximumWidgets(); ++i) {
            widget["idKey"] = QString("w%1").arg(i);
            widgets.append(widget);
        }
        document["widgets"] = widgets;
        QVERIFY(backend.saveProfile("Capacity", document));
        QString error;
        QVERIFY2(!DesktopArchive::captureProfile(directory.path(), "Capacity", error).isEmpty(), qPrintable(error));
        widget["idKey"] = "overflow";
        widgets.append(widget);
        document["widgets"] = widgets;
        QVERIFY(!backend.saveProfile("Capacity", document));
        QVERIFY(backend.lastError().contains(QString::number(backend.maximumWidgets())));
        QCOMPARE(backend.loadProfile("Capacity").value("widgets").toList().size(), backend.maximumWidgets());
    }

    void largeProfileBackupAndPortableRedaction() {
        QTemporaryDir dir, restored;
        DesktopBackend backend(nullptr, dir.path());
        QVariantMap data;
        for (int i = 0; i < 16; ++i)
            data.insert(QString("field_%1").arg(i), QString(1000, 'a'));
        const QVariantMap action{{"installationId", "first"}, {"installationName", "Home"},
                                 {"entityId", "script.example"}, {"registryId", "reg1"},
                                 {"service", "script.example"}, {"data", data}};
        auto layout = profile("Large");
        QVariantList widgets;
        for (int i = 0; i < 270; ++i)
            widgets.append(QVariantMap{{"idKey", QString("w%1").arg(i)}, {"kind", "HaButton"},
                                       {"title", "Button"}, {"posX", i * 320}, {"posY", 120},
                                       {"w", 320}, {"h", 120}, {"settings", QVariantMap{{"action", action}}}});
        layout["widgets"] = widgets;
        QVERIFY(QJsonDocument::fromVariant(layout).toJson(QJsonDocument::Compact).size() > 4 * 1024 * 1024);
        QVERIFY(backend.saveProfile("Large", layout));
        QString error;
        const auto local = DesktopArchive::captureProfile(dir.path(), "Large", error);
        QVERIFY2(!local.isEmpty(), qPrintable(error));
        const auto binding = [](const QJsonObject &p) {
            return p["widgets"].toArray().first().toObject()["settings"].toObject()["action"].toObject();
        };
        QCOMPARE(binding(local)["data"].toObject(), QJsonObject::fromVariantMap(data));
        const auto path = restored.filePath("shared.whatdesktop");
        QCOMPARE(DesktopArchive::writeProfile(path, local), QString());
        const auto shared = DesktopArchive::readProfile(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(shared["widgets"].toArray().size(), 270);
        QVERIFY(!binding(shared).contains("data"));
        QVERIFY(!binding(shared).contains("registryId"));
        QVERIFY(binding(shared)["reviewRequired"].toBool());
        QVERIFY(backend.duplicateProfile("Large", "Copy"));
        QTRY_VERIFY_WITH_TIMEOUT(!backend.transferBusy(), 30000);
        QVERIFY(backend.listProfiles().contains("Copy"));
        QVERIFY(backend.duplicateProfile("Copy", "Renamed", true));
        QTRY_VERIFY_WITH_TIMEOUT(!backend.transferBusy(), 30000);
        QVERIFY(backend.listProfiles().contains("Renamed"));
        QVERIFY(!backend.listProfiles().contains("Copy"));
        const auto bundle = DesktopArchive::capture(dir.path(), error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto target = restored.filePath("desktop");
        QCOMPARE(DesktopArchive::prepare(target, bundle), QString());
        QCOMPARE(DesktopArchive::capture(target, error), bundle);
    }

    void desktopArchiveSizeBoundaries() {
        QTemporaryDir dir;
        const auto path = dir.filePath("layout.yaml");
        auto p = QJsonObject::fromVariantMap(profile("Capacity"));
        p["settings"] = QJsonObject{{"board.data", ""}, {"board.list", QJsonArray{
            "true", "0123", "false", "null", "café", "room", "hall", "kitchen"}}};
        const auto empty = DesktopLayoutYaml::profileDocument(p);
        const auto compact = QJsonDocument(empty).toJson(QJsonDocument::Compact).size();
        QVERIFY(DesktopLayoutYaml::encode(empty).size() > compact);
        const auto payload = DesktopArchive::maximumBytes - compact;
        auto padded = [&](qsizetype count, const QString &name) {
            auto copy = p;
            copy["profile"] = QJsonObject{{"name", name}, {"version", 1}};
            auto settings = p.value("settings").toObject();
            settings["board.data"] = QString(count, 'x');
            copy["settings"] = settings;
            return copy;
        };
        const auto full = padded(payload, "Capacity");
        const auto oversized = padded(payload + 1, "Capacity");
        QCOMPARE(DesktopLayoutYaml::write(path, DesktopLayoutYaml::profileDocument(full)), QString());
        QCOMPARE(QFileInfo(path).size(), DesktopArchive::maximumBytes);
        QFile compactFile(path);
        QVERIFY(compactFile.open(QIODevice::ReadOnly));
        QCOMPARE(compactFile.read(1), QByteArray("{"));
        compactFile.close();
        QVERIFY(!DesktopLayoutYaml::write(path, DesktopLayoutYaml::profileDocument(oversized)).isEmpty());
        QString error;
        QCOMPARE(DesktopLayoutYaml::readLocalProfile(path, error), full);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto part = payload / 2 + 1024;
        QJsonObject bundle{{"version", 1}, {"current", "Alpha"}, {"default", "Beta"},
                           {"profiles", QJsonArray{padded(part, "Alpha"), padded(part, "Beta")}}};
        // The 16 MiB reader limit applies separately to each layout.
        QVERIFY(DesktopArchive::valid(bundle));
        bundle["profiles"] = QJsonArray{padded(part, "Alpha"), padded(part, "Beta"),
                                        padded(part, "Gamma"), padded(part, "Delta")};
        QVERIFY(!DesktopArchive::valid(bundle));
        bundle["profiles"] = QJsonArray{padded(5, "Alpha"), padded(5, "Beta"), oversized};
        QVERIFY(!DesktopArchive::prepare(dir.filePath("rejected"), bundle).isEmpty());
        QVERIFY(!QFileInfo::exists(dir.filePath("rejected")));
    }

    void archivesRoundTripEveryProfileAndWidgetState() {
        QTemporaryDir source, restored;
        DesktopBackend backend(nullptr, source.path());
        QVERIFY(backend.saveProfile("Gaming", profile("Gaming", "temp")));
        QVERIFY(backend.saveProfile("Work", profile("Work", "clock")));
        QVERIFY(backend.saveSetting("profile.current", "Gaming"));
        QVERIFY(backend.saveSetting("profile.default", "Work"));
        QVERIFY(backend.flushPendingWrites());
        // Before the YAML state field, the card saved its fold state only in widgets.ini.
        QFile legacy(source.filePath("profiles/Gaming.yaml"));
        QVERIFY(legacy.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(legacy.write(QJsonDocument::fromVariant(profile("Gaming", "temp")).toJson()) > 0);
        legacy.close();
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

    void rejectedProfileCreationDoesNotBlockActiveBoardClose_data()
    {
        QTest::addColumn<bool>("badWidth");
        QTest::newRow("legacy-invalid-width") << true;
        QTest::newRow("legacy-excessive-nesting") << false;
    }

    void rejectedProfileCreationDoesNotBlockActiveBoardClose()
    {
        QFETCH(bool, badWidth);
        QTemporaryDir dir;
        auto rejected = profile("Rejected", "bad");
        if (badWidth) {
            auto widget = rejected.value("widgets").toList().first().toMap();
            widget["w"] = -1;
            rejected["widgets"] = QVariantList{widget};
        } else {
            // Version-one JSON is readable, but its converted layout exceeds
            // the YAML reader's depth budget during the first save.
            QVariant nested = QStringLiteral("value");
            for (int i = 0; i < 32; ++i) nested = QVariantMap{{"child", nested}};
            rejected["settings"] = QVariantMap{{"board.nested", nested}};
        }
        const auto doc = QJsonObject::fromVariantMap(rejected);
        const QJsonObject bundle{{"version", 1}, {"profiles", QJsonArray{doc}},
                                 {"current", "Rejected"}, {"default", "Rejected"}};
        const auto stage = dir.filePath("restore");
        QVERIFY(!DesktopArchive::prepare(stage, bundle).isEmpty());
        QVERIFY(!QFileInfo::exists(stage + "/profiles/Rejected.yaml"));
        QVERIFY(!QFileInfo::exists(stage + "/global.yaml"));
        const QJsonObject wrapper{{"format", "WHAT Desktop profile"}, {"version", 1}, {"profile", doc}};
        QFile archive(dir.filePath("legacy.whatdesktop"));
        QVERIFY(archive.open(QIODevice::WriteOnly));
        QVERIFY(archive.write(QJsonDocument(wrapper).toJson(QJsonDocument::Compact)) > 0);
        archive.close();

        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *board = scene.object->property("workspaceBoard").value<QQuickItem *>();
        QVERIFY(board);
        auto js = scene.engine.newQObject(board);
        const auto id = js.property("addWidget").callWithInstance(js, {"Performance"}).toString();
        QVERIFY(!id.isEmpty());
        QSignalSpy completed(&backend, &DesktopBackend::transferResult);
        backend.importProfile(archive.fileName());
        QTRY_COMPARE(completed.count(), 1);
        QVERIFY(!completed.last()[1].toBool());
        QVERIFY(!backend.transferBusy());
        QVERIFY(!backend.listProfiles().contains("Rejected"));
        QVERIFY(backend.loadProfile("Rejected").isEmpty());
        QVERIFY(scene.call("flushForClose").toBool());
        QVERIFY(!backend.saveProfile("Rejected", rejected));
        QVERIFY(backend.loadProfile("Rejected").isEmpty());
        QVERIFY(backend.flushPendingWrites());
        QCOMPARE(backend.loadSetting("profile.current").toString(), QString("default"));
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY(backend.saveProfile("Rejected", profile("Rejected", "repaired")));
        scene.call("beginGracefulQuit");
        QVERIFY(scene.object->property("quitting").toBool());
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(firstId(reopened.loadProfile("default")), id);
        QCOMPARE(firstId(reopened.loadProfile("Rejected")), QString("repaired"));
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
        QString error;
        const auto written = DesktopLayoutYaml::read(path, error).toVariantMap();
        QVERIFY2(error.isEmpty(), qPrintable(error));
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

    void failedInitialProfileKeepsBoardLockedUntilRecovery()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("profiles/default.yaml");
        QVERIFY(QDir().mkpath(dir.filePath("profiles")));
        QFile broken(path);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{broken profile");
        broken.close();
        {
            DesktopBackend backend(nullptr, dir.path());
            Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
            QVERIFY2(scene.object, qPrintable(scene.errors));
            QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
            QVERIFY(!scene.object->property("saveError").toString().isEmpty());
            scene.object->setProperty("saveError", QString());
            auto *board = scene.object->property("workspaceBoard").value<QQuickItem *>();
            QVERIFY(board);
            auto js = scene.engine.newQObject(board);
            auto add = [&] { return js.property("addWidget").callWithInstance(js, {"Performance"}).toString(); };
            QVERIFY(!board->property("profileReady").toBool());
            auto *button = scene.object->findChild<QQuickItem *>("addWidgetButton");
            QVERIFY(button && !button->isEnabled());
            QVERIFY(add().isEmpty());
            QCOMPARE(board->property("widgetCount").toInt(), 0);
            QVERIFY(scene.call("flushForClose").toBool());
            QCOMPARE(bytes(path), QByteArray("{broken profile"));
            QVERIFY(backend.saveSetting("profile.current", "Recovered"));
            QTRY_VERIFY(board->property("profileReady").toBool());
            QVERIFY(button->isEnabled());
            QVERIFY(!add().isEmpty());
            QVERIFY(scene.call("flushForClose").toBool());
        }
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(reopened.currentProfileName(), QString("Recovered"));
        QCOMPARE(reopened.loadProfile("Recovered").value("widgets").toList().size(), 1);
        QCOMPARE(bytes(path), QByteArray("{broken profile"));
    }

    void loadButtonRetriesRepairedInitialProfile()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("profiles/default.yaml");
        QVERIFY(QDir().mkpath(dir.filePath("profiles")));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{broken profile");
        file.close();
        DesktopBackend backend(nullptr, dir.path());
        Scene board(backend);
        QVERIFY2(board.object, qPrintable(board.errors));
        QVERIFY(!board.object->property("profileReady").toBool());
        Scene profiles(backend, "widgets/ProfilesWidget.qml", {{"board", QVariant::fromValue(board.object.get())}});
        QVERIFY2(profiles.object, qPrintable(profiles.errors));
        auto *load = profiles.object->findChild<QQuickItem *>("loadProfileButton");
        QVERIFY(load);
        QTRY_VERIFY(load->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(load, "clicked"));
        QVERIFY(profiles.object->property("toastError").toBool());
        QVERIFY(!board.object->property("profileReady").toBool());
        QCOMPARE(bytes(path), QByteArray("{broken profile"));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(QJsonDocument::fromVariant(profile("default", "restored")).toJson()) > 0);
        file.close();
        QVERIFY(QMetaObject::invokeMethod(load, "clicked"));
        QTRY_VERIFY(board.object->property("profileReady").toBool());
        QTRY_COMPARE(board.object->property("widgetCount").toInt(), 1);
        QTRY_VERIFY(!load->isEnabled());
        QVERIFY(!profiles.object->property("toastError").toBool());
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

    void oversizedGlobalConfigurationStopsBeforeParsing()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath("global.yaml"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(DesktopArchive::maximumBytes + 1));
        file.close();
        DesktopSettingsStore store(nullptr, directory.path());
        QVERIFY(!store.configurationReadable());
        QVERIFY2(store.lastError().contains("MiB limit"), qPrintable(store.lastError()));
        QVERIFY(!store.save("profile.current", "replacement"));
        QCOMPARE(file.size(), DesktopArchive::maximumBytes + 1);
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
        QString error;
        QCOMPARE(DesktopLayoutYaml::read(path, error).toVariantMap()
                     .value("settings").toMap().value("ui.refresh").toInt(), 500);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void failedDashboardReplacementCannotCommitOnRetry()
    {
        QTemporaryDir dir;
        DesktopSettingsStore store(nullptr, dir.path());
        const auto path = store.profileFilePathForName("default");
        const auto good = profile("default", "original");
        QVERIFY(store.saveProfile("default", good));
        const auto original = bytes(path);
        QVERIFY(!original.isEmpty());
        // Force an atomic replacement error, then restore access before an
        // ordinary flush. A canceled refresh must never be queued as a retry.
        QVERIFY(QFile::rename(path, path + ".original"));
        QVERIFY(QDir().mkdir(path));
        auto rejected = profile("default", "rejected");
        rejected["settings"] = QVariantMap{{"ui.refresh", 8000}};
        const bool saved = store.saveProfile("default", rejected);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".original", path));
        QVERIFY(!saved);
        QVERIFY(store.flushPendingWrites());
        QCOMPARE(bytes(path), original);
        QCOMPARE(firstId(store.loadProfile("default")), "original");
        QCOMPARE(store.load("ui.refresh").toInt(), 1000);
        QVERIFY(store.saveProfile("default", profile("default", "replacement")));
        QCOMPARE(firstId(store.loadProfile("default")), "replacement");
    }

    void desktopWriteChecksWholeDocumentBeforeReplacingProfile()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto path = dir.filePath("profiles/default.yaml");
        QByteArray accepted;
        QVariantMap good;
        for (int depth : {27, 28, 29}) {
            QVariant data = QStringLiteral("example");
            for (int i = 0; i < depth; ++i) data = QVariantMap{{"level", data}};
            QVariantMap widget{{"kind","HaButton"},{"title","Demo"},{"idKey","probe"},
                               {"posX",8},{"posY",8},{"w",300},{"h",200},
                               {"settings",QVariantMap{{"action",QVariantMap{{"service","script.turn_on"},{"data",data}}}}}};
            const auto parsed = backend.parseWidgetYaml(backend.widgetYaml(widget));
            QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
            auto doc = profile("default");
            doc["widgets"] = QVariantList{parsed["widget"]};
            if (depth == 27) {
                QVERIFY(backend.saveProfile("default", doc));
                good = doc;
                accepted = bytes(path);
                QVERIFY(!accepted.isEmpty());
            } else {
                QVERIFY(!backend.saveProfile("default", doc));
                QVERIFY(backend.lastError().contains("nesting"));
                QCOMPARE(bytes(path), accepted);
                QCOMPARE(backend.loadProfile("default")["widgets"], good["widgets"]);
                QVERIFY(backend.flushPendingWrites());
            }
            QString error;
            const auto reopened = DesktopLayoutYaml::readLocalProfile(path, error);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QCOMPARE(reopened["widgets"].toArray().size(), 1);
        }
        QVERIFY(backend.saveProfile("default", good));
        QJsonArray many;
        for (int i = 0; i < 200000; ++i) many.append(0);
        const auto error = DesktopLayoutYaml::write(path, {{"values", many}});
        QVERIFY(error.contains("too many values"));
        QCOMPARE(bytes(path), accepted);
    }

    void desktopLayoutYamlRejectsShortReads() {
        QTemporaryDir dir;
        const auto path = dir.filePath("layout.yaml");
        const auto layout = DesktopLayoutYaml::profileDocument(QJsonObject::fromVariantMap(profile("Desk", "first")));
        QCOMPARE(DesktopLayoutYaml::write(path, layout), QString());
        // A read stopping before a second widget leaves a valid one-widget prefix.
        struct ShortFile : QFile {
            using QFile::QFile;
            qint64 size() const override { return QFile::size() + 100; }
        };
        QString error;
        ShortFile partial(path);
        QVERIFY(DesktopLayoutYaml::read(partial, error).isEmpty());
        QVERIFY(error.contains("read in full"));
        QCOMPARE(DesktopLayoutYaml::read(path, error), layout);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void desktopLayoutYamlMigratesAndPreservesTypes() {
        QTemporaryDir dir;
        auto legacy = profile("default", "linked");
        auto widgets = legacy["widgets"].toList();
        auto widget = widgets.first().toMap();
        const QVariantMap options{{"label", "001"}, {"name", "false"}, {"icon", "mdi:lightbulb"},
            {"counter", qint64(9007199254740993LL)},
            {"nested", QVariantList{true, 1.25, QVariant(), QString::fromUtf8("Café 👋")}}};
        widget["settings"] = options;
        legacy["widgets"] = QVariantList{widget};
        QDir root(dir.path());
        QVERIFY(root.mkpath("profiles"));
        const auto path = root.filePath("profiles/default.yaml");
        const auto oldBytes = QJsonDocument::fromVariant(legacy).toJson();
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(oldBytes), oldBytes.size());
        file.close();
        {
            DesktopBackend backend(nullptr, dir.path());
            QCOMPARE(QJsonArray::fromVariantList(backend.loadProfile("default")["widgets"].toList()),
                     QJsonArray::fromVariantList(legacy["widgets"].toList()));
            QCOMPARE(bytes(path), oldBytes);
            QVERIFY(backend.saveSetting("ui.refresh", 750));
            QVERIFY(backend.flushPendingWrites());
        }
        QString error;
        const auto grid = DesktopLayoutYaml::read(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(grid["layout_version"].toInt(), 1);
        const auto entry = grid["widgets"].toArray().first().toObject();
        QCOMPARE(entry["type"].toString(), "desktop");
        QCOMPARE(entry["subtype"].toString(), "Performance");
        QCOMPARE(entry["location"].toObject()["x"].toInt(), 40);
        auto expectedOptions = QJsonObject::fromVariantMap(options);
        expectedOptions["iconColor"] = "";
        expectedOptions["measuring"] = true;
        expectedOptions["visible"] = true;
        expectedOptions["caption"] = "";
        expectedOptions["templateHome"] = QJsonObject{{"installationId", QJsonValue::Null}, {"installationName", QJsonValue::Null}};
        QCOMPARE(entry["settings"].toObject(), expectedOptions);
        QVERIFY(!bytes(path).trimmed().startsWith('{'));
        DesktopBackend reopened(nullptr, dir.path());
        QCOMPARE(QJsonArray::fromVariantList(reopened.loadProfile("default")["widgets"].toList()),
                 QJsonArray::fromVariantList(legacy["widgets"].toList()));
        const auto plain = reopened.widgetYaml(widget);
        widget["state"] = QVariantMap{{"collapsed", false}, {"expandedHeight", 300}};
        QCOMPARE(QJsonObject::fromVariantMap(reopened.parseWidgetYaml(plain)["widget"].toMap()), QJsonObject::fromVariantMap(widget));
        for (const auto &bad : {plain + "\nname: duplicate\n", plain + "\n---\n{}", plain + "\nunknown: true"}) {
            QVERIFY(!reopened.parseWidgetYaml(bad)["error"].toString().isEmpty());
        }
        auto mistyped = plain;
        mistyped.replace("measuring: true", "measuring: 'false'");
        QVERIFY(reopened.parseWidgetYaml(mistyped)["error"].toString().contains("measuring"));
        auto duplicate = grid;
        duplicate["widgets"] = QJsonArray{entry, entry};
        QVERIFY(DesktopLayoutYaml::decodeProfile(duplicate, error).isEmpty());
        QVERIFY(error.contains("Duplicate"));
    }

    void lovelaceDashboardIdentifiesHomeEvenWithMatchingNames() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const QVariantList homes{QVariantMap{{"id","a"},{"displayName","Studio"},{"enabled",true}},
                                 QVariantMap{{"id","b"},{"displayName","Studio"},{"enabled",true}}};
        const QVariantMap doc{{"title","Shared dashboard"},{"views",QVariantList{QVariantMap{{"title","Desk"}}}}};
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width",560},{"height",360},
            {"board",QVariantMap{{"homes",homes},{"editing",false}}},{"installationId","a"},
            {"document",doc},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto *label = visualChild(scene.window.contentItem(), "lovelaceDashboardHome");
        QVERIFY(label && label->isVisible());
        const auto first = label->property("text").toString();
        QVERIFY(first.contains("Studio"));
        scene.object->setProperty("installationId", "b");
        const auto second = label->property("text").toString();
        QVERIFY(second.contains("Studio") && second != first);
        scene.object->setProperty("installationId", "");
        QVERIFY(!label->isVisible());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityDashboard() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QString yaml = QStringLiteral(
            "views:\n  - title: Main\n    type: custom:horizontal-layout\n    layout: {width: 300, max_cols: 3}\n    cards:\n"
            "      - type: custom:vertical-stack-in-card\n        cards:\n"
            "          - {type: custom:button-card, entity: switch.office, name: Office, styles: {card: [{color: red}]}}\n"
            "          - {type: custom:mushroom-light-card, entity: light.study}\n"
            "      - type: custom:tabbed-card\n        tabs:\n"
            "          - attributes: {label: Heat}\n            card: {type: custom:mini-graph-card, entities: [sensor.heat]}\n"
            "          - attributes: {label: Volume}\n            card: {type: custom:mini-media-player, entity: media_player.tv}\n"
            "      - type: custom:expander-card\n        title: Room\n        cards:\n"
            "          - {type: custom:blind-card, entities: [{entity: cover.room}]}\n"
            "      - type: custom:layout-card\n        layout_type: custom:horizontal-layout\n        cards:\n"
            "          - {type: custom:mushroom-template-card, primary: \"{{ states('sensor.one') }} %\"}\n"
            "          - {type: custom:advanced-camera-card, cameras: [{camera_entity: camera.one}]}\n");
        const auto input = qEnvironmentVariable("WHAT_TEST_DASHBOARD");
        if (!input.isEmpty()) {
            QFile file(input);
            QVERIFY(file.open(QIODevice::ReadOnly));
            yaml = QString::fromUtf8(file.readAll());
        }
        const auto parsed = backend.parseLovelaceYaml(yaml);
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        const auto doc = parsed["document"];
        const auto saved = backend.lovelaceYaml(QJsonObject::fromVariantMap(doc.toMap()));
        QVERIFY(!saved.isEmpty());
        QVERIFY(backend.parseLovelaceYaml(saved)["document"] == doc);
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width",1440},{"height",840},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"document",doc},{"live",false}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTest::qWait(150);
        QVERIFY(scene.object->property("supported").toBool());
        if (input.isEmpty()) {
            QTRY_VERIFY(child("lovelaceLeaf-switch.office"));
            QCOMPARE(child("lovelaceLeaf-switch.office")->property("kind").toString(), "button");
            QVERIFY(child("lovelaceLeaf-light.study"));
            QVERIFY(child("lovelaceLeaf-camera.one"));
            QVERIFY(child("lovelaceLeaf-sensor.heat"));
            QVERIFY(!child("lovelaceLeaf-media_player.tv"));
            auto *tab = child("communityTab-1");
            QVERIFY(tab);
            QVERIFY(QMetaObject::invokeMethod(tab, "clicked"));
            QTRY_VERIFY(child("lovelaceLeaf-media_player.tv"));
            QVERIFY(!child("lovelaceLeaf-sensor.heat"));
            auto *expander = child("communityExpander");
            QVERIFY(expander);
            QVERIFY(!child("lovelaceLeaf-cover.room"));
            QVERIFY(QMetaObject::invokeMethod(expander, "clicked"));
            QTRY_VERIFY(child("lovelaceLeaf-cover.room"));
        }
        for (int i = 0; i < doc.toMap()["views"].toList().size(); ++i) {
            scene.object->setProperty("viewIndex", i);
            const auto view = doc.toMap()["views"].toList().at(i).toMap();
            const bool sections = !view.value("sections").toList().isEmpty();
            const auto rows = view.value(sections ? "sections" : "cards").toList().size();
            auto *group = child("lovelaceViewContent");
            QVERIFY(group);
            QTRY_VERIFY(scene.object->property("supported").toBool());
            if (view.value("type") == "custom:horizontal-layout")
                QTRY_COMPARE(group->property("mode").toString(), "horizontal-layout");
            if (sections) QTRY_COMPARE(group->property("mode").toString(), "sections");
            QTRY_COMPARE(scene.engine.newQObject(group).property("entries").property("length").toInt(), rows);
            if (rows) QTRY_VERIFY(group->property("implicitHeight").toDouble() > 1.);
            QTest::qWait(100);
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityDeviceLookup() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QString device(32,'b');
        const QVariantMap card{{"type","custom:volcano-hybrid-card"},{"device",device}};
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true},{"reviewRequired",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(child("communityEntities"));
        QCOMPARE(requests.size(),0);
        scene.object->setProperty("reviewRequired",false);
        QTRY_COMPARE(requests.size(),1);
        auto read = [&] { return requests.last()[2].toJsonObject(); };
        QCOMPARE(read()["device_id"].toString(),device);
        QCOMPARE(read()["op"].toString(),"search");
        const QVariantList rows{QVariantMap{{"entity_id","sensor.temperature"}}};
        auto deliver = [&](const QString &filter) {
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",read()["id"].toString()},
                {"ok",true},{"device_filter",filter},{"rows",rows},{"total",1}});
        };
        deliver(""); // An older integration ignored the requested filter.
        auto *list = child("communityEntities");
        QVERIFY(!list->property("error").toString().isEmpty());
        QVERIFY(!child("lovelaceLeaf-sensor.temperature"));
        auto *retry = child("communityEntitiesMore");
        QVERIFY(retry && QMetaObject::invokeMethod(retry,"clicked"));
        QTRY_COMPARE(requests.size(),2);
        deliver(device);
        QTRY_VERIFY(child("lovelaceLeaf-sensor.temperature"));
        QTRY_COMPARE(home.watches_.size(),1);
        scene.object->setProperty("live",false);
        QTRY_VERIFY(home.watches_.isEmpty());
        scene.object->setProperty("card",QVariantMap{{"type","custom:auto-entities"},
            {"card",QVariantMap{{"type","entities"}}},
            {"filter",QVariantMap{{"include",QVariantList{QVariantMap{{"domain","light"}}}}}}});
        scene.object->setProperty("live",true);
        auto lastSearch = [&]() -> QJsonObject {
            for (const auto &args : std::as_const(requests))
                if (args[2].toJsonObject()["domain"] == "light") return args[2].toJsonObject();
            return {};
        };
        QTRY_VERIFY(!lastSearch().isEmpty());
        const auto search = lastSearch()["id"].toString();
        scene.object->setProperty("live",false);
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",search},{"ok",true},
            {"rows",QVariantList{QVariantMap{{"entity_id","light.desk"}}}},{"total",1}});
        QVERIFY(!child("lovelaceLeaf-light.desk"));
        QVERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityLiveCaptions() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        home.receiveMessage("home","route",{{"type","desktop_ready"},{"widget_templates",true}});
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QString primary = "{{ states('sensor.air') }} %";
        const QString secondary = "{{ states('sensor.summary') }}";
        const auto card = QVariantMap{{"type","custom:mushroom-template-card"},
            {"primary",primary},{"secondary",secondary},{"icon","[[[ return window.location ]]]"}};
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true},{"reviewRequired",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(child("lovelaceLeaf-sensor.air"));
        QTRY_COMPARE(requests.size(),1);
        auto bindings = [&] { return requests.last()[2].toJsonObject()["bindings"].toArray(); };
        QCOMPARE(bindings().size(),1);
        QVERIFY(!bindings().first().toObject().contains("template"));
        scene.object->setProperty("reviewRequired",false);
        QTRY_COMPARE(bindings().size(),3);
        const auto id = requests.last()[2].toJsonObject()["id"].toString();
        auto label = [&](const QString &expression, const QString &value) {
            return QVariantMap{{"template_id",home.bindingKey({{"template",expression}})},
                {"state",value},{"available",true}};
        };
        const QVariantMap reading{{"entity_id","sensor.air"},{"domain","sensor"},{"state","47"},{"available",true}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",id},{"ok",true},
            {"rows",QVariantList{reading,label(primary,"47 %"),label(secondary,"Comfortable")}}});
        auto *leaf = child("lovelaceLeaf-sensor.air");
        QVERIFY(leaf);
        QTRY_COMPARE(leaf->property("title").toString(),"47 %");
        QCOMPARE(leaf->property("stateText").toString(),"Comfortable");
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",id},
            {"rows",QVariantList{label(primary,"51 %")}}});
        QTRY_COMPARE(leaf->property("title").toString(),"51 %");
        // An available empty template intentionally hides the caption.
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",id},
            {"rows",QVariantList{label(primary,""),label(secondary,"")}}});
        QTRY_COMPARE(leaf->property("title").toString(),QString());
        QCOMPARE(leaf->property("stateText").toString(),QString());
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",id},
            {"rows",QVariantList{label(primary,"51 %")}}});
        QTRY_COMPARE(leaf->property("title").toString(),"51 %");
        scene.object->setProperty("live",false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QTRY_VERIFY(leaf->property("title").toString() != "51 %");
        scene.object->setProperty("card",QVariantMap{{"type","entity"},{"entity","sensor.air"},
            {"_whatTemplates",QVariantList{QVariant(),42,QVariantMap{{"source",primary}}}}});
        scene.object->setProperty("live",true);
        QTRY_COMPARE(home.watches_.size(),1);
        const auto numeric = QStringLiteral("{% if is_number(states('sensor.air')) %}OK{% else %}unknown{% endif %}");
        const auto expected = QStringLiteral("{% if what_is_number('sensor.air') %}OK{% else %}unknown{% endif %}");
        scene.object->setProperty("card",QVariantMap{{"type","custom:mushroom-template-card"},{"primary",numeric}});
        QTRY_COMPARE(home.watches_.size(),2);
        auto hasTemplate = [&] {
            for (const auto &binding : bindings())
                if (binding.toObject()["template"] == expected) return true;
            return false;
        };
        QTRY_VERIFY(hasTemplate());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceTemplateLookupDoesNotChooseToggleTarget() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr,dir.path());
        QVariantMap card{{"type","custom:mushroom-template-card"},
            {"primary","{{ states('switch.bench') }}"},
            {"tap_action",QVariantMap{{"action","toggle"},{"confirmation",true}}}};
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        for (const auto &source : {QString(),QString("malformed"),QString("switch.bench")}) {
            if (!source.isEmpty()) {
                card["entity"] = source;
                QVERIFY(scene.object->setProperty("card",card));
            }
            QTRY_VERIFY(child("lovelaceLeaf-switch.bench"));
            auto leaf = scene.engine.newQObject(child("lovelaceLeaf-switch.bench"));
            QVERIFY(!leaf.property("gesture").callWithInstance(leaf,{"tap_action"}).isError());
            if (source == "switch.bench") {
                QTRY_VERIFY(child("lovelaceConfirmGesture"));
            } else {
                QVERIFY(!leaf.property("message").toString().isEmpty());
                QVERIFY(!child("lovelaceConfirmGesture"));
            }
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityReadingsWithoutScripts() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QJsonObject fields{
            {"memory","[[[ return states['sensor.ram']?.state; ]]]"},
            {"other","[[[ get('sensor.temp'); states['sensor.ram']; get('switch.not_a_reading'); throw 'never'; ]]]"},
            {"plain","get('sensor.ignored')"}};
        QCOMPARE(backend.lovelaceButtonReadings(fields),QStringList({"sensor.ram","sensor.temp"}));
        const QVariantMap card{{"type","custom:button-card"},{"custom_fields",fields.toVariantMap()},
            {"show_icon",false},{"show_name",false},{"show_state",false}};
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",430},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true},{"reviewRequired",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(child("communityReading-sensor.ram"));
        auto *metric = child("communityReading-sensor.ram");
        QVERIFY(requests.isEmpty());
        scene.object->setProperty("reviewRequired",false);
        QTRY_COMPARE(requests.size(),1);
        const auto msg = requests.first()[2].toJsonObject();
        QCOMPARE(msg["bindings"].toArray().size(),2);
        const QVariantMap row{{"entity_id","sensor.ram"},{"domain","sensor"},{"state","62"},{"unit","%"},{"available",true}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",msg["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        QTRY_COMPARE(metric->property("value").toString(),"62 %");
        QVERIFY(metric->property("percent").toBool());
        auto vram = row;
        vram["state"] = "13.60734331745644";
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",msg["id"].toString()},
            {"ok",true},{"rows",QVariantList{vram}}});
        QTRY_COMPARE(metric->property("value").toString(), QLocale().toString(13.61, 'f', 2) + " %");
        QCOMPARE(metric->property("sample").toMap()["state"].toString(), vram["state"].toString());
        QTRY_VERIFY(metric->width() > 120);
        const auto twoColumns = metric->width();
        scene.object->setProperty("width",340);
        QTRY_VERIFY(metric->width() > twoColumns);
        scene.object->setProperty("live",false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityDisplayLayout() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QVariantMap card{{"type","custom:what-display-layout-card"},{"entity","sensor.arrangement"}};
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",420},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const char *name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_COMPARE(requests.size(),1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        auto display = [](int number,int x,int y,int w,int h) {
            return QVariantMap{{"number",number},{"primary",number == 2},{"x",x},{"y",y},{"width",w},{"height",h}};
        };
        const QVariantList layout{display(1,-1080,-120,1080,1920),display(2,0,0,1920,1080),
                                  display(3,0,0,1920,1080),display(4,0,0,-100,900)};
        QVariantMap row{{"entity_id","sensor.arrangement"},{"domain","sensor"},{"state","3"},{"available",true},
                        {"display_layout",layout}};
        auto publish = [&](const QString &type) {
            home.receiveMessage("home","route",{{"type",type},{"id",id},{"ok",true},{"rows",QVariantList{row}}});
        };
        publish("desktop_result");
        auto *leaf = child("lovelaceLeaf-sensor.arrangement");
        QVERIFY(leaf);
        QVERIFY(leaf->property("card").value<QJSValue>().property("_whatDisplays").toBool() ||
                leaf->property("card").toMap()["_whatDisplays"].toBool());
        QTRY_VERIFY(child("lovelaceDisplayPreview"));
        QTRY_VERIFY(child("displayPanel-1") && child("displayPanel-2-3"));
        auto *left = child("displayPanel-1");
        auto *right = child("displayPanel-2-3");
        QTRY_VERIFY(left->width() > 10 && left->height() > left->width());
        QVERIFY(left->x() + left->width() <= right->x() && left->y() < right->y());
        QVERIFY(!child("displayPanel-4"));
        QVERIFY(child("displayDiagramCaption")->property("text").toString().contains("1920"));
        row.remove("display_layout");
        row["available"] = false;
        publish("desktop_states");
        QTRY_VERIFY(!child("lovelaceDisplayPreview"));
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityChipSizeAndCaptions() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto data = backend.parseLovelaceYaml(QStringLiteral(
            "type: custom:mushroom-chips-card\nchip_size: small\nchips:\n"
            "  - {type: entity, entity: sensor.first, name: First, show_state: false}\n"
            "  - type: conditional\n    conditions: []\n"
            "    chip: {type: entity, entity: sensor.second, name: Second, content_info: state}\n"));
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 400}, {"card", data["document"]},
            {"board", QVariantMap{}}, {"installationId", ""}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *first = visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.first");
        auto *second = visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.second");
        QVERIFY(first && second);
        QCOMPARE(first->property("title").toString(), "First");
        QVERIFY(first->property("stateText").toString().isEmpty());
        QVERIFY(second->property("title").toString().isEmpty());
        QVERIFY(!second->property("stateText").toString().isEmpty());
        for (auto *leaf : {first, second}) {
            auto *icon = visualChild(leaf, "lovelaceIcon");
            QVERIFY(icon);
            QCOMPARE(icon->implicitWidth(), 22.);
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityStateStyle() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml(QStringLiteral(
            "type: custom:button-card\nentity: climate.study\nshow_state: true\n"
            "styles:\n  card:\n    - border-radius: 17px\n    - background-color: '#163945'\n    - height: 58px\n"
            "  grid:\n    - grid-template-areas: '\"i n s\"'\n  icon:\n    - width: 16px\n"
            "state:\n  - {value: heat, color: '#ff4400', icon: 'mdi:fire', name: Heating}\n"
            "  - {operator: default, name: Standby}\n"
            "state_display: '[[[ return Math.round(Number(entity.attributes?.current_humidity)) + \"%\" ]]]'\n"));
        QVERIFY2(data["error"].toString().isEmpty(),qPrintable(data["error"].toString()));
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",data["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        auto *leaf = visualChild(scene.window.contentItem(),"lovelaceLeaf-climate.study");
        QVERIFY(leaf);
        auto send = [&](const QString &type,const QString &state) {
            const QVariantMap row{{"entity_id","climate.study"},{"domain","climate"},{"state",state},{"available",true},
                {"attributes",QVariantMap{{"current_humidity",42.8}}}};
            home.receiveMessage("home","route",{{"type",type},{"id",id},{"ok",true},{"rows",QVariantList{row}}});
        };
        send("desktop_result","heat");
        QTRY_COMPARE(leaf->property("title").toString(),"Heating");
        QCOMPARE(leaf->property("accent").value<QColor>(),QColor("#ff4400"));
        QCOMPARE(leaf->property("iconName").toString(),"mdi:fire");
        QCOMPARE(leaf->property("radius").toDouble(),17.);
        QCOMPARE(leaf->property("stateText").toString(),"43%");
        QTRY_VERIFY(leaf->property("trailingState").toBool());
        QVERIFY(!leaf->property("vertical").toBool());
        QTRY_COMPARE(leaf->implicitHeight(), 58.);
        auto *title = visualChild(leaf,"lovelaceName");
        auto *state = visualChild(leaf,"lovelaceState");
        auto *icon = visualChild(leaf,"lovelaceIcon");
        QVERIFY(title && state && icon);
        QTRY_COMPARE(icon->width(), 16.);
        QTRY_VERIFY(title->width() > 1 && state->width() > 1 && state->x() >= title->x() + title->width());
        scene.object->setProperty("width",126);
        QTRY_VERIFY(!leaf->property("trailingState").toBool());
        QTRY_VERIFY(state->y() >= title->y() + title->height());
        send("desktop_states","off");
        QTRY_COMPARE(leaf->property("title").toString(),"Standby");
        QCOMPARE(requests.size(),1);
        const auto oversized = QString("type: custom:tabbed-card\ntabs:\n") +
            QString("  - card: {type: custom:button-card, entity: light.one}\n").repeated(513);
        QVERIFY(backend.parseLovelaceYaml(oversized)["error"].toString().contains("Lovelace cards"));
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityViewTemplates() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr,dir.path());
        const auto data = backend.parseLovelaceYaml(QStringLiteral(
            "decluttering_templates:\n  lamp:\n    default: [{kind: light}, {name: Table}]\n"
            "    card: {type: custom:mushroom-light-card, entity: '[[kind]].[[object]]', name: '[[name]] lamp'}\n"
            "streamline_templates:\n  reading:\n    card: {type: entity, entity: '[[id]]', show_icon: '[[icon]]'}\n"
            "  loop:\n    card: {type: custom:streamline-card, template: loop}\n"
            "views:\n  - title: Room\n    cards:\n"
            "      - type: custom:decluttering-card\n        template: lamp\n        variables: [{object: desk}, {name: Desk}]\n"
            "      - type: custom:streamline-card\n        template: reading\n        variables: {id: sensor.test, icon: false}\n"
            "      - {type: custom:streamline-card, template: reading}\n"
            "      - {type: custom:streamline-card, template: loop}\n"
            "      - {type: custom:digital-clock, timeFormat: {hour12: true, second: '2-digit'}}\n"
            "      - {type: custom:banner-card, heading: ['mdi:home', House], entities: [sensor.one]}\n"));
        QVERIFY2(data["error"].toString().isEmpty(),qPrintable(data["error"].toString()));
        const auto original = QJsonObject::fromVariantMap(data["document"].toMap());
        const auto yaml = backend.lovelaceYaml(original);
        const auto cards = backend.lovelaceViews(original).at(0).toObject()["cards"].toArray();
        QCOMPARE(cards.size(),6);
        const auto resolved = [&](int index) {
            return cards.at(index).toObject()["cards"].toArray().at(0).toObject();
        };
        QCOMPARE(resolved(0)["entity"].toString(),"light.desk");
        QCOMPARE(resolved(0)["name"].toString(),"Desk lamp");
        QCOMPARE(resolved(1)["show_icon"],QJsonValue(false));
        QCOMPARE(cards[2].toObject()["type"].toString(),"custom:streamline-card");
        QCOMPARE(resolved(3)["type"].toString(),"custom:streamline-card");
        Scene scene(backend,"lovelace/LovelaceDashboard.qml",{{"width",1000},{"height",770},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"document",data["document"]},{"live",false}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(child("lovelaceLeaf-light.desk"));
        QVERIFY(child("lovelaceLeaf-sensor.test"));
        QVERIFY(child("lovelaceLeaf-sensor.one"));
        QVERIFY(child("communityClock"));
        QCOMPARE(yaml,backend.lovelaceYaml(original));
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityStateSwitch() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto cfg = backend.parseLovelaceYaml(
            "type: custom:state-switch\nentity: sensor.mode\ndefault: idle\nstates:\n"
            "  work: {type: heading, heading: Working}\n  idle: {type: heading, heading: Ready}\n");
        QVERIFY2(cfg["error"].toString().isEmpty(),qPrintable(cfg["error"].toString()));
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",340},{"installationId","home"},
            {"board",QVariantMap{{"editing",false}}},{"card",cfg["document"]},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        auto deliver = [&](const QString &type, const QString &state, bool available = true) {
            QVariantMap row{{"domain","sensor"},{"entity_id","sensor.mode"},{"state",state},{"available",available}};
            home.receiveMessage("home","route",{{"type",type},{"id",id},{"ok",true},{"rows",QVariantList{row}}});
        };
        auto title = [&]() -> QString {
            auto *item = visualChild(scene.window.contentItem(),"lovelaceLeaf-");
            return item ? item->property("title").toString() : QString();
        };
        deliver("desktop_result","work");
        QTRY_COMPARE(title(),"Working");
        deliver("desktop_states","other");
        QTRY_COMPARE(title(),"Ready");
        deliver("desktop_states","other",false);
        QTRY_VERIFY(title().isEmpty());
        scene.object->setProperty("reviewRequired",true);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceNestedCardOptionsStayTyped() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        const auto find = [&](const QString &name) { return visualChild(window->contentItem(), name); };
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(editor && find("lovelaceButton"));
        QVERIFY(QMetaObject::invokeMethod(find("lovelaceButton"), "clicked"));
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *text = find("lovelaceYaml");
        QVERIFY(text);
        text->setProperty("text", "type: custom:mini-graph-card\nname: CPU\nentities:\n"
            "  - {entity: sensor.temp, name: Core}\n"
            "  - {entity: sensor.usage, decimals: 2, show_fill: false}\n"
            "future_option: ['001', null, false]\n");
        auto dialog = scene.engine.newQObject(editor);
        dialog.property("showForm").callWithInstance(dialog);
        QTRY_VERIFY(find("lovelaceOptions"));
        auto panel = scene.engine.newQObject(find("lovelaceOptions"));
        const auto call = [&](const QString &method, const QJSValueList &args = {}) {
            return panel.property(method).callWithInstance(panel, args);
        };
        QVERIFY(panel.property("hints").hasProperty("lower_bound_secondary"));
        call("select", {"entities"});
        call("enter");
        QVERIFY(panel.property("array").toBool());
        call("select", {"1"});
        call("enter");
        QVERIFY(panel.property("hints").hasProperty("y_axis"));
        call("select", {"decimals"});
        auto *number = find("lovelaceOptionNumber");
        QVERIFY(number && number->isVisible());
        number->setProperty("text", "bad");
        QVERIFY(QMetaObject::invokeMethod(number, "textEdited"));
        QVERIFY(!dialog.property("showYaml").callWithInstance(dialog).toBool());
        number->setProperty("text", "9007199254740992");
        QVERIFY(QMetaObject::invokeMethod(number, "textEdited"));
        QVERIFY(!call("commit").toBool());
        number->setProperty("text", "1");
        QVERIFY(QMetaObject::invokeMethod(number, "textEdited"));
        QVERIFY(call("commit").toBool());
        QVERIFY(!call("write", {"__proto__", "bad", false}).toBool());
        QVERIFY(!call("write", {"<<", "bad", false}).toBool());
        QVERIFY(!call("write", {QString(1025, 'a'), "bad", false}).toBool());
        call("select", {""});
        QVERIFY(find("lovelaceCustomKey"));
        find("lovelaceCustomKey")->setProperty("text", "y_axis");
        call("add");
        QCOMPARE(panel.property("key").toString(), "y_axis");
        panel.setProperty("draft", "secondary");
        call("back");
        call("move", {-1});
        QVERIFY(dialog.property("showYaml").callWithInstance(dialog).toBool());
        const auto doc = backend.parseLovelaceYaml(text->property("text").toString())["document"].toMap();
        const auto entities = doc["entities"].toList();
        QCOMPARE(entities.size(), 2);
        const auto first = entities[0].toMap();
        QCOMPARE(first["entity"].toString(), "sensor.usage");
        QCOMPARE(first["y_axis"].toString(), "secondary");
        QVERIFY(first["decimals"].typeId() != QMetaType::QString);
        QCOMPARE(first["decimals"].toInt(), 1);
        QCOMPARE(first["show_fill"].typeId(), QMetaType::Bool);
        QVERIFY(!first["show_fill"].toBool());
        QCOMPARE(doc["future_option"].toList().value(0).toString(), "001");
        QVERIFY(doc["future_option"].toList().value(1).isNull());
        dialog.property("close").callWithInstance(dialog);
        QTRY_VERIFY(!editor->property("visible").toBool());
        QCOMPARE(find("widgetBoard")->property("widgetCount").toInt(), 0);
        // A visual edit can push an otherwise small card over the worker
        // threshold. Closing discards the pending Save. One click saves it.
        for (bool cancel : {true, false}) {
            QVERIFY(QMetaObject::invokeMethod(find("lovelaceButton"), "clicked"));
            QTRY_VERIFY(editor->property("opened").toBool());
            text->setProperty("text", "type: tile\nentity: sensor.temp\nfuture_option: short\n");
            dialog.property("showForm").callWithInstance(dialog);
            QTRY_VERIFY(find("lovelaceOptions"));
            panel = scene.engine.newQObject(find("lovelaceOptions"));
            call("select", {"future_option"});
            panel.setProperty("draft", QString(12000, cancel ? 'x' : 'y'));
            QVERIFY(dialog.property("apply").callWithInstance(dialog, {false}).toBool());
            QCOMPARE(editor->property("afterValidation").toString(), "save");
            if (cancel) dialog.property("close").callWithInstance(dialog);
            QTRY_VERIFY(!editor->property("visible").toBool());
            QCOMPARE(find("widgetBoard")->property("widgetCount").toInt(), cancel ? 0 : 1);
            QVERIFY(editor->property("afterValidation").toString().isEmpty());
        }
        auto board = scene.engine.newQObject(find("widgetBoard"));
        QVERIFY(board.property("flushAutoSave").callWithInstance(board).toBool());
        const auto widget = backend.loadProfile("default")["widgets"].toList().value(0).toMap();
        const auto yaml = widget["settings"].toMap()["lovelaceYaml"].toString();
        QCOMPARE(backend.parseLovelaceYaml(yaml)["document"].toMap()["future_option"].toString(), QString(12000, 'y'));
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void directDashboardImportThroughEditor() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","lab"},{"name","Lab"},{"enabled",true}}},"lab");
        home.setRoute("lab", "local");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        Scene scene(backend,"Main.qml",{{"visibility",QWindow::Windowed},{"width",1280},{"height",800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        const auto child = [&](const QString &name) { return visualChild(window->contentItem(),name); };
        auto *board = child("widgetBoard");
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(board && editor);
        auto b = scene.engine.newQObject(board);
        const auto open = [&](const QString &mode) {
            b.property("openLovelace").callWithInstance(b, {mode, "", scene.engine.newArray()});
        };
        const auto click = [&](const QString &name) {
            if (!QTest::qWaitFor([&] {
                auto *button = child(name);
                return button && button->isVisible() && button->isEnabled();
            }, 2000)) return false;
            return QMetaObject::invokeMethod(child(name),"clicked");
        };
        const auto lastRequest = [&]() {
            return requests.isEmpty() ? QJsonObject{} : requests.last().value(2).toJsonObject();
        };
        const auto reply = [&](const QVariantMap &data) {
            home.receiveMessage("lab","local",{{"type","desktop_result"},{"id",lastRequest()["id"].toString()},
                                               {"ok",true},{"data",data}});
        };
        const QVariantMap listing{{"dashboards",QVariantList{
            QVariantMap{{"url_path","test-tablet"},{"title","Tablet"}},
            QVariantMap{{"url_path",""},{"title","Overview"}}}}};
        const auto config = [](const QString &label, bool reverse = false) {
            const auto view = [](const QString &name, const QString &path) {
                return QVariantMap{{"title",name},{"path",path},{"cards",QVariantList{
                    QVariantMap{{"type","markdown"},{"content",name + " reading"}}}}};
            };
            QVariantList views{view(label, "main"),view("Kitchen","kitchen")};
            if (reverse) views.swapItemsAt(0, 1);
            return QVariantMap{{"views",views}};
        };
        const auto capture = [&](const QString &name) {
            const auto path = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            if (!path.isEmpty()) window->grabWindow().save(path + "/" + name + ".png");
        };
        open("remote");
        QTRY_VERIFY(editor->property("opened").toBool());
        QTRY_VERIFY(child("dashboardPicker"));
        QVERIFY(!child("dashboardPicker")->property("unavailable").toString().isEmpty());
        QVERIFY(requests.isEmpty());
        home.receiveMessage("lab","local",{{"type","desktop_ready"},{"dashboard_import",true}});
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_list");
        reply(listing);
        QVERIFY(click("dashboardRow0"));
        QCOMPARE(lastRequest()["op"].toString(),"dashboard_get");
        QCOMPARE(lastRequest()["url_path"].toString(),"test-tablet");
        reply(config("Main"));
        QTRY_VERIFY(child("dashboardChoice1") && child("dashboardChoice1")->width() > 0);
        auto *choice = child("dashboardChoice1");
        auto *selected = QAccessible::queryAccessibleInterface(child("dashboardRow0"));
        auto *check = QAccessible::queryAccessibleInterface(choice);
        QVERIFY(selected && check);
        QVERIFY2(check->text(QAccessible::Name).contains("Kitchen"), "Read out the tab name");
        const bool boardAnnounced = selected->state().selected;
        const bool announced = check->state().checkable && check->state().checked;
        choice->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(choice->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(!choice->property("highlighted").toBool());
        QVERIFY(!check->state().checked);
        QVERIFY2(boardAnnounced, "Expose the currently selected dashboard to screen readers");
        QVERIFY2(announced, "Expose a selected dashboard tab as checked");
        capture("import");
        // Clicking the indicator and the text should each toggle exactly
        // once and leave the model, screen reader and preview in sync.
        const auto clickChoice = [&](double x) {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              choice->mapToScene(QPointF(x, choice->height()/2)).toPoint());
        };
        clickChoice(22);
        QTRY_VERIFY(choice->property("highlighted").toBool());
        QVERIFY(check->state().checked);
        clickChoice(choice->width()/2);
        QTRY_VERIFY(!choice->property("highlighted").toBool());
        QVERIFY(!check->state().checked);
        QVERIFY(click("dashboardReview"));
        QTRY_VERIFY_WITH_TIMEOUT(editor->property("newProfile").toBool(),5000);
        QCOMPARE(requests.size(), 2);
        QCOMPARE(child("lovelaceProfileName")->property("text").toString(),"Tablet");
        QCOMPARE(child("lovelaceDashboardPath")->property("text").toString(),"test-tablet");
        const auto first = child("lovelaceYaml")->property("text").toString();
        QVERIFY(first.contains("Main reading") && !first.contains("Kitchen"));
        QVERIFY(!backend.listProfiles().contains("Tablet"));
        capture("review");
        QVERIFY(click("lovelaceApply"));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QTRY_VERIFY(!editor->property("visible").toBool());
        const auto settings = [&](const QString &name) {
            return backend.loadProfile(name)["widgets"].toList().value(0).toMap()["settings"].toMap();
        };
        QCOMPARE(settings("Tablet")["dashboardSource"].toMap()["urlPath"].toString(),"test-tablet");
        QVERIFY(backend.saveSetting("profile.current","default"));
        QTRY_VERIFY(!board->property("isDashboard").toBool());
        QVERIFY(backend.saveSetting("profile.current","Tablet"));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QTRY_VERIFY(child("lovelaceViewContent"));
        const auto marker = b.property("addWidget").callWithInstance(b, {"HomeMarker"}).toString();
        QVERIFY(!marker.isEmpty());
        open("dashboard");
        QTRY_VERIFY(editor->property("opened").toBool());
        QVERIFY(click("lovelaceFromHome"));
        QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_list");
        reply(listing);
        QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_get");
        reply(config("Updated",true));
        QVERIFY(click("dashboardReview"));
        QTRY_VERIFY(!editor->property("browsing").toBool());
        const auto updated = child("lovelaceYaml")->property("text").toString();
        QVERIFY(updated.contains("Updated reading") && !updated.contains("Kitchen"));
        QCOMPARE(settings("Tablet")["lovelaceYaml"].toString(),first);
        QVERIFY(click("lovelaceApply"));
        QTRY_VERIFY(!editor->property("visible").toBool());
        QCOMPARE(settings("Tablet")["lovelaceYaml"].toString(),updated);
        QCOMPARE(settings("Tablet backup")["lovelaceYaml"].toString(),first);
        for (const auto &name : {"Tablet", "Tablet backup"}) {
            const auto widgets = backend.loadProfile(name)["widgets"].toList();
            QCOMPARE(widgets.size(), 2);
            QCOMPARE(widgets.last().toMap()["idKey"].toString(), marker);
        }
        open("dashboard");
        QTRY_VERIFY(editor->property("opened").toBool());
        QVERIFY(click("lovelaceFromHome"));
        QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_list");
        reply(listing);
        QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_get");
        auto missing = config("Missing");
        missing["views"] = QVariantList{missing["views"].toList().last()};
        reply(missing);
        QTRY_VERIFY(!child("dashboardPicker")->property("note").toString().isEmpty());
        QVERIFY(!child("dashboardReview")->isEnabled());
        QVERIFY(click("dashboardBack"));
        QCOMPARE(child("lovelaceYaml")->property("text").toString(),updated);
        QVERIFY(QMetaObject::invokeMethod(editor,"close"));
        QTRY_VERIFY(!editor->property("visible").toBool());
        QVERIFY(!backend.listProfiles().contains("Tablet backup 2"));
        QVERIFY(backend.saveSetting("profile.current","default"));
        QTRY_VERIFY(!board->property("isDashboard").toBool());
        open("remote");
        QTRY_VERIFY(editor->property("opened").toBool());
        QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_list");
        reply(listing);
        QVERIFY(click("dashboardRow1"));
        QCOMPARE(lastRequest()["url_path"].toString(),"");
        reply(config("Overview"));
        QVERIFY(click("dashboardMode"));
        QVERIFY(click("dashboardChoice0"));
        QVERIFY(click("dashboardReview"));
        QTRY_VERIFY(!editor->property("browsing").toBool());
        QVERIFY(!editor->property("newProfile").toBool());
        QVERIFY(child("lovelaceYaml")->property("text").toString().contains("Overview reading"));
        // Change selection must return to this card, even if HA reordered
        // the tabs while the preview was open.
        QVERIFY(click("lovelaceFromHome"));
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_list");
        reply(listing);
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_get");
        QCOMPARE(lastRequest()["url_path"].toString(), "");
        reply(config("Overview", true));
        auto *picker = child("dashboardPicker");
        QVERIFY(picker);
        QVERIFY(picker->property("single").toBool());
        QCOMPARE(picker->property("tabIndex").toInt(), 1);
        QCOMPARE(picker->property("cardIndex").toInt(), 0);
        QVERIFY(click("dashboardReview"));
        QTRY_VERIFY(!editor->property("browsing").toBool());
        QVERIFY(!editor->property("newProfile").toBool());
        QVERIFY(child("lovelaceYaml")->property("text").toString().contains("Overview reading"));
        // A removed tab must not select the first remaining tab. If the tab
        // returns with a new card in that slot, require an explicit choice.
        QVERIFY(click("lovelaceFromHome"));
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_list");
        reply(listing);
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_get");
        reply(missing);
        picker = child("dashboardPicker");
        QVERIFY(picker && picker->property("single").toBool());
        QCOMPARE(picker->property("tabIndex").toInt(), -1);
        QCOMPARE(picker->property("cardIndex").toInt(), -1);
        QVERIFY(!child("dashboardReview")->isEnabled());
        QVERIFY(click("dashboardRow1"));
        QTRY_COMPARE(lastRequest()["op"].toString(), "dashboard_get");
        reply(config("Revised", true));
        QVERIFY(picker->property("single").toBool());
        QCOMPARE(picker->property("tabIndex").toInt(), 1);
        QCOMPARE(picker->property("cardIndex").toInt(), -1);
        QVERIFY(!child("dashboardReview")->isEnabled());
        QVERIFY(click("dashboardChoice0"));
        QVERIFY(click("dashboardReview"));
        QTRY_VERIFY(!editor->property("browsing").toBool());
        QVERIFY(!editor->property("newProfile").toBool());
        QVERIFY(child("lovelaceYaml")->property("text").toString().contains("Revised reading"));
        QVERIFY(click("lovelaceApply"));
        QTRY_VERIFY(!editor->property("visible").toBool());
        QVERIFY(b.property("flushAutoSave").callWithInstance(b).toBool());
        QVERIFY(backend.flushPendingWrites());
        QVERIFY(settings("default")["lovelaceYaml"].toString().contains("Revised reading"));
        // Optional local dashboard fixture. Compare structure after the same
        // QVariant -> editor -> YAML round trip as a paired response.
        const auto input = qEnvironmentVariable("WHAT_TEST_DASHBOARD");
        if (!input.isEmpty()) {
            const auto doc = backend.parseLovelaceYaml(QString::fromUtf8(bytes(input)))["document"].toMap();
            QVERIFY(!doc["views"].toList().isEmpty());
            open("remote");
            QTRY_VERIFY(editor->property("opened").toBool());
            QTRY_COMPARE(lastRequest()["op"].toString(),"dashboard_list");
            reply(listing);
            QVERIFY(click("dashboardRow0"));
            reply(doc);
            QVERIFY(click("dashboardReview"));
            QTRY_VERIFY_WITH_TIMEOUT(editor->property("newProfile").toBool(),10000);
            const auto copy = backend.parseLovelaceYaml(child("lovelaceYaml")->property("text").toString());
            QVERIFY(QJsonObject::fromVariantMap(copy["document"].toMap()) == QJsonObject::fromVariantMap(doc));
            QVERIFY(QMetaObject::invokeMethod(editor,"close"));
            QTRY_VERIFY(!editor->property("visible").toBool());
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCommunityImportThroughEditor() {
        QTemporaryDir dir;
        const auto input = qEnvironmentVariable("WHAT_TEST_DASHBOARD");
        QString yaml = "views:\n  - type: custom:horizontal-layout\n    cards:\n"
                       "      - type: custom:button-card\n        entity: switch.office\n";
        if (input.isEmpty()) yaml.prepend("#" + QString(12000, 'x') + "\n");
        if (!input.isEmpty()) {
            QFile file(input);
            QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
            yaml = QString::fromUtf8(file.readAll());
        }
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","lab"},{"name","Lab"},{"enabled",true}}},"lab");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        Scene scene(backend,"Main.qml",{{"visibility",QWindow::Windowed},{"width",1280},{"height",800}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        const auto child = [&](const QString &name) { return visualChild(window->contentItem(),name); };
        auto *board = child("widgetBoard");
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        auto *button = child("lovelaceButton");
        QVERIFY(board && editor && button);
        QVERIFY(QMetaObject::invokeMethod(button,"clicked"));
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *field = child("lovelaceYaml");
        auto *name = child("lovelaceProfileName");
        QVERIFY(field && name);
        QElapsedTimer elapsed;
        elapsed.start();
        // Use the editable control's text insertion path without touching the OS clipboard.
        auto edit = scene.engine.newQObject(field);
        QVERIFY(!edit.property("insert").callWithInstance(edit,{0,yaml}).isError());
        QTRY_VERIFY_WITH_TIMEOUT(editor->property("newProfile").toBool(),10000);
        QVERIFY(requests.isEmpty());
        name->setProperty("text","Community fixture");
        auto dialog = scene.engine.newQObject(editor);
        QVERIFY2(dialog.property("apply").callWithInstance(dialog,{false}).toBool(),
                 qPrintable(editor->property("error").toString()));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QTRY_VERIFY(child("lovelaceViewContent"));
        QTRY_VERIFY(child("lovelaceViewContent")->property("implicitHeight").toDouble() > 0.);
        qInfo("Imported %lld characters through the editor in %lld ms including debounce.",
              qlonglong(yaml.size()),qlonglong(elapsed.elapsed()));
        QVERIFY(backend.flushPendingWrites());
        const auto persisted = backend.loadProfile("Community fixture")["widgets"].toList().value(0).toMap()
                               .value("settings").toMap().value("lovelaceYaml").toString();
        QVERIFY(persisted == yaml);
        QVERIFY(backend.saveSetting("profile.current","default"));
        QTRY_VERIFY(!board->property("isDashboard").toBool());
        QVERIFY(backend.saveSetting("profile.current","Community fixture"));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QTRY_VERIFY(child("lovelaceViewContent"));
        if (input.isEmpty()) {
            auto b = scene.engine.newQObject(board);
            auto append = [&] {
                b.property("openLovelace").callWithInstance(b, {"append", "", scene.engine.newArray()});
            };
            append();
            QTRY_VERIFY(editor->property("opened").toBool());
            field->setProperty("text", "type: heading\nheading: Kitchen\n");
            QVERIFY(dialog.property("apply").callWithInstance(dialog,{false}).toBool());
            QVERIFY(!editor->property("saveTicket").toString().isEmpty());
            dialog.property("close").callWithInstance(dialog);
            QTRY_VERIFY(!editor->property("visible").toBool());
            QVERIFY(editor->property("saveTicket").toString().isEmpty());
            append();
            QTRY_VERIFY(editor->property("opened").toBool());
            QCOMPARE(editor->property("original").toString(),yaml);
            field->setProperty("text", "type: heading\nheading: Bedroom\n");
            QVERIFY(dialog.property("apply").callWithInstance(dialog,{false}).toBool());
            QTRY_VERIFY(!editor->property("visible").toBool());
            const auto doc = b.property("dashboardData").property("document");
            const auto cards = doc.property("views").property(0).property("cards");
            QCOMPARE(cards.property("length").toInt(), 2);
            QCOMPARE(cards.property(1).property("heading").toString(), QString("Bedroom"));
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardIntersectionsOnlyNotifyAtEdges() {
        DesktopCardItem card;
        DesktopPageViewport first;
        card.setSize(QSizeF(42, 15));
        card.setPageOrigin({100, 42});
        QSignalSpy changes(&card, &DesktopCardItem::intersectsPageChanged);
        first.setBounds({0, 0, 100, 90});
        card.setPageViewport(&first);
        QCOMPARE(changes.size(), 0);
        first.setBounds({0.125, 0, 100, 90});
        QVERIFY(card.intersectsPage());
        for (int x = 1; x <= 140; ++x) first.setBounds({qreal(x), 0, 100, 90});
        QCOMPARE(changes.size(), 1);
        first.setBounds({142, 0, 100, 90});
        QVERIFY(!card.intersectsPage());
        card.setWidth(43);
        QVERIFY(card.intersectsPage());
        first.setBounds({142, 57, 100, 90});
        QVERIFY(!card.intersectsPage());
        card.setPageOrigin({100, 42.1});
        QVERIFY(card.intersectsPage());
        {
            DesktopPageViewport second;
            second.setBounds({0, 0, 400, 300});
            card.setPageViewport(&second);
            first.setBounds({0, 200, 5, 5});
            QVERIFY(card.intersectsPage());
            QCOMPARE(changes.size(), 5);
        }
        QVERIFY(!card.pageViewport());
        QVERIFY(!card.intersectsPage());
        QCOMPARE(changes.size(), 6);
    }

    void lovelaceDashboardPansAndZoomsOnGrid() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QString yaml = "views:\n  - title: Printer\n    type: custom:vertical-layout\n    cards:\n";
        for (int n = 0; n < 50; ++n)
            yaml += QString("      - {type: tile, entity: sensor.row_%1}\n").arg(n);
        yaml += "  - title: Other\n    cards: [{type: tile, entity: sensor.other}]\n";
        yaml += "  - path: detail\n    subview: true\n    cards: [{type: tile, entity: sensor.detail}]\n";
        auto doc = profile("default", "house");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",yaml},
            {"display",QVariantMap{{"installationId","studio"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board && board->property("isDashboard").toBool());
        board->setProperty("editMode",false);
        board->setProperty("zoomCoalesceWheel",false);
        board->setProperty("smoothZoom",false);
        QTRY_VERIFY(visualChild(board,"lovelaceViewGrid"));
        auto *grid = visualChild(board,"lovelaceViewGrid");
        auto *frame = visualChild(board,"lovelaceGridViewport");
        auto *dashboard = visualChild(board,"lovelaceDashboard");
        QVERIFY(frame && dashboard);
        QTRY_VERIFY(grid->height() > 2 * frame->height());
        QVERIFY(!visualChild(dashboard,"widgetScrollBar"));
        QCOMPARE(grid->width(), frame->width());
        auto *first = visualChild(grid,"lovelaceLeaf-sensor.row_0");
        QPointer<QQuickItem> last = visualChild(grid,"lovelaceLeaf-sensor.row_49");
        QVERIFY(first && last);
        QTRY_VERIFY(first->property("live").toBool());
        QVERIFY(!last->property("live").toBool());
        const auto pinned = frame->mapToScene(QPointF());
        const auto pos = frame->mapToScene(QPointF(110, 36)).toPoint();
        auto wheel = [&](int angle, Qt::KeyboardModifiers modifiers) {
            QWheelEvent event(pos, scene.window.mapToGlobal(pos), {}, QPoint(0,angle),
                              Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&scene.window,&event);
        };
        const auto anchor = grid->mapFromScene(pos);
        board->setProperty("editModifier", true);
        QVERIFY(!board->property("editing").toBool());
        wheel(120,Qt::ControlModifier);
        board->setProperty("editModifier", false);
        QTRY_VERIFY(grid->scale() > 1);
        QVERIFY(QLineF(grid->mapToScene(anchor),pos).length() < 1.);
        const auto y = grid->y();
        wheel(-120,Qt::NoModifier);
        QCOMPARE(grid->y(), y);
        QVERIFY(board->property("wheelPanning").toBool());
        QTRY_VERIFY(grid->y() < y);
        QTRY_VERIFY(!board->property("wheelPanning").toBool());
        QCOMPARE(grid->y(), y - 60);
        QCOMPARE(frame->mapToScene(QPointF()),pinned);
        scene.call("fitToWidgets");
        QTRY_COMPARE(grid->scale(), 1.);
        QCOMPARE(grid->position(), QPointF());
        const QPoint center = frame->mapToScene(QPointF(350,260)).toPoint();
        QTest::mousePress(&scene.window, Qt::MiddleButton, Qt::NoModifier, center);
        QTest::mouseMove(&scene.window, center - QPoint(30,25), 25);
        QTest::mouseMove(&scene.window, center - QPoint(115,95), 25);
        QTest::mouseRelease(&scene.window, Qt::MiddleButton, Qt::NoModifier, center - QPoint(115,95));
        QTRY_VERIFY(grid->x() < 0 && grid->y() < 0);
        scene.call("fitToWidgets");
        scene.call("panBy",{0, grid->height() - frame->height()});
        QTRY_VERIFY(last && last->property("live").toBool());
        QVERIFY(!first->property("live").toBool());
        scene.call("panBy",{grid->width()+100,0});
        QTRY_VERIFY(last && !last->property("live").toBool());
        board->setProperty("defaultZoom", 0.75);
        auto view = scene.engine.newQObject(dashboard);
        QVERIFY(view.property("select").callWithInstance(view,{1}).toBool());
        QTRY_COMPARE(grid->position(), QPointF(-frame->property("stride").toDouble() * .75, 0));
        QTRY_VERIFY(visualChild(grid, "lovelacePage-1"));
        QCOMPARE(visualChild(grid, "lovelacePage-1")->mapToItem(frame, QPointF()), QPointF());
        QTRY_VERIFY(visualChild(grid,"lovelaceLeaf-sensor.other"));
        QCOMPARE(grid->scale(), 0.75);
        const auto otherAnchor = grid->mapFromScene(pos);
        wheel(120,Qt::ControlModifier);
        QTRY_VERIFY(grid->scale() > 0.75);
        QVERIFY(QLineF(grid->mapToScene(otherAnchor),pos).length() < 1.);
        board->setProperty("editMode", true);
        QVERIFY(board->property("editing").toBool());
        QCOMPARE(backend.loadProfile("default")["widgets"].toList().first().toMap()
                 ["settings"].toMap()["lovelaceYaml"].toString(),yaml);
        // A single-card edit keeps a linked subview, its Back path and camera.
        QVERIFY(view.property("navigate").callWithInstance(view, {"detail"}).toBool());
        QTRY_VERIFY(visualChild(board,"lovelaceLeaf-sensor.detail"));
        scene.call("setViewZoom", {1.25});
        scene.call("panBy", {47, 32});
        const auto beforeEdit = grid->position();
        auto b = scene.engine.newQObject(board);
        const auto edited = QString(yaml).replace("sensor.detail", "sensor.edited");
        const auto editError = b.property("saveLovelace").callWithInstance(b,
            {"default", "edit", "", yaml, edited, "studio", ""}).toString();
        QVERIFY2(editError.isEmpty(), qPrintable(editError));
        QTRY_VERIFY(visualChild(board,"lovelaceLeaf-sensor.edited"));
        QCOMPARE(board->property("dashboardView").toInt(), 2);
        QCOMPARE(visualChild(board,"lovelaceViewGrid"), grid);
        QCOMPARE(grid->position(), beforeEdit);
        QCOMPARE(grid->scale(), 1.25);
        view.property("back").callWithInstance(view);
        QTRY_VERIFY(visualChild(board,"lovelaceLeaf-sensor.other"));
        QCOMPARE(board->property("dashboardView").toInt(), 1);
        // A whole-dashboard replacement must not follow the existing marker
        // on what is about to become a nonexistent page.
        QVERIFY(!scene.call("addWidget", {"HomeMarker"}).toString().isEmpty());
        scene.call("panBy",{0, 2000});
        const QString shorter = "views: [{cards: [{type: tile, entity: sensor.new}]}]\n";
        const auto error = b.property("saveLovelace").callWithInstance(b,
            {"default", "dashboard", "", edited, shorter, "studio", ""}).toString();
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QTRY_VERIFY(visualChild(board,"lovelaceLeaf-sensor.new"));
        auto *replacement = visualChild(board,"lovelaceViewGrid");
        QVERIFY(replacement);
        QCOMPARE(replacement->position(), QPointF());
        QCOMPARE(replacement->scale(), 0.75);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelacePagesShareOneCanvasAndLinkByVisiblePosition() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat", "local");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QString yaml =
            "title: House\nviews:\n"
            "  - {path: private, visible: [{user: owner}], cards: [{type: tile, entity: sensor.private}]}\n"
            "  - title: Kitchen\n    path: kitchen\n    icon: mdi:silverware-fork-knife\n"
            "    cards: [{type: tile, entity: sensor.kitchen}, {type: tile, entity: light.island}]\n"
            "  - {path: hidden, visible: false, cards: [{type: tile, entity: sensor.hidden}]}\n"
            "  - title: Garden\n    path: garden\n    type: sections\n    icon: mdi:flower\n"
            "    sections: [{type: grid, cards: [{type: tile, entity: sensor.garden},\n"
            "      {type: sensor, graph: line, entity: sensor.outside}]}]\n"
            "  - {path: detail, subview: true, cards: [{type: tile, entity: sensor.detail}]}\n"
            "  - {title: Studio, path: studio, type: panel, cards: [{type: tile, entity: sensor.studio}]}\n";
        auto doc = profile("default", "dashboard");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",yaml},
            {"display",QVariantMap{{"installationId","flat"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board);
        board->setProperty("editMode",false);
        const auto child = [&](const QString &name) { return visualChild(board, name); };
        const auto page = [&](int index) { return child(QString("lovelacePage-%1").arg(index)); };
        const auto onScreen = [&](int index) {
            auto *item = page(index);
            auto *viewport = child("lovelaceGridViewport");
            return item && viewport && item->isVisible() && item->isEnabled()
                && viewport->boundingRect().intersects(item->mapRectToItem(viewport, item->boundingRect()));
        };
        const auto current = [&] { return board->property("dashboardView").toInt(); };
        const auto click = [&](QQuickItem *item) {
            QVERIFY(item && item->isVisible() && item->isEnabled());
            QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(item->boundingRect().center()).toPoint());
        };
        const auto capture = [&](const QString &name) {
            const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            if (folder.isEmpty()) return;
            QTest::qWait(100);
            QVERIFY(scene.window.grabWindow().save(folder + "/" + name + ".png"));
        };
        QTRY_VERIFY(page(1));
        QTRY_COMPARE(current(), 1);
        auto *frame = child("lovelaceGridViewport");
        auto *dashboard = child("lovelaceDashboard");
        QVERIFY(frame && dashboard);
        auto view = scene.engine.newQObject(dashboard);
        const auto stride = [&] { return frame->property("stride").toDouble(); };
        const auto atOrigin = [&](int index) {
            return onScreen(index) && QLineF(page(index)->mapToItem(frame, QPointF()), QPointF()).length() < 0.01;
        };
        QTRY_VERIFY(atOrigin(1));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.kitchen"));
        QVERIFY(!page(0) && !page(2) && !onScreen(3) && !page(4) && !page(5));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.garden"));
        QVERIFY(!page(3)->isEnabled());
        QVERIFY(!frame->boundingRect().intersects(page(3)->mapRectToItem(frame, page(3)->boundingRect())));
        QVERIFY(!child("lovelaceLeaf-sensor.garden")->property("live").toBool());
        const auto chartActive = [&] { return home.houses_["flat"].readings.contains("sensor.outside"); };
        QTRY_VERIFY(child("historyPlot"));
        QVERIFY(!chartActive());
        QVERIFY(!child("widgetScrollBar"));
        auto *jump = child("lovelaceJumpToPage");
        QVERIFY(jump && jump->isVisible());
        QCOMPARE(jump->property("count").toInt(), 3);
        QCOMPARE(visualChild(page(1), "lovelacePageTitle")->property("text").toString(), "Kitchen");
        capture("kitchen");
        // Cross the gap by hand. Both views must remain usable simultaneously
        // and keep their original YAML paths, even with hidden views between them.
        scene.call("panBy", {stride() * .45, 0});
        QTRY_VERIFY(onScreen(3));
        QVERIFY(onScreen(1));
        const auto distance = page(3)->mapToItem(page(1), QPointF()).x();
        QCOMPARE(distance, stride());
        QVERIFY(distance - page(1)->width() >= 320);
        auto *garden = visualChild(page(3), "lovelaceViewContent");
        QVERIFY(garden && visualChild(page(3), "lovelacePageLinker"));
        QCOMPARE(garden->property("mode").toString(), "sections");
        QCOMPARE(scene.engine.newQObject(garden).property("path").property(1).toInt(), 3);
        QVERIFY(!page(0) && !page(2) && !page(4) && !onScreen(5));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.garden"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.garden")->property("live").toBool());
        QCOMPARE(current(), 1);
        capture("across-gap");
        // A subview opened on the neighbouring page goes Back to that page.
        QVERIFY(QMetaObject::invokeMethod(garden, "navigate", Q_ARG(QString, "/lovelace/detail")));
        QTRY_COMPARE(current(), 4);
        QTRY_VERIFY(atOrigin(4));
        QVERIFY(!page(1) && !page(3));
        click(child("lovelacePageBack"));
        QTRY_COMPARE(current(), 3);
        QTRY_VERIFY(atOrigin(3));
        QTRY_VERIFY(chartActive());
        QVERIFY(!child("lovelaceLeaf-sensor.detail"));
        QVERIFY(!view.property("navigate").callWithInstance(view, {"private"}).toBool());
        QCOMPARE(current(), 3);
        QVERIFY(!child("lovelaceLeaf-sensor.private"));
        QVERIFY(view.property("navigate").callWithInstance(view, {"hidden"}).toBool());
        QTRY_VERIFY(atOrigin(2));
        click(child("lovelacePageBack"));
        QTRY_VERIFY(atOrigin(3));
        QTRY_VERIFY(!board->property("navigationRunning").toBool());
        QVERIFY(board->setProperty("performancePinned", true));
        QTRY_VERIFY(child("performanceOverlayReadings"));
        auto *meter = child("performanceOverlayReadings")->findChild<DesktopFrameMeter *>();
        QVERIFY(meter && meter->target() == &scene.window);
        click(visualChild(page(3), "lovelaceNextPage"));
        QVERIFY(meter->navigating());
        // Drive the real event loop while measuring. Qt Test polling sleeps
        // between iterations and would throttle a 4.17 ms frame budget.
        QSignalSpy reports(meter, &DesktopFrameMeter::sampleChanged);
        for (int i = 0; i < 8 && meter->sample().value("lastStart").toDouble() == 0; ++i)
            QVERIFY(reports.wait(2000));
        QTRY_COMPARE(current(), 5);
        QTRY_VERIFY(!board->property("navigationRunning").toBool());
        QTRY_VERIFY(atOrigin(5));
        QTRY_VERIFY(meter->sample().value("lastFirstMs").toDouble() > 0);
        QVERIFY(meter->sample().value("lastFps").toDouble() > 0);
        QVERIFY(meter->sample().value("lastWorstMs").toDouble() > 0);
        if (qEnvironmentVariableIsSet("WHAT_FEATURE_SCREENSHOTS"))
            qInfo() << "Desktop page switch" << meter->sample();
        capture("performance-page");
        click(child("closePerformanceOverlay"));
        QTRY_VERIFY(!child("performanceOverlayReadings"));
        QVERIFY(!onScreen(3) && !onScreen(1));
        QTRY_VERIFY(!chartActive());
        scene.window.resize(900, 610);
        QTRY_COMPARE(board->width(), 900.);
        QTRY_VERIFY(atOrigin(5));
        scene.call("panBy", {0, 375});
        scene.call("fitToWidgets");
        QTRY_VERIFY(atOrigin(5));
        QCOMPARE(current(), 5);
        // A long jump should not walk through all the intervening pages.
        jump = visualChild(page(5), "lovelaceJumpToPage");
        click(jump);
        QTRY_VERIFY(jump->property("down").toBool());
        QTest::keyClick(&scene.window, Qt::Key_Home);
        QTest::keyClick(&scene.window, Qt::Key_Return);
        QTRY_VERIFY(atOrigin(1));
        QCOMPARE(current(), 1);
        scene.call("panBy", {stride(), 0});
        QTRY_COMPARE(current(), 3);
        QTRY_VERIFY(atOrigin(3));
        QVERIFY(!onScreen(1) && !onScreen(5));
        click(visualChild(page(3), "lovelacePreviousPage"));
        QTRY_COMPARE(current(), 1);
        QVERIFY(board->property("navigationRunning").toBool());
        scene.window.resize(960, 640);
        QTRY_COMPARE(board->width(), 960.);
        QTRY_VERIFY(atOrigin(1));
        QTRY_VERIFY(!board->property("navigationRunning").toBool());
        click(visualChild(page(1), "lovelaceNextPage"));
        QVERIFY(board->property("navigationRunning").toBool());
        scene.window.resize(960, 700);
        QTRY_COMPARE(board->height(), 700.);
        QTRY_VERIFY(atOrigin(3));
        click(visualChild(page(3), "lovelacePreviousPage"));
        QVERIFY(board->property("navigationRunning").toBool());
        // Wheel motion immediately takes over a cancelled jump. Further edits
        // belong to the page still under the viewport, not the cancelled target.
        const auto x = board->property("offsetX").toDouble();
        const QPoint cursor(256, 354);
        QWheelEvent takeover(cursor, scene.window.mapToGlobal(cursor), {}, QPoint(120, -120),
                             Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&scene.window, &takeover);
        QVERIFY(!board->property("navigationRunning").toBool());
        QTRY_VERIFY(!board->property("wheelPanning").toBool());
        QCOMPARE(board->property("offsetX").toDouble(), x - 60);
        QCOMPARE(board->property("offsetY").toDouble(), 60.);
        QTRY_COMPARE(current(), 3);
        scene.call("fitToWidgets");
        QTRY_VERIFY(atOrigin(3));
        scene.call("panBy", {-stride(), 0});
        QTRY_COMPARE(current(), 1);
        scene.call("setViewZoom", {.4});
        QTRY_VERIFY(onScreen(3));
        QVERIFY(onScreen(1));
        capture("zoomed-out");
        QCOMPARE(backend.loadProfile("default")["widgets"].toList().first().toMap()
                 ["settings"].toMap()["lovelaceYaml"].toString(), yaml);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceEmptyGroupsDoNotReserveViewPadding() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVariantMap source{{"layout", QVariantMap{{"padding", "17px 8px 23px"}}}};
        Scene scene(backend, "lovelace/LayoutGroup.qml", {{"width", 360}, {"mode", "header"},
            {"source", source}, {"path", QVariantList{}}, {"board", QVariantMap{}},
            {"installationId", ""}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *group = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(group);
        QCOMPARE(group->implicitHeight(), 0.);
        const QVariantMap card{{"type", "tile"}, {"entity", "sensor.header"}};
        source["header"] = QVariantMap{{"card", card}};
        QVERIFY(group->setProperty("source", source));
        QTRY_VERIFY(visualChild(group, "lovelaceLeaf-sensor.header"));
        auto *leaf = visualChild(group, "lovelaceLeaf-sensor.header");
        QTRY_COMPARE(group->implicitHeight(), leaf->height() + 40.);
        QCOMPARE(leaf->mapToItem(group, QPointF()), QPointF(8., 17.));
        source.remove("header");
        QVERIFY(group->setProperty("source", source));
        QTRY_COMPARE(group->implicitHeight(), 0.);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardTabFocusRevealsOnlyClippedOptions() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVariantList tabs;
        for (int i = 0; i < 9; ++i)
            tabs.append(QVariantMap{{"name", QString("Room %1").arg(i)}});
        Scene scene(backend, "lovelace/CommunitySelector.qml", {{"width", 270}, {"height", 62},
            {"mode", "tabs"}, {"source", QVariantMap{{"tabs", tabs}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *strip = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(strip);
        auto *first = visualChild(strip, "communityTab-0");
        auto *second = visualChild(strip, "communityTab-1");
        auto *last = visualChild(strip, "communityTab-8");
        QVERIFY(first && second && last);
        QTRY_VERIFY(last->mapToItem(strip, QPointF()).x() > strip->width());
        QVERIFY(second->mapToItem(strip, QPointF(second->width(), 0)).x() < strip->width());
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier,
                          second->mapToScene(second->boundingRect().center()).toPoint());
        QTRY_COMPARE(strip->property("selected").toInt(), 1);
        QCoreApplication::processEvents();
        QCOMPARE(strip->property("contentX").toDouble(), 0.);
        last->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(last->mapToItem(strip, QPointF(last->width(), 0)).x() <= strip->width() + .5);
        first->forceActiveFocus(Qt::BacktabFocusReason);
        QTRY_COMPARE(strip->property("contentX").toDouble(), 0.);
        const QString fullTitle = QStringLiteral("Long dashboard title ").repeated(6);
        const QVariantMap attributes{{"label", fullTitle}, {"icon", "mdi:home"}};
        tabs[0] = QVariantMap{{"attributes", attributes}};
        QVERIFY(strip->setProperty("source", QVariantMap{{"tabs", tabs}}));
        QTRY_VERIFY(visualChild(strip, "communityTab-0"));
        first = visualChild(strip, "communityTab-0");
        QTRY_COMPARE(first->width(), strip->width());
        QQuickItem *text = nullptr;
        for (auto *candidate : first->findChildren<QQuickItem *>()) {
            if (candidate->property("text").toString()==fullTitle && candidate->property("truncated").isValid())
                text = candidate;
        }
        QVERIFY(text);
        QTRY_VERIFY(text->property("truncated").toBool());
        QVERIFY(text->property("paintedWidth").toReal() <= text->width() + 1);
        const auto *button = QAccessible::queryAccessibleInterface(first);
        QVERIFY(button && button->text(QAccessible::Name)==fullTitle);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardPreparesOnlySmallInactiveTabs() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "flat"}, {"enabled", true}}});
        home.setRoute("flat", "local");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QString yaml =
            "views:\n  - cards:\n      - type: custom:tabbed-card\n        tabs:\n"
            "          - card: {type: tile, entity: sensor.one}\n"
            "          - card: {type: tile, entity: sensor.two}\n"
            "          - card:\n              type: vertical-stack\n              cards:\n"
            "                - {type: tile, entity: sensor.heavy}\n";
        yaml += QString("                - {type: heading, heading: Large}\n").repeated(48);
        // A single custom row can expand into a full list of entity leaves.
        yaml += "          - card:\n              type: entities\n              entities:\n"
                "                - type: custom:auto-entities\n                  filter:\n                    include:\n";
        yaml += QString("                      - {entity_id: sensor.nested}\n").repeated(48);
        yaml += "          - card: {type: tile, entity: sensor.last}\n";
        auto doc = profile("default", "dash");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard", true}, {"lovelaceYaml", yaml},
            {"display", QVariantMap{{"installationId", "flat"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));
        QQmlIncubationController pending;
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.engine.setIncubationController(&pending);
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board && board->setProperty("editMode", false));
        const auto child = [&](const QString &name) { return visualChild(board, name); };
        const auto click = [&](int index) {
            auto *tab = child(QString("communityTab-%1").arg(index));
            QVERIFY(tab && tab->isVisible() && tab->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(tab, "clicked"));
        };
        const auto watched = [&](const QString &id) {
            return home.watches_.size() == 1 && home.houses_["flat"].readings.contains(id);
        };
        QTRY_VERIFY(watched("sensor.one"));
        QPointer<QQuickItem> first = child("lovelaceLeaf-sensor.one");
        QVERIFY(first && first->isVisible());
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        scene.window.hide();
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        QTRY_VERIFY(home.watches_.isEmpty());
        scene.engine.setIncubationController(scene.window.incubationController());
        scene.window.show();
        // The cancelled tab can rejoin the queue after the last tab.
        QTRY_VERIFY(child("lovelaceLeaf-sensor.last"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.two"));
        QPointer<QQuickItem> second = child("lovelaceLeaf-sensor.two");
        QVERIFY(second && !second->isVisible() && !second->isEnabled());
        QVERIFY(!second->property("live").toBool() && !second->property("interactive").toBool());
        QVERIFY(!child("lovelaceLeaf-sensor.heavy"));
        QVERIFY(!child("lovelaceLeaf-sensor.nested"));
        QTRY_VERIFY(watched("sensor.one"));
        click(1);
        QTRY_VERIFY(watched("sensor.two"));
        QVERIFY(second && second->isVisible() && second->property("interactive").toBool());
        QVERIFY(first && !first->isVisible() && !first->property("live").toBool());
        click(0);
        QTRY_VERIFY(watched("sensor.one"));
        QCOMPARE(child("lovelaceLeaf-sensor.one"), first.data());
        click(1);
        QCOMPARE(child("lovelaceLeaf-sensor.two"), second.data());
        // A tab carrying user interaction must never become a dormant editor.
        QVERIFY(second && second->setProperty("message", "private"));
        click(0);
        QTRY_VERIFY(!second);
        click(2);
        QTRY_VERIFY(watched("sensor.heavy"));
        click(0);
        QTRY_VERIFY(!child("lovelaceLeaf-sensor.heavy"));
        QTRY_VERIFY(watched("sensor.one"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardConditionalRequiresFreshPermissionOnReturn() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "flat"}, {"enabled", true}}});
        home.setRoute("flat", "local");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QString yaml =
            "views:\n  - cards:\n      - type: custom:auto-entities\n        show_empty: false\n"
            "        filter: {include: [{entity_id: switch.gate}]}\n"
            "        card:\n          type: vertical-stack\n          cards:\n"
            "            - type: conditional\n"
            "              conditions: [{condition: state, entity: switch.gate, state: 'on'}]\n"
            "              card: {type: tile, entity: sensor.inside}\n"
            "  - cards: [{type: heading, heading: Other}]\n";
        auto doc = profile("default", "dash");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard", true}, {"lovelaceYaml", yaml},
            {"display", QVariantMap{{"installationId", "flat"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board && board->setProperty("editMode", false));
        const auto child = [&](const QString &name) { return visualChild(board, name); };
        QString id;
        const auto deliver = [&](const QString &type, const QString &state) {
            const QVariantList rows{QVariantMap{{"entity_id", "switch.gate"}, {"domain", "switch"}, {"state", state}}};
            home.receiveMessage("flat", "local", {{"type", type}, {"id", id}, {"ok", true}, {"rows", rows}});
        };
        QTRY_VERIFY(!requests.isEmpty());
        id = requests.last()[2].toJsonObject()["id"].toString();
        deliver("desktop_result", "on");
        QTRY_VERIFY(home.houses_["flat"].readings.contains("sensor.inside"));
        QPointer<QQuickItem> tile = child("lovelaceLeaf-sensor.inside");
        QVERIFY(tile && tile->isVisible() && tile->property("interactive").toBool());
        const auto stride = child("lovelaceGridViewport")->property("stride").toDouble();
        scene.call("panBy", {stride, 0});
        QTRY_VERIFY(home.watches_.isEmpty());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(tile && !tile->isVisible() && !tile->property("interactive").toBool());
        requests.clear();
        scene.call("panBy", {-stride, 0});
        QTRY_VERIFY(!requests.isEmpty());
        QCOMPARE(home.watches_.size(), 1);
        QVERIFY(tile && !tile->isVisible() && !tile->property("live").toBool());
        id = requests.last()[2].toJsonObject()["id"].toString();
        deliver("desktop_result", "on");
        QTRY_VERIFY(home.houses_["flat"].readings.contains("sensor.inside"));
        QVERIFY(tile && tile->isVisible() && tile->property("interactive").toBool());
        deliver("desktop_states", "off");
        QTRY_VERIFY(!home.houses_["flat"].readings.contains("sensor.inside"));
        QVERIFY(!tile || (!tile->isVisible() && !tile->property("live").toBool()));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardCancelsLargeProfileDuringIncubation_data() {
        QTest::addColumn<int>("comments");
        QTest::newRow("large") << 1400;
        QTest::newRow("short") << 0;
    }

    void dashboardCancelsLargeProfileDuringIncubation() {
        QFETCH(int, comments);
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto doc = profile("Large", "dash");
        auto widget = doc["widgets"].toList().first().toMap();
        const auto yaml = QString("# Layout notes\n").repeated(comments)
            + "views:\n  - cards: [{type: tile, entity: sensor.large}]\n";
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard", true}, {"lovelaceYaml", yaml}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("Large", doc), qPrintable(backend.lastError()));
        QQmlIncubationController pending;
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board && board->setProperty("editMode", false));
        scene.engine.setIncubationController(&pending);
        QTRY_VERIFY(board->property("_loadedAfterSplash").toBool());
        QVERIFY(backend.saveSetting("profile.current", "Large"));
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        QVERIFY(board->property("profileTransitionRunning").toBool());
        scene.window.hide();
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        QVERIFY(board->property("dashboardLoading").toBool());
        QCOMPARE(board->property("dashboardView").toInt(), -1);
        QVERIFY(!visualChild(board, "lovelaceLeaf-sensor.large"));
        scene.window.show();
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        QVERIFY(backend.saveSetting("profile.current", "default"));
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        QTRY_VERIFY(!board->property("profileTransitionRunning").toBool());
        QVERIFY(!board->property("isDashboard").toBool());
        QVERIFY(!visualChild(board, "lovelaceLeaf-sensor.large"));
        QVERIFY(backend.saveSetting("profile.current", "Large"));
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        scene.call("panBy", {25, 48});
        QCOMPARE(pending.incubatingObjectCount(), 1);
        QVERIFY(Scene::finishPending(pending));
        scene.engine.setIncubationController(scene.window.incubationController());
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.large"));
        QTRY_VERIFY(!board->property("profileTransitionRunning").toBool());
        QCOMPARE(board->property("offsetX").toDouble(), 25.);
        QCOMPARE(board->property("offsetY").toDouble(), 48.);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardCancelsPendingPagesWhenHidden() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QString yaml = "views:\n";
        for (int i = 0; i < 250; ++i)
            yaml += QString("  - {title: Floor %1, cards: [{type: tile, entity: sensor.floor_%1}]}\n").arg(i);
        auto doc = profile("default", "dashboard");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",yaml}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY2(backend.saveProfile("default", doc), qPrintable(backend.lastError()));

        // Hold the neighbour halfway through loading, as when the window
        // stops delivering frames while the user switches away or exits.
        QQmlIncubationController pending;
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.engine.setIncubationController(&pending);
        auto *board = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(board);
        board->setProperty("editMode", false);
        // This large document also incubates the dashboard itself. Finish
        // the mounted page before deliberately suspending its neighbours.
        QTRY_VERIFY(pending.incubatingObjectCount() || visualChild(board, "lovelacePage-0"));
        if (!visualChild(board, "lovelacePage-0")) QVERIFY(Scene::finishPending(pending));
        QTRY_VERIFY(visualChild(board, "lovelacePage-0"));
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        scene.window.hide();
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        scene.window.show();
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        scene.window.showMinimized();
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        scene.window.showNormal();
        QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        auto dashboard = scene.engine.newQObject(board).property("activeDashboard");
        const auto jump = [&](int page) {
            QVERIFY(dashboard.property("select").callWithInstance(dashboard, {page}).toBool());
            QTRY_VERIFY(visualChild(board, QString("lovelacePage-%1").arg(page)));
            QVERIFY(!visualChild(board, "lovelacePage-125"));
            QTRY_COMPARE(pending.incubatingObjectCount(), 1);
        };
        jump(249);
        jump(0);
        board->setProperty("exiting", true);
        QTRY_COMPARE(pending.incubatingObjectCount(), 0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceMissingStateDoesNotSatisfyConditions() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}, {"connected", true}}});
        home.setRoute("home", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto parsed = backend.parseLovelaceYaml(
            "type: conditional\nconditions:\n  - entity: sensor.printer\n    state: unavailable\n"
            "card: {type: heading, heading: Offline}\n");
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 340}, {"installationId", "home"},
            {"board", QVariantMap{{"editing", false}}}, {"card", parsed["document"]}, {"live", true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        const auto deliver = [&](const QString &type, const QVariantMap &row) {
            home.receiveMessage("home", "route", {{"type", type}, {"id", id}, {"ok", true}, {"rows", QVariantList{row}}});
        };
        const auto visible = [&] { return scene.object->property("matches").toBool(); };
        QVariantMap row{{"entity_id", "sensor.printer"}, {"domain", "sensor"}, {"available", false}, {"state", "unavailable"}};
        deliver("desktop_result", row);
        QTRY_VERIFY(visible());
        row["state_present"] = false;
        deliver("desktop_states", row);
        QVERIFY(!visible());
        row.remove("state_present");
        deliver("desktop_states", row);
        QTRY_VERIFY(visible());
        row.remove("domain"); // Legacy denied binding, not a device reporting 'unavailable'.
        deliver("desktop_states", row);
        QVERIFY(!visible());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceOversizedVisibilityLeavesRoomForOtherCards() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}, {"connected", true}}});
        home.setRoute("home", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QString yaml = "type: custom:auto-entities\nshow_empty: false\n"
                       "card: {type: vertical-stack, cards: [{type: heading, heading: Online}]}\n"
                       "filter:\n  include:\n";
        for (int i = 0; i < 129; ++i)
            yaml += QString("    - {entity_id: sensor.probe_%1}\n").arg(i);
        const auto data = backend.parseLovelaceYaml(yaml);
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 340}, {"installationId", "home"},
            {"board", QVariantMap{{"editing", false}}}, {"card", data["document"]}, {"live", true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("capacityMiss").toBool());
        QVERIFY(scene.object->property("implicitHeight").toInt() > 0);
        QVERIFY(home.houses_["home"].readings.isEmpty());
        yaml.truncate(yaml.indexOf("  include:"));
        auto replace = [&](const QString &rules) {
            const auto parsed = backend.parseLovelaceYaml(yaml + "  include: " + rules + "\n");
            QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
            QVERIFY(scene.object->setProperty("card", parsed["document"]));
        };
        replace("[]");
        QTRY_VERIFY(!scene.object->property("capacityMiss").toBool());
        QVERIFY(!scene.object->property("matches").toBool());
        replace("[{entity_id: sensor.probe_0}]");
        QTRY_COMPARE(home.houses_["home"].readings.size(), 1);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceFixedAutoEntitiesVisibility() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}, {"connected", true}}});
        home.setRoute("home", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto parsed = backend.parseLovelaceYaml(
            "views:\n  - type: custom:horizontal-layout\n    cards:\n"
            "      - type: custom:auto-entities\n        show_empty: false\n        unique: true\n"
            "        filter:\n          include:\n"
            "            - {entity_id: sensor.printer, options: {}}\n"
            "            - {entity_id: sensor.printer}\n"
            "            - {entity_id: sensor.spare}\n"
            "          exclude:\n            - {entity_id: sensor.spare}\n"
            "        card:\n          type: vertical-stack\n          cards:\n"
            "            - type: custom:tabbed-card\n              tabs:\n"
            "                - card: {type: heading, heading: First}\n"
            "                - card: {type: heading, heading: Second}\n");
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width", 960}, {"height", 720},
            {"board", QVariantMap{{"editing", false}}}, {"installationId", "home"},
            {"document", parsed["document"]}, {"live", true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto tab = [&] { return visualChild(scene.window.contentItem(), "communityTab-1"); };
        QTest::qWait(120);
        QVERIFY(!tab());
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(home.watches_.size(), 1);
        const auto request = requests.first()[2].toJsonObject();
        QCOMPARE(request["op"].toString(), "subscribe");
        QCOMPARE(request["bindings"].toArray().first().toObject()["entity_id"].toString(), "sensor.printer");
        const auto deliver = [&](const QString &type, const QVariantMap &row) {
            home.receiveMessage("home", "route", {{"type", type}, {"id", request["id"].toString()},
                                {"ok", true}, {"rows", QVariantList{row}}});
        };
        const QVariantMap missing{{"entity_id", "sensor.printer"}, {"available", false}, {"state", "unavailable"}};
        QVariantMap row = missing;
        row.insert("domain", "sensor");
        row.insert("state_present", false);
        deliver("desktop_result", row);
        QVERIFY(!tab()); // Registry entry exists, no current state.
        row.remove("state_present");
        deliver("desktop_states", row);
        QTRY_VERIFY(tab()); // A shared entity in state 'unavailable' is still a match.
        QVERIFY(QMetaObject::invokeMethod(tab(), "clicked"));
        QTRY_VERIFY(tab() && tab()->property("checked").toBool());
        deliver("desktop_states", missing);
        QTRY_VERIFY(!tab());
        QCOMPARE(home.watches_.size(), 1);
        row["state"] = "printing";
        row["available"] = true;
        deliver("desktop_states", row);
        QTRY_VERIFY(tab() && tab()->property("checked").toBool());
        QCOMPARE(requests.size(), 1);
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceAutoEntitiesKeepsWrappedSwipeCardsReadOnly() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto parsed = backend.parseLovelaceYaml(
            "views:\n  - cards:\n      - type: custom:auto-entities\n"
            "        card:\n          type: custom:swipe-card\n          cards:\n"
            "            - {type: heading, heading: First}\n"
            "            - {type: heading, heading: Second}\n");
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width", 960}, {"height", 720},
            {"board", QVariantMap{{"editing", true}}}, {"installationId", ""},
            {"document", parsed["document"]}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTest::qWait(120);
        auto *tab = visualChild(scene.window.contentItem(), "communityTab-1");
        QVERIFY(tab);
        QVERIFY(QMetaObject::invokeMethod(tab, "clicked"));
        auto title = [&] {
            auto *item = visualChild(scene.window.contentItem(), "lovelaceLeaf-");
            return item ? item->property("title").toString() : QString();
        };
        QTRY_COMPARE(title(), "Second");
        auto *owner = visualChild(scene.window.contentItem(), "lovelaceLeaf-")->parentItem();
        while (owner && !owner->property("navigationPath").isValid())
            owner = owner->parentItem();
        QVERIFY(owner);
        QVERIFY(scene.engine.newQObject(owner).property("path").property(0).toString() != "views");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceWrappedSelectorMemory_data() {
        QTest::addColumn<bool>("conditional");
        QTest::addColumn<bool>("generated");
        QTest::newRow("plain") << false << false;
        QTest::newRow("conditional") << true << false;
        QTest::newRow("auto-entities") << false << true;
        QTest::newRow("both") << true << true;
    }

    void lovelaceWrappedSelectorMemory() {
        QFETCH(bool, conditional);
        QFETCH(bool, generated);
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto tile = [](const QString &id) {
            return QJsonObject{{"type", "tile"}, {"entity", "sensor." + id}};
        };
        auto group = [&](const QString &prefix) {
            const QJsonObject tabs{{"type", "custom:tabbed-card"}, {"tabs", QJsonArray{
                QJsonObject{{"card", tile(prefix + "_a")}}, QJsonObject{{"card", tile(prefix + "_b")}}}}};
            QJsonObject card{{"type", "vertical-stack"}, {"cards", QJsonArray{tabs}}};
            if (conditional)
                card = {{"type", "conditional"}, {"conditions", QJsonArray{}}, {"card", card}};
            if (generated)
                card = {{"type", "custom:auto-entities"},
                        {"card", QJsonObject{{"type", "vertical-stack"}, {"cards", QJsonArray{card}}}}};
            return card;
        };
        const auto doc = [](QJsonArray cards) {
            const QJsonObject view{{"type", "custom:horizontal-layout"}, {"cards", cards}};
            return QJsonObject{{"views", QJsonArray{view}}}.toVariantMap();
        };
        QJsonArray cards{tile("leading"), group("first"), group("second")};
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width", 1440}, {"height", 840},
            {"board", QVariantMap{{"editing", false}}}, {"installationId", ""}, {"document", doc(cards)}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(child("communityTab-1"));
        auto *button = child("communityTab-1");
        auto *owner = button->parentItem();
        while (owner && !owner->property("navigationPath").isValid())
            owner = owner->parentItem();
        QVERIFY(owner);
        // Saving the choice must never make a synthetic child editable.
        auto path = scene.engine.newQObject(owner).property("path");
        QCOMPARE(path.property(0).toString() == "views", !conditional && !generated);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.first_b"));
        cards.append(tile("extra"));
        scene.object->setProperty("document", doc(cards));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.extra"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.first_b"));
        QVERIFY(child("lovelaceLeaf-sensor.second_a"));
        auto replace = [&](const QJsonArray &updated) {
            const auto path = scene.engine.toScriptValue(QVariantList{"views", 0, "cards", 0});
            const auto next = doc(updated);
            QVERIFY(!scene.call("prepareCardEdit", {path, scene.engine.toScriptValue(next)}).isError());
            scene.object->setProperty("document", next);
        };
        cards.removeAt(0);
        replace(cards);
        QTRY_VERIFY(!child("lovelaceLeaf-sensor.leading"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.first_b"));
        QVERIFY(child("lovelaceLeaf-sensor.second_a"));
        cards.replace(0, group("replacement"));
        replace(cards);
        QTRY_VERIFY(child("lovelaceLeaf-sensor.replacement_a"));
        QVERIFY(!child("lovelaceLeaf-sensor.replacement_b"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceSlideRemovalKeepsNeighbour_data() {
        QTest::addColumn<int>("removed");
        QTest::newRow("earlier") << 0;
        QTest::newRow("selected") << 2;
    }

    void lovelaceSlideRemovalKeepsNeighbour() {
        QFETCH(int, removed);
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QJsonArray pages;
        for (const auto *name : {"sensor.first", "sensor.second", "sensor.last"})
            pages.append(QJsonObject{{"type", "tile"}, {"entity", name}});
        const auto doc = [&] {
            const QJsonObject slider{{"type", "custom:swipe-card"}, {"cards", pages}};
            const QJsonObject view{{"type", "custom:horizontal-layout"}, {"cards", QJsonArray{slider}}};
            return QJsonObject{{"views", QJsonArray{view}}}.toVariantMap();
        };
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width", 1280}, {"height", 840},
            {"board", QVariantMap{{"editing", false}}}, {"installationId", ""}, {"document", doc()}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(child("communityTab-2"));
        QVERIFY(QMetaObject::invokeMethod(child("communityTab-2"), "clicked"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.last"));
        pages.removeAt(removed);
        const auto path = scene.engine.toScriptValue(QVariantList{"views", 0, "cards", 0, "cards", removed});
        QVERIFY(!scene.call("prepareCardEdit", {path, scene.engine.toScriptValue(doc())}).isError());
        scene.object->setProperty("document", doc());
        QTRY_VERIFY(!child("communityTab-2"));
        const QString expected = removed == 0 ? "lovelaceLeaf-sensor.last" : "lovelaceLeaf-sensor.second";
        QTRY_VERIFY_WITH_TIMEOUT(child(expected), 1000);
        // Appending another page must not resurrect an obsolete selection.
        pages.append(QJsonObject{{"type", "tile"}, {"entity", "sensor.extra"}});
        scene.object->setProperty("document", doc());
        QTRY_VERIFY(child("communityTab-2"));
        QTRY_VERIFY(child(expected));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceFirstSectionKeepsSelector() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const QString first = "views:\n  - type: sections\n    cards:\n"
            "      - type: custom:swipe-card\n        cards:\n"
            "          - {type: tile, entity: sensor.first}\n"
            "          - {type: tile, entity: sensor.selected}\n";
        const auto doc = backend.parseLovelaceYaml(first)["document"];
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"width", 1280}, {"height", 840},
            {"board", QVariantMap{{"editing", false}}}, {"installationId", ""}, {"document", doc}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(child("communityTab-1"));
        QVERIFY(QMetaObject::invokeMethod(child("communityTab-1"), "clicked"));
        QTRY_VERIFY(child("lovelaceLeaf-sensor.selected"));
        const auto cards = doc.toMap()["views"].toList().first().toMap()["cards"].toList();
        const auto group = QVariantMap{{"type", "grid"}, {"cards", cards + QVariantList{
            QVariantMap{{"type", "tile"}, {"entity", "sensor.extra"}}}}};
        const auto view = QVariantMap{{"type", "sections"}, {"sections", QVariantList{group}}};
        const auto next = QVariantMap{{"views", QVariantList{view}}};
        QVERIFY(!scene.call("prepareCardEdit", {scene.engine.newArray(), scene.engine.toScriptValue(next)}).isError());
        scene.object->setProperty("document", next);
        QTRY_VERIFY(child("lovelaceLeaf-sensor.extra"));
        QTRY_VERIFY_WITH_TIMEOUT(child("lovelaceLeaf-sensor.selected"), 1000);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceDashboardImportEditAndRestore() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        const QVariantMap flat{{"id","flat"},{"name","Flat"},{"enabled",true},{"connected",true}};
        const QVariantMap studio{{"id","studio"},{"name","Studio"},{"enabled",true},{"connected",true}};
        home.setInstallations({flat, studio}, "flat");
        home.setRoute("flat", "local");
        home.setRoute("studio", "mqtt");
        DesktopBackend backend(nullptr, dir.path(), &home);
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        auto *button = visualChild(window->contentItem(), "lovelaceButton");
        QVERIFY(board && editor && button);
        auto b = scene.engine.newQObject(board);
        auto e = scene.engine.newQObject(editor);
        auto apply = [&]() { return e.property("apply").callWithInstance(e, {false}).toBool(); };
        auto begin = [&](const QString &mode, const QVariantList &path = {}) {
            b.property("openLovelace").callWithInstance(b, {mode, "", scene.engine.toScriptValue(path)});
        };
        const auto existing = b.property("addWidget").callWithInstance(b, {"Performance"}).toString();
        QVERIFY(!existing.isEmpty());
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *yaml = visualChild(window->contentItem(), "lovelaceYaml");
        auto *name = visualChild(window->contentItem(), "lovelaceProfileName");
        auto *choice = visualChild(window->contentItem(), "lovelaceHome");
        QVERIFY(yaml && name && choice);
        yaml->setProperty("text", "views: broken");
        QVERIFY(!apply());
        QCOMPARE(backend.listProfiles().size(), 1);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString source = QStringLiteral(
            "# keep this until edited\ntitle: House\nviews:\n"
            "  - title: Kitchen\n    type: sections\n    sections:\n"
            "      - type: grid\n        cards:\n"
            "          - type: tile\n            entity: light.desk\n            extra: '001'\n"
            "          - type: custom:keep-me\n            data: [null, false, 'off']\n"
            "  - title: Outside\n    path: garden\n    cards:\n"
            "      - type: custom:tabbed-card\n        tabs:\n"
            "          - card: {type: tile, entity: sensor.first}\n"
            "          - card: {type: tile, entity: sensor.second}\n"
            "          - card: {type: tile, entity: sensor.third}\n"
            "          - card: {type: tile, entity: sensor.fourth}\n"
            "          - card: {type: tile, entity: sensor.fifth}\n"
            "          - card:\n              type: custom:expander-card\n              cards:\n"
            "                - {type: tile, entity: sensor.outside}\n");
        yaml->setProperty("text", source);
        QTRY_COMPARE(name->property("text").toString(), "House");
        QVERIFY(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1)));
        QCOMPARE(editor->property("home").toString(), "studio");
        name->setProperty("text", "DEFAULT");
        QVERIFY(!apply());
        QVERIFY(requests.isEmpty()); // Preview must never open subscriptions.
        name->setProperty("text", "House");
        QVERIFY2(apply(), qPrintable(editor->property("error").toString()));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QCOMPARE(firstId(backend.loadProfile("default")), existing);
        auto settings = [&] {
            return backend.loadProfile("House")["widgets"].toList().value(0).toMap().value("settings").toMap();
        };
        QCOMPARE(settings()["lovelaceYaml"].toString(), source);
        QCOMPARE(settings()["display"].toMap()["installationId"].toString(), "studio");
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-light.desk"));
        QTRY_VERIFY(!requests.isEmpty());
        for (const auto &event : requests) {
            QCOMPARE(event[0].toString(), "studio");
            QCOMPARE(event[1].toString(), "mqtt");
        }
        // Native widgets share the board but stay separate from the imported YAML.
        const auto lightId = b.property("addWidget").callWithInstance(b, {"HaLight"}).toString();
        QVERIFY(!lightId.isEmpty());
        QVERIFY(b.property("flushAutoSave").callWithInstance(b).toBool());
        QCOMPARE(settings()["lovelaceYaml"].toString(), source);
        begin("edit", {"views", 0, "sections", 0, "cards", 0});
        QTRY_VERIFY(editor->property("opened").toBool());
        QVERIFY(editor->property("visual").toBool());
        auto *field = visualChild(window->contentItem(), "lovelaceField-name");
        QVERIFY(field);
        field->setProperty("text", "Work light");
        QVERIFY(QMetaObject::invokeMethod(field, "textEdited"));
        QVERIFY2(apply(), qPrintable(editor->property("error").toString()));
        QVERIFY(b.property("flushAutoSave").callWithInstance(b).toBool());
        auto document = [&] { return backend.parseLovelaceYaml(settings()["lovelaceYaml"].toString())["document"].toMap(); };
        const auto cards = document()["views"].toList().first().toMap()["sections"].toList().first().toMap()["cards"].toList();
        QCOMPARE(cards.size(), 2);
        QCOMPARE(cards[0].toMap()["name"].toString(), "Work light");
        QCOMPARE(cards[0].toMap()["extra"].toString(), "001");
        QCOMPARE(cards[1].toMap()["type"].toString(), "custom:keep-me");
        QCOMPARE(cards[1].toMap()["data"].toList().size(), 3);
        const auto addFromBrowser = [&](const QVariantMap &site) {
            return b.property("addEntityWidget").callWithInstance(b, {scene.engine.toScriptValue(site),
                scene.engine.toScriptValue(QVariantMap{{"entity_id","sensor.heating"}})}).toString();
        };
        QVERIFY(addFromBrowser(flat).isEmpty());
        QVERIFY(!addFromBrowser(studio).isEmpty());
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.heating"));
        auto *dashboard = visualChild(board, "lovelaceDashboard");
        QVERIFY(dashboard);
        auto d = scene.engine.newQObject(dashboard);
        QVERIFY(d.property("navigate").callWithInstance(d, {"/lovelace/garden"}).toBool());
        // Camera groups in a nested tab should stay open after editing another card.
        QTRY_VERIFY(visualChild(board, "communityTab-5"));
        QVERIFY(QMetaObject::invokeMethod(visualChild(board, "communityTab-5"), "clicked"));
        QTRY_VERIFY(visualChild(board, "communityExpander"));
        QVERIFY(QMetaObject::invokeMethod(visualChild(board, "communityExpander"), "clicked"));
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.outside"));
        b.property("setViewZoom").callWithInstance(b, {1.5});
        b.property("panBy").callWithInstance(b, {42, 17});
        auto *garden = visualChild(board, "lovelaceViewGrid");
        QVERIFY(garden);
        const auto beforeAdd = garden->position();
        begin("append");
        QTRY_VERIFY(editor->property("opened").toBool());
        yaml->setProperty("text", "type: heading\nheading: Lights\n");
        QVERIFY2(apply(), qPrintable(editor->property("error").toString()));
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.outside"));
        QCOMPARE(board->property("dashboardView").toInt(), 1);
        QCOMPARE(visualChild(board, "lovelaceViewGrid"), garden);
        QCOMPARE(garden->position(), beforeAdd);
        QCOMPARE(garden->scale(), 1.5);
        begin("edit", {"views", 1, "cards", 0, "tabs", 5, "card", "cards", 0});
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *nested = visualChild(window->contentItem(), "lovelaceField-name");
        QVERIFY(nested);
        nested->setProperty("text", "Outside temperature");
        QVERIFY(QMetaObject::invokeMethod(nested, "textEdited"));
        QVERIFY2(apply(), qPrintable(editor->property("error").toString()));
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.outside"));
        QVERIFY(!visualChild(board, "lovelaceLeaf-sensor.first"));
        QCOMPARE(board->property("dashboardView").toInt(), 1);
        QCOMPARE(garden->position(), beforeAdd);
        QCOMPARE(garden->scale(), 1.5);
        QVERIFY(backend.saveSetting("profile.current", "default"));
        QTRY_VERIFY(!board->property("isDashboard").toBool());
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY(backend.flushPendingWrites());
        const auto path = dir.filePath("profiles/House.yaml");
        QString error;
        const auto profile = DesktopLayoutYaml::readLocalProfile(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto second = document()["views"].toList().at(1).toMap();
        QCOMPARE(second["cards"].toList().size(), 2);
        QCOMPARE(second["cards"].toList().last().toMap()["heading"].toString(), "Lights");
        const auto widgets = profile["widgets"].toArray();
        QCOMPARE(widgets.size(), 2);
        QCOMPARE(widgets[0].toObject()["kind"].toString(), "HaLovelace");
        QCOMPARE(widgets[0].toObject()["settings"].toObject()["lovelaceYaml"].toString(),
                 settings()["lovelaceYaml"].toString());
        QCOMPARE(widgets[1].toObject()["kind"].toString(), "HaLight");
        QCOMPARE(widgets[1].toObject()["idKey"].toString(), lightId);
        const auto shared = dir.filePath("house.whatdesktop");
        QCOMPARE(DesktopArchive::writeProfile(shared, profile), "");
        const auto imported = DesktopArchive::readProfile(shared, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto display = imported["widgets"].toArray().first().toObject()["settings"].toObject()["display"].toObject();
        QVERIFY(!display.contains("installationId"));
        QVERIFY(display["reviewRequired"].toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceFreeformCardUsesOnlyItsSelectedHome() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true},{"connected",true}},
                               QVariantMap{{"id","b"},{"enabled",true},{"connected",true}}}, "a");
        home.setRoute("a","one");
        home.setRoute("b","two");
        DesktopBackend backend(nullptr, dir.path(), &home);
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.object->setProperty("editMode", false);
        const QString yaml = "type: vertical-stack\ncards:\n  - type: entity\n    entity: switch.lamp\n";
        auto save = [&](const QString &installation) {
            return scene.call("saveLovelace", {"default","import","","",yaml,installation,""}).toString();
        };
        QVERIFY(!save("missing").isEmpty());
        QCOMPARE(scene.object->property("widgetCount").toInt(), 0);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QCOMPARE(save("b"), "");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-switch.lamp"));
        QTRY_VERIFY(!requests.isEmpty());
        QCOMPARE(requests.first()[0].toString(), "b");
        QVERIFY(scene.call("flushAutoSave").toBool());
        auto widgets = backend.loadProfile("default")["widgets"].toList();
        QCOMPARE(widgets.size(), 1);
        const auto widget = widgets.first().toMap();
        QCOMPARE(widget["kind"].toString(), "HaLovelace");
        QCOMPARE(widget["settings"].toMap()["lovelaceYaml"].toString(), yaml);
        QVERIFY(!scene.call("saveLovelace", {"default","card",widget["idKey"].toString(),"stale",yaml,"a",""}).toString().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceProtectedButtons_data() {
        QTest::addColumn<QString>("option");
        QTest::addColumn<QString>("expected");
        QTest::newRow("template") << QString("template: safe") << QString("inactive");
        QTest::newRow("press") << QString("press_action: {action: none}") << QString("inactive");
        QTest::newRow("release") << QString("icon_release_action: {action: toggle}") << QString("inactive");
        QTest::newRow("gesture-pin") << QString("hold_action: {action: toggle, protect: {type: pin}}") << QString("inactive");
        QTest::newRow("lock") << QString("lock: {enabled: true}") << QString("inactive");
        QTest::newRow("pin") << QString("protect: {type: pin}") << QString("inactive");
        QTest::newRow("card-confirm") << QString("confirmation: {text: 'Continue?'}") << QString("confirm");
        QTest::newRow("tap-confirm") << QString("tap_action: {action: toggle, confirmation: true}") << QString("confirm");
        QTest::newRow("none") << QString("tap_action: {action: none}") << QString("inactive");
        QTest::newRow("unlocked") << QString("lock: {enabled: false}") << QString("toggle");
    }

    void lovelaceProtectedButtons() {
        QFETCH(QString, option);
        QFETCH(QString, expected);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml("button_card_templates:\n  safe:\n    tap_action:\n"
            "      action: none\nviews:\n  - cards:\n      - type: custom:button-card\n"
            "        entity: switch.fixture\n        " + option + "\n");
        QVERIFY2(data["error"].toString().isEmpty(),qPrintable(data["error"].toString()));
        const auto views = backend.lovelaceViews(QJsonObject::fromVariantMap(data["document"].toMap()));
        const auto card = views.at(0).toObject()["cards"].toArray().at(0).toObject().toVariantMap();
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        auto *leaf = visualChild(scene.window.contentItem(),"lovelaceLeaf-switch.fixture");
        QVERIFY(leaf);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        const QVariantMap row{{"entity_id","switch.fixture"},{"domain","switch"},{"available",true},{"state","off"},
            {"actions",QVariantList{QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}}}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",sub["id"].toString()},
                            {"ok",true},{"rows",QVariantList{row}}});
        auto value = scene.engine.newQObject(leaf);
        QTRY_COMPARE(value.property("row").property("state").toString(),QString("off"));
        QVERIFY(!value.property("gesture").callWithInstance(value,{"tap_action"}).isError());
        QCOMPARE(value.property("confirmation").isObject(),expected == "confirm");
        if (expected == "confirm") {
            QVERIFY(requests.isEmpty());
            QVERIFY(!value.property("confirmGesture").callWithInstance(value).isError());
        }
        if (expected == "inactive") {
            QCoreApplication::processEvents();
            QVERIFY(requests.isEmpty());
        } else {
            QTRY_COMPARE(requests.size(),1);
            QCOMPARE(requests.first()[2].toJsonObject()["action"].toString(), QString("switch.toggle"));
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void largeLovelaceRequestsDropStaleResults() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy ready(&backend, &DesktopBackend::lovelaceParsed);
        const auto large = QString("type: markdown\ncontent: ") + QString(180000, 'x') + "\n";
        const auto first = backend.requestLovelaceYaml(large)["ticket"].toString();
        QVERIFY(!first.isEmpty());
        backend.cancelLovelaceYaml(first);
        const auto replacement = large + "title: Replacement\n";
        const auto next = backend.requestLovelaceYaml(replacement)["ticket"].toString();
        QVERIFY(!next.isEmpty() && next != first);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(),1,6000);
        QCOMPARE(ready.first().first().toString(),next);
        const auto parsed = ready.first()[1].toMap();
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        QCOMPARE(parsed["document"].toMap()["title"].toString(), QString("Replacement"));
        QCOMPARE(backend.requestLovelaceYaml(replacement),parsed);
        QCOMPARE(backend.parseLovelaceYaml(replacement),parsed);
        QCOMPARE(ready.size(),1);
        auto doc = QJsonObject::fromVariantMap(parsed["document"].toMap());
        doc.insert("title", "After edit");
        backend.cancelLovelaceYaml(backend.encodeLovelaceAsync(doc));
        const auto save = backend.encodeLovelaceAsync(doc);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(),2,6000);
        QCOMPARE(ready.last().first().toString(), save);
        auto saved = ready.last()[1].toMap();
        const auto yaml = saved.take("yaml").toString();
        QVERIFY(!yaml.isEmpty() && saved["error"].toString().isEmpty());
        QCOMPARE(saved["document"].toMap()["title"].toString(),QString("After edit"));
        QCOMPARE(backend.requestLovelaceYaml(yaml),saved);
    }

    void lovelaceGesturesRespectGrantsAndVisibility() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}},
                               QVariantMap{{"id","studio"},{"enabled",true}}}, "flat");
        home.setRoute("flat", "local");
        home.setRoute("studio", "mqtt");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap card{{"type","button"},{"entity","switch.kettle"},
            {"tap_action", QVariantMap{{"action","toggle"}}},
            {"hold_action", QVariantMap{{"action","perform-action"},{"perform_action","switch.turn_on"},
                {"target",QVariantMap{{"entity_id","switch.kettle"}}}}}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width", 260}, {"height", 150},
            {"board", QVariantMap{{"editing",false}}}, {"installationId","studio"},
            {"card", card}, {"live",true}, {"reviewRequired",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscribe = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(subscribe["op"].toString(), "subscribe");
        const QVariantMap row{{"entity_id","switch.kettle"},{"domain","switch"},{"available",true},{"state","off"},
            {"actions", QVariantList{QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}}}};
        home.receiveMessage("studio", "mqtt", {{"type","desktop_result"},{"id",subscribe["id"].toString()},
                            {"ok",true},{"rows",QVariantList{row}}});
        QTRY_COMPARE(scene.engine.newQObject(scene.object.get()).property("row").property("state").toString(), "off");
        scene.call("gesture", {"tap_action"});
        QVERIFY(requests.isEmpty());
        scene.object->setProperty("reviewRequired", false);
        scene.call("gesture", {"hold_action"}); // Service has no grant.
        QVERIFY(requests.isEmpty());
        scene.call("clearInteraction");
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, QPoint(100,70));
        QTRY_COMPARE(requests.size(), 1);
        const auto event = requests.takeFirst();
        QCOMPARE(event[0].toString(), "studio");
        QCOMPARE(event[1].toString(), "mqtt");
        const auto request = event[2].toJsonObject();
        QCOMPARE(request["op"].toString(), "action");
        QCOMPARE(request["action"].toString(), "switch.toggle");
        QCOMPARE(request["binding"].toObject()["entity_id"].toString(), "switch.kettle");
        home.receiveMessage("studio", "mqtt", {{"type","desktop_result"},{"id",request["id"].toString()},{"ok",true}});
        scene.object->setProperty("live", false);
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(home.watches_.isEmpty());
        for (const auto &message : requests) QVERIFY(message[2].toJsonObject()["op"] != "action");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceConfirmationFollowsCurrentGestureOnly() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","api");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap card{{"type","button"},{"entity","switch.bench"},
            {"tap_action", QVariantMap{{"action","toggle"},{"confirmation",true}}}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width", 320}, {"height", 240},
            {"board", QVariantMap{{"editing",false}}}, {"installationId","studio"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QVariantMap row{{"entity_id","switch.bench"},{"domain","switch"},{"available",true},{"state","off"},
            {"registry_id","first-switch"},
            {"actions",QVariantList{QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}}}};
        home.receiveMessage("studio","api",{{"type","desktop_result"},{"id",sub["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        auto button = [&]{ return visualChild(scene.window.contentItem(), "lovelaceConfirmGesture"); };
        QVERIFY(!button());
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(button() && button()->isVisible());
        QVERIFY(requests.isEmpty());
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        QTRY_VERIFY(!button());
        scene.call("confirmGesture");
        scene.object->setProperty("board", QVariantMap{{"editing",false}});
        scene.call("confirmGesture");
        QVERIFY(requests.isEmpty());
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(button() && button()->isVisible());
        // An updated state is still the same switch. Reusing its name for
        // another switch must not transfer the outstanding confirmation.
        auto publish = [&] {
            home.receiveMessage("studio","api",{{"type","desktop_states"},{"id",sub["id"].toString()},
                {"rows",QVariantList{row}}});
        };
        row["state"] = "on";
        publish();
        QVERIFY(button() && button()->isVisible());
        const auto actions = row["actions"];
        row["actions"] = QVariantList{QVariantMap{{"id","switch.turn_off"},{"label","Off"},{"fields",QVariantList{}}}};
        publish();
        row["actions"] = actions;
        publish();
        scene.call("confirmGesture");
        QVERIFY(requests.isEmpty());
        QVERIFY(!button());
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(button() && button()->isVisible());
        row["actions"] = QVariantList{};
        publish();
        row["actions"] = actions;
        publish();
        scene.call("confirmGesture");
        QVERIFY(requests.isEmpty());
        QVERIFY(!button());
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(button() && button()->isVisible());
        row["registry_id"] = "second-switch";
        publish();
        scene.call("confirmGesture");
        QVERIFY(requests.isEmpty());
        QVERIFY(!button());
        scene.call("gesture", {"tap_action"});
        QTRY_VERIFY(button() && button()->isVisible());
        QVERIFY(QMetaObject::invokeMethod(button(), "clicked"));
        QTRY_COMPARE(requests.size(), 1);
        const auto event = requests.first();
        QCOMPARE(event[0].toString(), "studio");
        QCOMPARE(event[2].toJsonObject()["action"].toString(), "switch.toggle");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceReplacementCancelsGesture_data() {
        QTest::addColumn<bool>("otherTarget");
        QTest::addColumn<bool>("regrant");
        QTest::addColumn<bool>("partial");
        QTest::newRow("held-press") << false << false << false;
        QTest::newRow("different-target") << true << false << false;
        QTest::newRow("held-through-regrant") << false << true << false;
        QTest::newRow("regrant-other-target") << true << true << false;
        QTest::newRow("held-through-partial-regrant") << false << true << true;
        QTest::newRow("partial-regrant-other-target") << true << true << true;
    }

    void lovelaceReplacementCancelsGesture() {
        QFETCH(bool, otherTarget);
        QFETCH(bool, regrant);
        QFETCH(bool, partial);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","api");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString target = otherTarget ? "switch.other" : "switch.bench";
        const auto handle = home.watch("studio", {{"entity_id",target}})["handle"].toString();
        QVERIFY(!handle.isEmpty());
        const QVariantMap tap{{"action","perform-action"},{"perform_action","switch.toggle"},
            {"target",QVariantMap{{"entity_id",target}}}};
        const QVariantMap card{{"type","button"},{"entity","switch.bench"},{"tap_action",tap}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width", 320}, {"height", 240},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto row = [](const QString &name, const QString &registry) {
            return QVariantMap{{"entity_id",name},{"registry_id",registry},{"domain","switch"},
                {"available",true},{"state","off"},{"actions",QVariantList{
                    QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}}}};
        };
        QVariantList initial{row(target, "first")};
        if (otherTarget) initial.append(row("switch.bench", "bench"));
        home.receiveMessage("studio","api",{{"type","desktop_result"},{"id",id},{"ok",true},{"rows",initial}});
        const QPoint point(30, 20);
        if (otherTarget) {
            scene.call("gesture", {"tap_action"});
            QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceConfirmGesture"));
        } else {
            QVERIFY(scene.object->property("reusable").toBool());
            QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
            QVERIFY(!scene.object->property("reusable").toBool());
        }
        if (regrant) {
            auto denied = row(target, "first");
            denied["actions"] = partial
                ? QVariantList{QVariantMap{{"id","switch.turn_off"},{"label","Off"},{"fields",QVariantList{}}}}
                : QVariantList{};
            home.receiveMessage("studio","api",{{"type","desktop_states"},{"id",id},
                {"rows",QVariantList{denied}}});
        }
        home.receiveMessage("studio","api",{{"type","desktop_states"},{"id",id},
            {"rows",QVariantList{row(target, regrant ? "first" : "replacement")}}});
        QCoreApplication::processEvents();
        if (otherTarget) {
            QVERIFY(!visualChild(scene.window.contentItem(), "lovelaceConfirmGesture"));
            scene.call("confirmGesture");
        } else {
            QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        }
        QVERIFY(requests.isEmpty());
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        if (otherTarget) {
            QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceConfirmGesture"));
            scene.call("confirmGesture");
        }
        QTRY_COMPARE(requests.size(), 1);
        const auto command = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(command["action"].toString(), QString("switch.toggle"));
        QCOMPARE(command["binding"].toObject()["entity_id"].toString(), target);
        home.unwatch(handle);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void nameBoundRequestsUseTheRenderedRegistryEntry() {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}},QVariantMap{{"id","b"},{"enabled",true}}});
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"entity_id","switch.bench"}};
        for (const QString &site : {QString("a"), QString("b")}) {
            home.setRoute(site, "route-" + site);
            home.receiveMessage(site,"route-" + site,{{"type","desktop_ready"},{"widget_templates",true}});
            QVERIFY(!home.watch(site, binding)["handle"].toString().isEmpty());
        }
        QTRY_COMPARE(requests.size(), 2);
        QHash<QString, QString> ids;
        const auto publish = [&](const QString &site, const QString &registry, const QString &type) {
            const QVariantMap row{{"entity_id","switch.bench"},{"registry_id",registry},
                                  {"domain","switch"},{"state","off"},{"available",true}};
            home.receiveMessage(site,"route-" + site,{{"type",type},{"ok",true},{"id",ids[site]},
                                 {"rows",QVariantList{row}}});
        };
        for (const auto &request : requests) {
            const QString site = request[0].toString();
            ids[site] = request[2].toJsonObject()["id"].toString();
            publish(site, "entry-" + site, "desktop_result");
        }
        requests.clear();
        home.act("a",binding,"switch.toggle",{});
        home.actWithTemplates("b",binding,"switch.toggle",{},{});
        QCOMPARE(requests.size(), 2);
        for (const auto &request : requests) {
            const auto frame = request[2].toJsonObject();
            QCOMPARE(frame["binding"].toObject(), QJsonObject::fromVariantMap(binding));
            QCOMPARE(frame["expected_registry_id"].toString(), "entry-" + request[0].toString());
        }
        requests.clear();
        // Detail dispatch is queued. Keep the identity from the request,
        // even if an update replaces the watched row before the next tick.
        home.detail("a",binding,"history",{});
        publish("a", "replacement", "desktop_states");
        QTRY_COMPARE(requests.size(), 1);
        const auto read = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(read["expected_registry_id"].toString(), QString("entry-a"));
        home.act("a",binding,"switch.toggle",{});
        QCOMPARE(requests.takeFirst()[2].toJsonObject()["expected_registry_id"].toString(), QString("replacement"));
        // An explicit registry binding already identifies the target.
        home.act("a",{{"entity_id","switch.bench"},{"registry_id","stable"}},"switch.toggle",{});
        const auto exact = requests.takeFirst()[2].toJsonObject();
        QVERIFY(!exact.contains("expected_registry_id"));
        QCOMPARE(exact["binding"].toObject()["registry_id"].toString(), QString("stable"));
        publish("b", "", "desktop_states");
        home.act("b",binding,"switch.toggle",{});
        const auto plain = requests.takeFirst()[2].toJsonObject();
        QVERIFY(plain["expected_registry_id"].isString());
        QVERIFY(plain["expected_registry_id"].toString().isEmpty());
    }

    void replacementCancelsAPressedWidgetControl() {
        QTemporaryDir directory;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, directory.path(), &home);
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}}});
        home.setRoute("a","api");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId","a"},{"entityId","switch.bench"},{"service","switch.toggle"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"definition",QVariantMap{{"kind","HaToggle"},{"body","controls/ToggleTile.qml"},{"control",true}}},
                      {"widgetSettings",QVariantMap{{"action",binding}}},{"board",QVariantMap{{"editing",false}}},
                      {"width",340},{"height",140},{"activeOnBoard",true}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto publish = [&](const QString &registry, const QString &type) {
            const QVariantMap row{{"entity_id","switch.bench"},{"registry_id",registry},{"domain","switch"},
                {"available",true},{"state","off"},{"actions",QVariantList{
                    QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}}}};
            home.receiveMessage("a","api",{{"type",type},{"ok",true},{"id",id},{"rows",QVariantList{row}}});
        };
        publish("first", "desktop_result");
        auto toggle = [&]{return visualChild(widget.window.contentItem(), "desktopToggleSwitch");};
        QTRY_VERIFY(toggle() && toggle()->isVisible() && toggle()->isEnabled() && toggle()->width()>0);
        const auto point = [&] { return toggle()->mapToScene(toggle()->boundingRect().center()).toPoint(); };
        const auto start = point();
        QTest::mousePress(&widget.window, Qt::LeftButton, Qt::NoModifier, start);
        QVERIFY(toggle()->property("pressed").toBool());
        publish("replacement","desktop_states");
        QCoreApplication::processEvents();
        QTest::mouseRelease(&widget.window, Qt::LeftButton, Qt::NoModifier, start);
        QVERIFY(requests.isEmpty());
        QTRY_VERIFY(toggle() && toggle()->isVisible() && toggle()->isEnabled());
        QTest::mouseClick(&widget.window, Qt::LeftButton, Qt::NoModifier, point());
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(requests.constFirst()[2].toJsonObject()["action"].toString(), QString("switch.toggle"));
        const auto action = requests.takeFirst()[2].toJsonObject();
        auto *status = visualChild(widget.window.contentItem(), "desktopEntityActionStatus");
        QVERIFY(status);
        const QString notice = "Device changed. Check the new target.";
        const auto reply = [&](const QJsonObject &frame, bool ok) {
            home.receiveMessage("a", "api", {{"type","desktop_result"},{"id",frame["id"].toString()},
                {"ok",ok},{"message","Feedback for previous switch"}});
        };
        // The replacement and the old action result can arrive in either order.
        publish("third","desktop_states");
        reply(action, true);
        QTRY_VERIFY(status->isVisible());
        QCOMPARE(status->property("text").toString(), notice);
        QTRY_VERIFY(toggle() && toggle()->isVisible() && toggle()->isEnabled());
        QTest::mouseClick(&widget.window, Qt::LeftButton, Qt::NoModifier, point());
        QTRY_COMPARE(requests.size(), 1);
        QVERIFY(status->property("text").toString() != notice);
        reply(requests.takeFirst()[2].toJsonObject(), false);
        QCOMPARE(status->property("text").toString(), QString("Feedback for previous switch"));
        publish("fourth","desktop_states");
        QCOMPARE(status->property("text").toString(), notice);
        publish("fourth","desktop_states");
        QCOMPARE(status->property("text").toString(), notice);
        QVERIFY(requests.isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void lovelaceFilterFollowsLiveReadingsAndReleasesWatches() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto yaml = QStringLiteral("type: entity-filter\nshow_empty: false\n"
            "conditions: [{condition: state, state: 'on'}]\n"
            "card: {type: glance, title: Active}\n"
            "entities:\n  - light.office\n  - entity: sensor.power\n"
            "    state_filter: [{operator: '>', value: 10}]\n");
        const auto data = backend.parseLovelaceYaml(yaml);
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 340}, {"card", data["document"]},
            {"board", QVariantMap{{"editing",false}}}, {"installationId","studio"}, {"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        auto deliver = [&](const QString &type, const QString &light, int power) {
            const QVariantList rows{QVariantMap{{"entity_id","light.office"},{"state",light},{"domain","light"}},
                                    QVariantMap{{"entity_id","sensor.power"},{"state",QString::number(power)},{"domain","sensor"}}};
            home.receiveMessage("studio", "route", {{"type",type},{"id",id},{"ok",true},{"rows",rows}});
        };
        deliver("desktop_result","off",10);
        QTRY_COMPARE(scene.object->property("implicitHeight").toDouble(), 0.);
        deliver("desktop_states","on",10);
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-light.office"));
        QTRY_VERIFY(scene.object->property("implicitHeight").toDouble() > 0.);
        QVERIFY(!visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.power"));
        deliver("desktop_states","off",11);
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.power"));
        QTRY_VERIFY(!visualChild(scene.window.contentItem(), "lovelaceLeaf-light.office"));
        deliver("desktop_states","off",0);
        QTRY_COMPARE(scene.object->property("implicitHeight").toDouble(), 0.);
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceTileGestureTargets_data() {
        QTest::addColumn<QString>("gesture");
        QTest::addColumn<bool>("icon");
        QTest::addColumn<QString>("overrideAction");
        QTest::addColumn<bool>("granted");
        QTest::addColumn<QString>("expected");
        for (const auto &gesture : {QString("tap_action"), QString("hold_action"), QString("double_tap_action")}) {
            QTest::newRow(qPrintable("card-" + gesture)) << gesture << false << QString() << true << QString("switch.turn_on");
            QTest::newRow(qPrintable("icon-" + gesture)) << gesture << true << QString() << true
                << (gesture == "tap_action" ? QString("switch.toggle") : QString());
            QTest::newRow(qPrintable("explicit-" + gesture)) << gesture << true << QString("toggle") << true << QString("switch.toggle");
            QTest::newRow(qPrintable("disabled-" + gesture)) << gesture << true << QString("none") << true << QString();
        }
        QTest::newRow("denied") << QString("tap_action") << true << QString() << false << QString();
    }

    void lovelaceTileGestureTargets() {
        QFETCH(QString, gesture);
        QFETCH(bool, icon);
        QFETCH(QString, overrideAction);
        QFETCH(bool, granted);
        QFETCH(QString, expected);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap card{{"type","tile"},{"entity","switch.lamp"},
            {gesture,QVariantMap{{"action","perform-action"},{"perform_action","switch.turn_on"},
                {"target",QVariantMap{{"entity_id","switch.lamp"}}}}}};
        if (!overrideAction.isEmpty()) card["icon_" + gesture] = QVariantMap{{"action", overrideAction}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",300},{"height",160},
            {"board",QVariantMap{{"editing",false}}},{"installationId","flat"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QVariantList actions{QVariantMap{{"id","switch.turn_on"},{"fields",QVariantList{}}}};
        if (granted) actions.append(QVariantMap{{"id","switch.toggle"},{"fields",QVariantList{}}});
        const QVariantMap row{{"entity_id","switch.lamp"},{"domain","switch"},{"state","on"},
                              {"available",true},{"actions",actions}};
        home.receiveMessage("flat", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                            {"ok",true},{"rows",QVariantList{row}}});
        auto *glyph = visualChild(scene.window.contentItem(), "lovelaceIcon");
        QVERIFY(glyph);
        QTRY_VERIFY(glyph->width() > 0 && glyph->isVisible());
        const auto centre = glyph->mapToScene(glyph->boundingRect().center());
        const auto pos = icon ? centre : QPointF(200, centre.y());
        if (gesture == "tap_action") {
            QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, pos.toPoint());
        } else {
            QVERIFY(!scene.call("gesture", {gesture,scene.engine.toScriptValue(pos)}).isError());
        }
        QCOMPARE(requests.size(), expected.isEmpty() ? 0 : 1);
        if (!expected.isEmpty()) {
            const auto action = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(action["op"].toString(), "action");
            QCOMPARE(action["action"].toString(), expected);
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceDashboardScriptGestures_data() {
        QTest::addColumn<QString>("service");
        QTest::addColumn<bool>("granted");
        QTest::addColumn<bool>("separate");
        QTest::addColumn<bool>("allowed");
        QTest::newRow("named") << QString("script.example") << true << false << true;
        QTest::newRow("run") << QString("script.turn_on") << true << false << true;
        QTest::newRow("run-separate") << QString("script.turn_on") << true << true << true;
        QTest::newRow("toggle") << QString("toggle") << true << false << true;
        QTest::newRow("no-toggle-grant") << QString("toggle") << false << false << false;
        QTest::newRow("no-run-grant") << QString("script.turn_on") << false << false << false;
        QTest::newRow("ambiguous-target") << QString("script.different") << true << false << false;
        QTest::newRow("unexpected-data") << QString("variables") << true << false << false;
        QTest::newRow("no-default-toggle") << QString("implicit") << true << false << false;
    }

    void lovelaceDashboardScriptGestures() {
        QFETCH(QString, service);
        QFETCH(bool, granted);
        QFETCH(bool, separate);
        QFETCH(bool, allowed);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString entity = "script.example";
        QVariantMap card{{"type","button"},{"_whatButton",true},{"name","Example"}};
        if (!separate) card["entity"] = entity;
        QVariantMap gesture{{"action","call-service"},{"service",service},{"target",QVariantMap{}}};
        if (service == "toggle") gesture = {{"action","toggle"}};
        else if (service != entity) gesture["target"] = QVariantMap{{"entity_id",entity}};
        if (service == "variables") {
            gesture["service"] = "script.turn_on";
            gesture["data"] = QVariantMap{{"variables",QVariantMap{{"ignore",true}}}};
        }
        if (separate) gesture["confirmation"] = QVariantMap{{"text","Start example?"}};
        if (service != "implicit") card["tap_action"] = gesture;
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",300},{"height",320},
            {"board",QVariantMap{{"editing",false}}},{"installationId","flat"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        if (separate) {
            QVERIFY(requests.isEmpty());
            scene.call("gesture", {"tap_action"});
            QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceConfirmGesture"));
        }
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(sub["op"].toString(),QString("subscribe"));
        QVariantList actions;
        if (granted) {
            for (const QString &id : {entity, QString("script.toggle")})
                actions.append(QVariantMap{{"id",id},{"confirm",false},{"fields",QVariantList{}}});
        }
        QVariantMap row{{"entity_id",entity},{"domain","script"},{"state","off"},{"available",true},{"actions",actions}};
        home.receiveMessage("flat", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                            {"ok",true},{"rows",QVariantList{row}}});
        QVERIFY(requests.isEmpty());
        if (separate) scene.call("confirmGesture");
        else scene.call("gesture", {"tap_action"});
        if (allowed) {
            QTRY_VERIFY(!requests.isEmpty());
            const auto request = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(request["op"].toString(),QString("action"));
            QCOMPARE(request["action"].toString(),service == "toggle" ? QString("script.toggle") : entity);
            QCOMPARE(request["binding"].toObject()["entity_id"].toString(),entity);
            QVERIFY(request["data"].toObject().isEmpty());
        }
        for (const auto &event : requests) QVERIFY(event[2].toJsonObject()["op"] != "action");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceActionMapping_data() {
        QTest::addColumn<QString>("service");
        QTest::addColumn<bool>("granted");
        QTest::addColumn<bool>("confirm");
        QTest::addColumn<int>("brightness");
        QTest::addColumn<int>("percent");
        for (const auto &service : {QString("switch.toggle"), QString("scene.turn_on"),
                                    QString("button.press"), QString("input_button.press")}) {
            QTest::newRow(qPrintable(service)) << service << true << false << -1 << -1;
            QTest::newRow(qPrintable(service + "-denied")) << service << false << false << -1 << -1;
            QTest::newRow(qPrintable(service + "-review")) << service << true << true << -1 << -1;
        }
        QTest::newRow("off") << QString("light.turn_on") << true << false << 0 << 0;
        QTest::newRow("minimum") << QString("light.turn_on") << true << false << 1 << 1;
        QTest::newRow("two") << QString("light.turn_on") << true << false << 2 << 1;
        QTest::newRow("maximum") << QString("light.turn_on") << true << false << 255 << 100;
        QTest::newRow("native") << QString("light.turn_on") << true << false << 1 << -1;
    }

    void lovelaceActionMapping() {
        QFETCH(QString, service);
        QFETCH(bool, granted);
        QFETCH(bool, confirm);
        QFETCH(int, brightness);
        QFETCH(int, percent);
        const auto domain = service.section('.',0,0);
        const auto entity = domain + ".example";
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap card{{"type","button"},{"entity",entity}};
        QVariantList fields;
        if (brightness >= 0) {
            card["tap_action"] = QVariantMap{{"action","perform-action"},{"perform_action",service},
                {"target",QVariantMap{{"entity_id",entity}}},{"data",QVariantMap{{"brightness",brightness}}}};
            fields.append(QVariantMap{{"name",percent < 0 ? "brightness" : "brightness_pct"},{"type","number"},
                                     {"min",0},{"max",percent < 0 ? 255 : 100}});
        } else if (!confirm) {
            card["tap_action"] = QVariantMap{{"action","toggle"}};
        }
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",300},{"height",320},
            {"board",QVariantMap{{"editing",false}}},{"installationId","flat"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QVariantList actions;
        if (granted) actions.append(QVariantMap{{"id",service},{"confirm",confirm},{"fields",fields}});
        const QVariantMap row{{"entity_id",entity},{"domain",domain},{"state","off"},{"available",true},{"actions",actions}};
        home.receiveMessage("flat", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                            {"ok",true},{"rows",QVariantList{row}}});
        QVERIFY(!scene.call("gesture", {"tap_action"}).isError());
        if (confirm) {
            const auto detail = scene.engine.newQObject(scene.object.get()).property("detailWidget");
            QVERIFY(detail.property("reviewing").toBool());
            QCOMPARE(detail.property("shownAction").property("id").toString(), service);
        }
        QCOMPARE(requests.size(), granted && !confirm ? 1 : 0);
        if (granted && !confirm) {
            const auto action = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(action["action"].toString(), service);
            if (brightness >= 0) {
                const QJsonObject expected = percent < 0 ? QJsonObject{{"brightness",brightness}}
                                                         : QJsonObject{{"brightness_pct",percent}};
                QCOMPARE(action["data"].toObject(), expected);
            }
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceEditorScroll_data() {
        QTest::addColumn<bool>("embedded");
        QTest::newRow("details") << false;
        QTest::newRow("inline") << true;
    }

    void lovelaceEditorScroll() {
        QFETCH(bool, embedded);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true}}});
        home.setRoute("flat", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap card{{"type","tile"},{"entity","input_text.note"}};
        if (embedded) card["features"] = QVariantList{QVariantMap{{"type","text-input"}}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",320},{"height",400},
            {"board",QVariantMap{{"editing",false}}},{"installationId","flat"},{"card",card},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto leaf = scene.engine.newQObject(scene.object.get());
        const auto editor = [&] { return leaf.property(embedded ? "inlineWidget" : "detailWidget"); };
        const QVariantMap field{{"name","value"},{"type","text"},{"required",true}};
        const QVariantMap grant{{"id","input_text.set_value"},{"fields",QVariantList{field}}};
        const QVariantMap row{{"entity_id","input_text.note"},{"domain","input_text"},{"state","existing"},
                              {"available",true},{"actions",QVariantList{grant}}};
        const auto connectRow = [&] {
            QTRY_VERIFY(!requests.isEmpty() && !requests.last()[2].toJsonObject()["bindings"].toArray().isEmpty());
            for (const auto &request : requests) QCOMPARE(request[2].toJsonObject()["op"].toString(), "subscribe");
            const auto sub = requests.last()[2].toJsonObject();
            requests.clear();
            home.receiveMessage("flat", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                                {"ok",true},{"rows",QVariantList{row}}});
        };
        connectRow();
        if (!embedded) scene.call("gesture", {"tap_action"});
        QQuickItem *form = nullptr;
        QTRY_VERIFY((form = visualChild(scene.window.contentItem(), "desktopEntityInputFields")));
        auto fields = scene.engine.newQObject(form);
        fields.property("changed").callWithInstance(fields, {"value","draft"});
        const auto secret = scene.engine.toScriptValue(QVariantMap{{"fields",QVariantList{QVariantMap{{"name","pin"}}}}});
        editor().property("editInput").callWithInstance(editor(), {"hidden",secret,"pin","discard"});
        QCOMPARE(editor().property("inputDrafts").toVariant().toMap().size(), 1);
        QVERIFY(leaf.property("retainOffscreen").toBool());
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QTRY_VERIFY(!visualChild(scene.window.contentItem(), "desktopEntityInputFields"));
        QVERIFY(leaf.property("retainOffscreen").toBool());
        QVERIFY(!editor().property("canAct").toBool());
        scene.object->setProperty("live", true);
        connectRow();
        QTRY_VERIFY((form = visualChild(scene.window.contentItem(), "desktopEntityInputFields")));
        fields = scene.engine.newQObject(form);
        QCOMPARE(fields.property("values").property("value").toString(), "draft");
        auto *apply = visualChild(scene.window.contentItem(), "desktopApply-input_text.set_value");
        QVERIFY(apply && apply->isEnabled() && QMetaObject::invokeMethod(apply, "clicked"));
        QCOMPARE(requests.size(), 1);
        const auto action = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(action["data"].toObject()["value"].toString(), "draft");
        scene.object->setProperty("live", false);
        home.receiveMessage("flat", "route", {{"type","desktop_result"},{"id",action["id"].toString()},
                            {"ok",true},{"message","Saved"}});
        scene.object->setProperty("live", true);
        connectRow();
        QVERIFY(editor().property("inputDrafts").toVariant().toMap().isEmpty());
        QCOMPARE(editor().property("actionFeedback").toString(), "Saved");
        scene.object->setProperty("installationId", "other");
        QVERIFY(!leaf.property("retainOffscreen").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceVisibilityTracksSubjectsAndComparisons() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml(QStringLiteral(
            "type: conditional\nconditions:\n"
            "  - condition: state\n    entity_id: [switch.one, switch.two]\n    state: 'on'\n"
            "  - condition: state\n    entity: switch.one\n    state_not: switch.other\n"
            "  - condition: numeric_state\n    entity_id: sensor.temp\n"
            "    above: input_number.limit\n    below: '21.5'\n"
            "card: {type: markdown, content: Visible}\n"));
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 340}, {"card", data["document"]},
            {"board", QVariantMap{{"editing",false}}}, {"installationId","studio"}, {"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        QTRY_COMPARE(home.houses_["studio"].readings.size(), 5);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        auto deliver = [&](const QString &type, const QString &two, const QString &other, const QString &limit) {
            const QVariantList rows{
                QVariantMap{{"entity_id","switch.one"},{"state","on"},{"domain","switch"}},
                QVariantMap{{"entity_id","switch.two"},{"state",two},{"domain","switch"}},
                QVariantMap{{"entity_id","switch.other"},{"state",other},{"domain","switch"}},
                QVariantMap{{"entity_id","sensor.temp"},{"state","20"},{"domain","sensor"}},
                QVariantMap{{"entity_id","input_number.limit"},{"state",limit},{"domain","input_number"}}};
            home.receiveMessage("studio", "route", {{"type",type},{"id",id},{"ok",true},{"rows",rows}});
        };
        deliver("desktop_result","on","on","19");
        QTRY_VERIFY(!scene.object->property("matches").toBool());
        deliver("desktop_states","on","off","19");
        QTRY_VERIFY(scene.object->property("matches").toBool());
        deliver("desktop_states","on","off","20");
        QTRY_VERIFY(!scene.object->property("matches").toBool());
        deliver("desktop_states","on","off","18");
        QTRY_VERIFY(scene.object->property("matches").toBool());
        deliver("desktop_states","off","off","18");
        QTRY_VERIFY(!scene.object->property("matches").toBool());
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceRulesRejectMalformedAndMissingData() {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import "lovelace/LovelaceLayout.js" as Engine
            QtObject {
                function check() {
                    const states = new Map([["sensor.temp", {state:"20", attributes: {target:19}}],
                                            ["sensor.limit", {state:"19"}], ["sensor.other",{state:"21"}]])
                    const valid = [
                        {entity_id:["sensor.temp","sensor.other"], match:"any", state:"21"},
                        {entity_id:"sensor.temp", attribute:"target", state:["18","sensor.limit"]},
                        {condition:"numeric_state", entity_id:["sensor.temp","sensor.other"], above:"sensor.limit", below:22},
                        {condition:"numeric_state", entity:"sensor.temp", below:"sensor.other", above:"sensor.limit"}
                    ]
                    const invalid = [
                        {entity_id:"sensor.temp"}, {entity:"sensor.temp", state:[]},
                        {entity:"sensor.temp", state:"off", state_not:"on"},
                        {entity_id:["sensor.temp",null], state:"off"},
                        {entity:"sensor.temp", state:"sensor.missing"},
                        {entity:"sensor.temp", state_not:"sensor.missing"},
                        {condition:"numeric_state", entity:"sensor.temp"},
                        {condition:"numeric_state", entity:"sensor.temp", above:null},
                        {condition:"numeric_state", entity:"sensor.temp", below:"sensor.missing"},
                        {condition:"and", conditions:[]}, {condition:"screen", media_query:2}
                    ]
                    const filter = {type:"entity-filter", card:{type:"picture-glance"},
                        conditions:[{condition:"numeric_state",above:"sensor.limit"}],
                        entities:[{entity:"sensor.temp", visibility:[{entity_id:"sensor.other",state:"21"}]}]}
                    const entries = Engine.entries("picture", filter, [])
                    return entries.length === 2 && entries[1].card.visibility === undefined
                        && entries[1].conditions.length === 2 && Engine.conditionEntities(entries[1].conditions).length === 3
                        && valid.concat(entries[1].conditions).every(c => Engine.testCondition(c, states, 800, 600) === true)
                        && invalid.every(c => Engine.testCondition({condition:"not",conditions:[c]}, states, 800, 600) === null)
                }
            })", QUrl(WHAT_DESKTOP_QML_URL "RulesProbe.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        const auto probe = engine.newQObject(object.get());
        const auto result = probe.property("check").callWithInstance(probe);
        QVERIFY2(!result.isError() && result.toBool(), qPrintable(result.toString()));
    }

    void lovelaceHeadingBadgesForwardReadingsAndNavigation() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml(QStringLiteral(
            "type: heading\nheading: Garage\nbadges:\n"
            "  - type: entity\n    entity: sensor.badge\n    show_state: true\n"
            "    tap_action: {action: navigate, navigation_path: /lovelace/sensor}\n"
            "  - type: button\n    text: Details\n"
            "    tap_action: {action: navigate, navigation_path: /lovelace/details}\n"));
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width", 500}, {"card", data["document"]},
            {"board", QVariantMap{{"editing",false}}}, {"installationId","studio"}, {"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QSignalSpy nav(scene.object.get(), SIGNAL(navigate(QString)));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        const QVariantList rows{QVariantMap{{"entity_id","sensor.badge"},{"state","23"},{"domain","sensor"}}};
        home.receiveMessage("studio", "route", {{"type","desktop_result"},{"id",id},{"ok",true},{"rows",rows}});
        auto *sensor = visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.badge");
        QVERIFY(sensor);
        QTRY_COMPARE(sensor->property("stateText").toString(), QStringLiteral("23"));
        const QVariantMap hotspot{{"entity_id","sensor.badge"},{"state","60.34375"},{"unit","°C"},{"domain","sensor"}};
        home.receiveMessage("studio", "route", {{"type","desktop_states"},{"id",id},{"ok",true},
                                                {"rows",QVariantList{hotspot}}});
        QTRY_COMPARE(sensor->property("stateText").toString(), QLocale().toString(60.34, 'f', 2) + " °C");
        auto detailsButton = [](auto &&find, QQuickItem *item) -> QQuickItem * {
            if (item->objectName() == "lovelaceLeaf-" && item->property("title").toString() == "Details") return item;
            for (auto *child : item->childItems())
                if (auto *found = find(find, child)) return found;
            return nullptr;
        };
        QTRY_VERIFY(detailsButton(detailsButton, scene.window.contentItem()));
        for (auto *item : {sensor, detailsButton(detailsButton, scene.window.contentItem())}) {
            auto leaf = scene.engine.newQObject(item);
            const auto result = leaf.property("gesture").callWithInstance(leaf, {"tap_action"});
            QVERIFY2(!result.isError(), qPrintable(result.toString()));
        }
        QTRY_COMPARE(nav.size(), 2);
        QCOMPARE(nav.first()[0].toString(), QStringLiteral("/lovelace/sensor"));
        QCOMPARE(nav.last()[0].toString(), QStringLiteral("/lovelace/details"));
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceOfflineDraftAndSectionMigration() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto *board = visualChild(window->contentItem(), "widgetBoard");
        auto *editor = scene.object->findChild<QObject *>("lovelaceEditor");
        QVERIFY(board && editor);
        auto b = scene.engine.newQObject(board);
        auto begin = [&](const QString &mode) {
            b.property("openLovelace").callWithInstance(b, {mode, "", scene.engine.newArray()});
        };
        begin("import");
        QTRY_VERIFY(editor->property("opened").toBool());
        auto *yaml = visualChild(window->contentItem(), "lovelaceYaml");
        auto *path = visualChild(window->contentItem(), "lovelaceDashboardPath");
        auto *apply = visualChild(window->contentItem(), "lovelaceApply");
        auto *choice = visualChild(window->contentItem(), "lovelaceHome");
        QVERIFY(yaml && path && apply && choice);
        const QString source = "title: Draft\nviews:\n  - type: sections\n    cards:\n"
                               "      - type: tile\n        entity: light.desk\n        extra: '001'\n";
        yaml->setProperty("text", source);
        QTRY_VERIFY(path->isVisible());
        path->setProperty("text", "/dashboard-home/kitchen");
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QVERIFY(!editor->property("error").toString().isEmpty());
        QCOMPARE(backend.listProfiles().size(), 1);
        path->setProperty("text", "/dashboard-home");
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QTRY_VERIFY(board->property("isDashboard").toBool());
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-light.desk"));
        auto settings = [&] {
            return backend.loadProfile("Draft")["widgets"].toList().value(0).toMap().value("settings").toMap();
        };
        QVERIFY(settings()["display"].toMap()["reviewRequired"].toBool());
        QCOMPARE(settings()["lovelaceYaml"].toString(), source);
        begin("dashboard");
        QTRY_VERIFY(editor->property("opened").toBool());
        QCOMPARE(path->property("text").toString(), "dashboard-home");
        yaml->setProperty("text", QString(source).replace("title: Draft", "title: Edited"));
        QTRY_VERIFY(apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QTRY_VERIFY(!editor->property("visible").toBool());
        begin("append");
        QTRY_VERIFY(editor->property("opened").toBool());
        QCOMPARE(editor->property("mode").toString(), "append");
        yaml->setProperty("text", "type: tile\nentity: sensor.room\n");
        QTRY_VERIFY(apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QTRY_VERIFY(visualChild(board, "lovelaceLeaf-sensor.room"));
        QVERIFY(visualChild(board, "lovelaceLeaf-light.desk"));
        QVERIFY(b.property("flushAutoSave").callWithInstance(b).toBool());
        QVERIFY(backend.flushPendingWrites());
        QString error;
        const auto saved = DesktopLayoutYaml::readLocalProfile(dir.filePath("profiles/Draft.yaml"), error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto config = saved["widgets"].toArray().first().toObject()["settings"].toObject();
        QVERIFY(config["display"].toObject()["reviewRequired"].toBool());
        QCOMPARE(config["dashboardPath"].toString(), "dashboard-home");
        const auto doc = backend.parseLovelaceYaml(config["lovelaceYaml"].toString())["document"].toMap();
        QCOMPARE(doc["title"].toString(), "Edited");
        QVERIFY(!doc.contains("dashboardPath"));
        const auto view = doc["views"].toList().value(0).toMap();
        QVERIFY(!view.contains("cards"));
        const auto cards = view["sections"].toList().value(0).toMap()["cards"].toList();
        QCOMPARE(cards.size(), 2);
        QCOMPARE(cards[0].toMap()["extra"].toString(), "001");
        QCOMPARE(cards[1].toMap()["entity"].toString(), "sensor.room");
        home.setInstallations({QVariantMap{{"id","a"},{"name","Home"},{"enabled",true}}}, "a");
        home.setRoute("a", "local");
        begin("dashboard");
        QTRY_VERIFY(editor->property("opened").toBool());
        QVERIFY(editor->property("home").toString().isEmpty());
        QVERIFY(requests.isEmpty());
        QVERIFY(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 0)));
        QCOMPARE(editor->property("home").toString(), "a");
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QTRY_VERIFY(!requests.isEmpty());
        QVERIFY(b.property("flushAutoSave").callWithInstance(b).toBool());
        QCOMPARE(settings()["display"].toMap()["installationId"].toString(), "a");
        QVERIFY(!settings()["display"].toMap()["reviewRequired"].toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceLocalNavigationAndHistory() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto parsed = backend.parseLovelaceYaml(
            "views:\n"
            "  - {path: hidden, visible: false}\n"
            "  - {path: home}\n"
            "  - {path: first, subview: true}\n"
            "  - {path: second, subview: true}\n"
            "  - {path: private, visible: [{user: test}]}\n"
            "  - {path: shortcut, subview: true, back_path: /lovelace/home}\n");
        QVERIFY(parsed["error"].toString().isEmpty());
        Scene scene(backend, "lovelace/LovelaceDashboard.qml", {{"board", QVariantMap{}},
            {"width", 800}, {"height", 500}, {"document", parsed["document"]}, {"installationId",""}, {"live",false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto view = [&] { return scene.object->property("viewIndex").toInt(); };
        const auto go = [&](const QString &path) { return scene.call("navigate", {path}).toBool(); };
        QTRY_COMPARE(view(), 1);
        QVERIFY(!scene.call("tabVisible", {0}).toBool());
        QVERIFY(go("/lovelace/hidden"));
        scene.call("syncView");
        QCOMPARE(view(), 0);
        QVERIFY(!go("/lovelace/private"));
        QCOMPARE(view(), 0);
        scene.call("back");
        QCOMPARE(view(), 1);
        QVERIFY(go("/lovelace/first?edit=1"));
        QVERIFY(go("./second"));
        scene.call("back");
        QCOMPARE(view(), 2);
        scene.call("back");
        QCOMPARE(view(), 1);
        QVERIFY(go("first"));
        QVERIFY(go("/lovelace/shortcut"));
        scene.call("back");
        QCOMPARE(view(), 1);
        QVERIFY(!go("/other-panel/first"));
        QVERIFY(!go("/lovelace/wrong/first"));
        QVERIFY(!go("//external/first"));
        QCOMPARE(view(), 1);
        scene.object->setProperty("dashboardPath", "dashboard-home");
        QVERIFY(!go("/lovelace/first"));
        QVERIFY(go("/dashboard-home/second#details"));
        QCOMPARE(view(), 3);
        QVERIFY(go("/dashboard-home/"));
        QCOMPARE(view(), 1);
        QVERIFY(go("first"));
        QVERIFY(go("second"));
        const auto revised = backend.parseLovelaceYaml(
            "views:\n"
            "  - {path: other}\n"
            "  - {path: home}\n"
            "  - {path: second, subview: true}\n"
            "  - {path: unrelated, subview: true}\n");
        QVERIFY(scene.object->setProperty("document", revised["document"]));
        QTRY_COMPARE(view(), 2);
        scene.call("back");
        QCOMPARE(view(), 1);
        QVERIFY(go("second"));
        QVERIFY(go("other"));
        QVERIFY(go("second"));
        scene.call("back");
        QCOMPARE(view(), 0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceLargeFilterEditsStayBoundedAndKeepTheCurrentPage() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVariantList ids;
        for (int i = 0; i < 129; ++i) ids.append(QString("light.lab_%1").arg(i));
        const QVariantMap card{{"type","entity-filter"},{"entities",ids},{"state_filter",QVariantList{"on"}}};
        Scene scene(backend, "lovelace/LovelaceFilter.qml", {{"width",400},{"source",card},
            {"mode","entities"},{"editing",false},{"installationId","studio"},{"live",true},
            {"viewport",QVariantMap{{"width",400},{"height",500}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto offset = [&]{ return scene.object->property("offset").toInt(); };
        auto count = [&]{ return scene.object->property("entries").value<QJSValue>().property("length").toInt(); };
        QTRY_COMPARE(count(), 128);
        scene.call("nextPage");
        QCOMPARE(offset(), 128);
        QCOMPARE(count(), 1);
        scene.object->setProperty("editing", true);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY(offset() <= 128 && offset() + count() == 129);
        scene.object->setProperty("editing", false);
        QCOMPARE(offset(), 128);
        QCOMPARE(count(), 1);
        scene.call("previousPage");
        scene.object->setProperty("editing", true);
        QCOMPARE(offset(), 0);
        int covered = 0;
        while (covered < 129) {
            QCOMPARE(offset(), covered);
            QVERIFY(count() > 0 && count() <= 12);
            covered += count();
            scene.call("nextPage");
        }
        QCOMPARE(covered, 129);
        QCOMPARE(scene.object->property("source").toMap(), card);
        scene.object->setProperty("editing", false);
        QVERIFY(count() <= 128);
        QTRY_VERIFY(home.houses_["studio"].readings.size() <= 128);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceEditPreviewDoesNotSubscribeToNonmatches() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantList entries;
        for (int i = 0; i < 129; ++i) entries.append(QString("light.bench_%1").arg(i));
        const QVariantMap card{{"type","entity-filter"},{"entities",entries},{"state_filter",QVariantList{"on"}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",400},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto original = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(original["bindings"].toArray().size(), 128);
        const QVariantMap row{{"domain","light"},{"entity_id","light.bench_0"},
                              {"name","Living room private name"},{"state","on"},{"available",true}};
        home.receiveMessage("studio", "route", {{"type","desktop_result"},{"ok",true},
            {"id",original["id"].toString()},{"rows",QVariantList{row}}});
        auto leaf = [&] { return visualChild(scene.window.contentItem(), "lovelaceLeaf-light.bench_0"); };
        QTRY_VERIFY(leaf() && leaf()->property("title").toString() == "Living room private name");
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-light.bench_0"));
        QTRY_VERIFY(!requests.isEmpty());
        QCOMPARE(requests.takeLast()[2].toJsonObject()["bindings"].toArray().size(), 0);
        QVERIFY(home.watches_.isEmpty());
        // An edit preview represents the YAML definition, never a cached live row.
        QTRY_VERIFY(leaf() && !leaf()->property("interactive").toBool());
        QCOMPARE(leaf()->property("title").toString(), QString("light.bench_0"));
        QCOMPARE(leaf()->property("stateText").toString(), QStringLiteral("—"));
        scene.object->setProperty("board", QVariantMap{{"editing",false}});
        QTRY_COMPARE(home.houses_["studio"].readings.size(), 128);
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(requests.first()[2].toJsonObject()["bindings"].toArray().size(), 128);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceFilterKeepsVisualCostIndependentOfWatchCount() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}},
                               QVariantMap{{"id","workshop"},{"enabled",true}}});
        home.setRoute("studio","route-a");
        home.setRoute("workshop","route-b");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto card = [](int count) {
            QVariantList ids;
            for (int i = 0; i < count; ++i) ids.append(QString("light.lab_%1").arg(i));
            return QVariantMap{{"type","entity-filter"},{"entities",ids},{"state_filter",QVariantList{"on"}}};
        };
        Scene scene(backend, "lovelace/LovelaceFilter.qml", {{"width",400},{"source",card(1)},
            {"mode","entities"},{"editing",false},{"installationId","studio"},{"live",true},
            {"viewport",QVariantMap{{"width",400},{"height",500}}}});
        auto *filter = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY2(filter, qPrintable(scene.errors));
        QTRY_COMPARE(home.watches_.size(), 1);
        const auto baseItems = filter->childItems().size();
        filter->setProperty("source", card(128));
        QTRY_COMPARE(home.watches_.size(), 128);
        QTRY_VERIFY(!requests.isEmpty() && requests.last()[2].toJsonObject()["bindings"].toArray().size() == 128);
        const auto subscription = requests.last()[2].toJsonObject()["id"].toString();
        const QVariantMap row{{"entity_id","light.lab_0"},{"domain","light"},{"state","on"},{"available",true}};
        home.receiveMessage("studio","route-a",{{"type","desktop_result"},{"id",subscription},
            {"ok",true},{"rows",QVariantList{row}}});
        QTRY_VERIFY(filter->property("hasMatches").toBool());
        // A pending update for the old home must never make its way into B.
        home.receiveMessage("studio","route-a",{{"type","desktop_states"},{"id",subscription},
            {"rows",QVariantList{QVariantMap{{"entity_id","light.lab_1"},{"state","on"}}}}});
        filter->setProperty("installationId", "workshop");
        QVERIFY(!filter->property("hasMatches").toBool());
        QTRY_COMPARE(home.houses_["workshop"].readings.size(), 128);
        QCOMPARE(home.houses_["studio"].readings.size(), 0);
        QCOMPARE(home.watches_.size(), 128);
        QTRY_COMPARE(filter->property("matches").value<QJSValue>().property("length").toInt(), 128);
        QVERIFY(!filter->property("hasMatches").toBool());
        // Dependencies are data. Adding 127 more must not allocate 127 invisible items.
        QCOMPARE(filter->childItems().size(), baseItems);
        filter->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelacePlainFilterReusesOnlyIdleRows() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantList ids{"light.one","light.two","light.three"};
        const QVariantMap card{{"type","entity-filter"},{"entities",ids},{"state_filter",QVariantList{"on"}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",400},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.first()[2].toJsonObject()["id"].toString();
        auto deliver = [&](int mask, const QString &type = "desktop_states") {
            QVariantList rows;
            for (int i = 0; i < ids.size(); ++i)
                rows.append(QVariantMap{{"entity_id",ids[i]},{"domain","light"},{"name",QString("Room %1").arg(i)},
                                        {"state",(mask & (1 << i)) ? "on" : "off"},{"available",true}});
            home.receiveMessage("studio","route",{{"type",type},{"id",sub},{"ok",true},{"rows",rows}});
        };
        auto leaf = [&](int i) {
            return visualChild(scene.window.contentItem(), "lovelaceLeaf-" + ids[i].toString());
        };
        deliver(1, "desktop_result");
        QTRY_VERIFY(leaf(0) && leaf(0)->property("title").toString() == "Room 0");
        QPointer<QQuickItem> first(leaf(0));
        deliver(2);
        QTRY_VERIFY(leaf(1) && leaf(1)->property("title").toString() == "Room 1");
        QVERIFY(!leaf(0));
        QCOMPARE(leaf(1), first.data());
        // A metadata-only update keeps the same matches. The borrowed watch
        // must still refresh the visible row and must ignore its old entity.
        const QVariantList renamed{
            QVariantMap{{"entity_id","light.one"},{"domain","light"},{"name","Old"},{"state","off"}},
            QVariantMap{{"entity_id","light.two"},{"domain","light"},{"name","Updated"},{"state","on"}}};
        home.receiveMessage("studio","route",{{"type","desktop_states"},{"id",sub},{"rows",renamed}});
        QCOMPARE(leaf(1)->property("title").toString(), QString("Updated"));
        QCOMPARE(home.watches_.size(), ids.size());
        // Adding an earlier match must not close or transfer an open detail pane.
        const auto active = scene.engine.newQObject(leaf(1));
        active.property("gesture").callWithInstance(active, {"tap_action"});
        QTRY_COMPARE(leaf(1)->property("detailTarget").toString(), QString("light.two"));
        deliver(3);
        QTRY_VERIFY(leaf(0) && leaf(1));
        QCOMPARE(leaf(1), first.data());
        QCOMPARE(leaf(1)->property("detailTarget").toString(), QString("light.two"));
        QVERIFY(leaf(0)->property("detailTarget").toString().isEmpty());
        deliver(5);
        QTRY_VERIFY(leaf(2) && !leaf(1));
        QVERIFY(leaf(2) != first.data());
        QVERIFY(leaf(2)->property("detailTarget").toString().isEmpty());
        QTRY_VERIFY(leaf(0)->height() > 0 && leaf(0)->isVisible());
        const auto point = leaf(0)->mapToScene(QPointF(30, 20)).toPoint();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        QPointer<QQuickItem> pressed(leaf(0));
        deliver(6);
        QTRY_VERIFY(!leaf(0) && leaf(1));
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        QVERIFY(leaf(1) != pressed.data());
        QVERIFY(leaf(1)->property("detailTarget").toString().isEmpty());
        QQuickItem *tab = nullptr;
        for (auto *child : leaf(1)->findChildren<QQuickItem *>()) {
            if (child->activeFocusOnTab()) { tab = child; break; }
        }
        QVERIFY(tab);
        tab->forceActiveFocus();
        QTRY_VERIFY(tab->hasActiveFocus());
        QPointer<QQuickItem> focused(leaf(1));
        deliver(5);
        QTRY_VERIFY(leaf(0) && !leaf(1));
        QVERIFY(leaf(0) != focused.data());
        QTest::keyClick(&scene.window, Qt::Key_Return);
        QVERIFY(leaf(0)->property("detailTarget").toString().isEmpty());
        QCOMPARE(requests.size(), 1);
        // Editing can reuse an idle shell, never an active detail, its live
        // reading or its action target. The preview still includes nonmatches.
        const auto item = scene.engine.newQObject(leaf(2));
        item.property("gesture").callWithInstance(item, {"tap_action"});
        QTRY_COMPARE(leaf(2)->property("detailTarget").toString(), QString("light.three"));
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        QTRY_VERIFY(home.watches_.isEmpty());
        QTRY_VERIFY(leaf(0) && leaf(1) && leaf(2));
        for (int i = 0; i < ids.size(); ++i) {
            QCOMPARE(leaf(i)->property("title").toString(), ids[i].toString());
            QCOMPARE(leaf(i)->property("stateText").toString(), QStringLiteral("—"));
            QVERIFY(leaf(i)->property("detailTarget").toString().isEmpty());
            QVERIFY(!leaf(i)->property("interactive").toBool());
        }
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceFilterPreviewsAfterYieldingToOneRow() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QVariantMap card{{"type","entity-filter"},{"entities",QVariantList{"light.one","light.two"}},
                               {"state_filter",QVariantList{"on"}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",400},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *filter = visualChild(scene.window.contentItem(), "lovelaceFilter");
        QVERIFY(filter);
        auto page = scene.engine.newQObject(filter);
        page.property("yieldCapacity").callWithInstance(page, {"studio"});
        QTRY_COMPARE(filter->property("pageSize").toInt(), 1);
        QTRY_COMPARE(home.watches_.size(), 1);
        QTRY_COMPARE(filter->property("matches").value<QJSValue>().property("length").toInt(), 1);
        auto leaf = [&](const QString &name) { return visualChild(scene.window.contentItem(), "lovelaceLeaf-light." + name); };
        QVERIFY(!leaf("one"));
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        QTRY_VERIFY(home.watches_.isEmpty());
        QTRY_VERIFY(leaf("one") && !leaf("two"));
        page.property("nextPage").callWithInstance(page);
        QTRY_VERIFY(leaf("two") && !leaf("one"));
        scene.object->setProperty("board", QVariantMap{{"editing",false}});
        QTRY_COMPARE(home.watches_.size(), 1);
        QTRY_VERIFY(!leaf("one") && !leaf("two"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceAllMatchingRowsKeepOffscreenBodiesBounded() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantList entities, rows;
        for (int i = 0; i < 128; ++i) {
            const auto id = QString("light.room_%1").arg(i);
            entities.append(id);
            rows.append(QVariantMap{{"entity_id",id},{"domain","light"},{"name",QString("Room %1").arg(i)},
                                    {"state","on"},{"available",true}});
        }
        QVariantMap viewport{{"width",400},{"height",220},{"contentY",0}};
        const QVariantMap card{{"type","entity-filter"},{"entities",entities},{"state_filter",QVariantList{"on","off"}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",400},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true},{"viewport",viewport}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto original = requests.first()[2].toJsonObject();
        QCOMPARE(original["bindings"].toArray().size(), 128);
        home.receiveMessage("studio","route",{{"type","desktop_result"},{"id",original["id"].toString()},
            {"ok",true},{"rows",rows}});
        auto leaf = [&](int i) { return visualChild(scene.window.contentItem(), "lovelaceLeaf-" + entities[i].toString()); };
        auto bodies = [&] {
            int count = 0;
            for (int i = 0; i < entities.size(); ++i) if (leaf(i)) ++count;
            return count;
        };
        auto extent = [&] { return scene.object->property("implicitHeight").toInt(); };
        auto scroll = [&](int y) {
            viewport["contentY"] = y;
            scene.object->setProperty("viewport", viewport);
        };
        QTRY_VERIFY(leaf(0) && leaf(0)->property("title").toString() == "Room 0");
        QTRY_VERIFY(extent() > 128 * 40);
        const int full = extent();
        const int initialBodies = bodies();
        QVERIFY2(initialBodies < 16, qPrintable(QString("Loaded %1 rows in 220 pixels").arg(initialBodies)));
        scroll(full - 220);
        QTRY_VERIFY(leaf(127) && leaf(127)->property("title").toString() == "Room 127");
        QTRY_VERIFY(!leaf(0));
        QVERIFY(bodies() < 16);
        QCOMPARE(home.houses_["studio"].readings.size(), 128);
        auto last = scene.engine.newQObject(leaf(127));
        last.property("gesture").callWithInstance(last, {"tap_action"});
        QTRY_COMPARE(leaf(127)->property("detailTarget").toString(), QString("light.room_127"));
        scroll(0);
        QTRY_VERIFY(leaf(0) && leaf(0)->property("title").toString() == "Room 0");
        QVERIFY(leaf(127) && !leaf(127)->property("live").toBool());
        QCOMPARE(leaf(127)->property("detailTarget").toString(), QString("light.room_127"));
        QVERIFY(leaf(0)->property("detailTarget").toString().isEmpty());
        QCOMPARE(requests.size(), 1);
        scene.object->setProperty("live",false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceLiteralFilterKeepsDuplicatesAndMissingRowsSeparate() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantList ids{"sensor.missing","sensor.level","sensor.state","sensor.level","invalid"};
        const QVariantMap card{{"type","entity-filter"},{"entities",ids},
                               {"state_filter",QVariantList{12,"off","unknown","undefined"}}};
        Scene scene(backend, "lovelace/LovelaceFilter.qml", {{"width",400},{"source",card},
            {"mode","entities"},{"editing",false},{"installationId","studio"},{"live",true},
            {"viewport",QVariantMap{{"width",400},{"height",500}}}});
        auto *filter = scene.object.get();
        QVERIFY2(filter, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(home.watches_.size(), 3);
        const auto sub = requests.first()[2].toJsonObject()["id"].toString();
        const auto matches = [&] {
            return filter->property("matches").value<QJSValue>().toVariant().toList();
        };
        home.receiveMessage("studio","route",{{"type","desktop_result"},{"id",sub},{"ok",true},
            {"rows",QVariantList{QVariantMap{{"entity_id","sensor.level"},{"state",12}},
                                 QVariantMap{{"entity_id","sensor.state"},{"state","off"}}}}});
        QTRY_COMPARE(matches(), (QVariantList{false,true,true,true,false}));
        home.receiveMessage("studio","route",{{"type","desktop_states"},{"id",sub},
            {"rows",QVariantList{QVariantMap{{"entity_id","sensor.level"},{"state",QVariantList{12}}},
                                 QVariantMap{{"entity_id","sensor.state"},{"state","unknown"},{"available",false}}}}});
        QTRY_COMPARE(matches(), (QVariantList{false,false,true,false,false}));
        home.setConnection("studio",{{"clients",0}});
        QTRY_COMPARE(matches(), (QVariantList{false,false,false,false,false}));
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void staleRegistryCannotReplaceNamedReading_data() {
        QTest::addColumn<bool>("staleFirst");
        QTest::addColumn<bool>("legacy");
        QTest::newRow("old-companion-first") << true << true;
        QTest::newRow("old-companion-last") << false << true;
        QTest::newRow("registry-only-first") << true << false;
        QTest::newRow("registry-only-last") << false << false;
    }

    void staleRegistryCannotReplaceNamedReading() {
        QFETCH(bool, staleFirst);
        QFETCH(bool, legacy);
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        const QVariantMap named{{"entity_id","sensor.door"}};
        const QVariantMap pinned{{"entity_id","sensor.door"},{"registry_id","old-id"}};
        home.watch("home", named);
        home.watch("home", pinned);
        auto live = QVariantMap{{"entity_id","sensor.door"},{"registry_id","new-id"},{"domain","sensor"},
                                {"state","42"},{"available",true}};
        auto missing = QVariantMap{{"registry_id","old-id"},{"state","unavailable"},{"available",false}};
        if (legacy) missing.insert("entity_id","sensor.door");
        const QVariantList rows = staleFirst ? QVariantList{missing,live} : QVariantList{live,missing};
        home.acceptRows("home", {{"rows",rows}});
        QCOMPARE(home.state("home",named)["state"].toString(),QString("42"));
        QCOMPARE(home.state("home",named)["registry_id"].toString(),QString("new-id"));
        QVERIFY(!home.state("home",pinned)["available"].toBool());
        home.acceptRows("home", {{"rows",QVariantList{missing}}});
        QCOMPARE(home.state("home",named)["state"].toString(),QString("42"));
        live["state"] = "unavailable";
        live["available"] = false;
        home.acceptRows("home", {{"rows",QVariantList{live}}});
        QVERIFY(!home.state("home",named)["available"].toBool());
        QCOMPARE(home.state("home",named)["registry_id"].toString(),QString("new-id"));
        // An actual access revocation on the current identity must clear
        // both the reading and the metadata used by the history widget.
        live["state"] = "42";
        live["available"] = true;
        home.acceptRows("home", {{"rows",QVariantList{live}}});
        auto revoked = QVariantMap{{"entity_id","sensor.door"},{"state","unavailable"},{"available",false}};
        if (legacy) revoked.insert("registry_id","new-id");
        home.acceptRows("home", {{"rows",QVariantList{revoked}}});
        QVERIFY(!home.state("home",named)["available"].toBool());
        QVERIFY(!home.state("home",named).contains("domain"));
    }

    void filterStatesRespectWatchLifetimeAndHome() {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}},QVariantMap{{"id","b"},{"enabled",true}}});
        home.setRoute("a","first");
        home.setRoute("b","second");
        const QVariantMap binding{{"entity_id","sensor.same"},{"filter_watch",true}};
        const auto a = home.watch("a",binding)["handle"].toString();
        const auto b = home.watch("b",binding)["handle"].toString();
        const auto deliver = [&](const QString &house, const QVariant &value) {
            home.acceptRows(house, {{"rows",QVariantList{QVariantMap{{"entity_id","sensor.same"},
                {"state",value},{"local",true}}}}});
        };
        deliver("a", "private");
        deliver("b", 12);
        const QStringList handles{b,a,QString(),b};
        QCOMPARE(home.filterStates("b",handles), (QVariantList{12,QVariant{},QVariant{},12}));
        QCOMPARE(home.filterStates("a",{a}), QVariantList{"private"});
        QVERIFY(!home.state("a",binding).contains("local"));
        deliver("a", "unavailable");
        QVERIFY(!home.filterStates("a", {a}).first().isValid());
        QVariantMap offline{{"entity_id", "sensor.same"}, {"domain", "sensor"}, {"state", "unavailable"}};
        home.acceptRows("a", {{"rows", QVariantList{offline}}});
        QCOMPARE(home.filterStates("a", {a}), QVariantList{"unavailable"});
        offline["state_present"] = false;
        home.acceptRows("a", {{"rows", QVariantList{offline}}});
        QVERIFY(!home.filterStates("a", {a}).first().isValid());
        deliver("a", "private");
        home.setConnection("a",{{"clients",0}});
        QVERIFY(!home.filterStates("a",{a}).first().isValid());
        home.setConnection("a",{{"clients",1}});
        home.unwatch(a);
        const auto next = home.watch("a",binding)["handle"].toString();
        deliver("a","new");
        QCOMPARE(home.filterStates("a",{a,next}), (QVariantList{QVariant{},"new"}));
        home.setRoute("a",{});
        QVERIFY(!home.filterStates("a",{next}).first().isValid());
    }

    void lovelacePublishesOneFilterDecisionPerBatch() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantList ids, rows;
        for (int i = 0; i < 128; ++i) {
            const auto id = QString("light.lab_%1").arg(i);
            ids.append(id);
            rows.append(QVariantMap{{"entity_id",id},{"domain","light"},{"state","off"}});
        }
        const QVariantMap card{{"type","entity-filter"},{"entities",ids},{"state_filter",QVariantList{"on"}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",400},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *filter = visualChild(scene.window.contentItem(), "lovelaceFilter");
        QVERIFY(filter);
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.first()[2].toJsonObject();
        QCOMPARE(sub["bindings"].toArray().size(), 128);
        auto deliver = [&](const QString &type) {
            home.receiveMessage("studio", "route", {{"type",type},{"id",sub["id"].toString()},
                {"ok",true},{"rows",rows}});
        };
        QSignalSpy changes(&home, &DesktopHomeAssistant::readingsChanged);
        deliver("desktop_result");
        QCOMPARE(changes.size(), 1);
        QTRY_COMPARE(filter->property("matches").value<QJSValue>().property("length").toInt(), 128);
        QSignalSpy decisions(filter, SIGNAL(matchesChanged()));
        QVERIFY(decisions.isValid());
        for (int i = 0; i < rows.size(); ++i) {
            auto row = rows[i].toMap();
            row["attributes"] = QVariantMap{{"brightness",i}};
            if (i == 127) row["state"] = "on";
            rows[i] = row;
        }
        deliver("desktop_states");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-light.lab_127"));
        QCOMPARE(decisions.size(), 1);
        QCOMPARE(changes.size(), 2);
        QCOMPARE(requests.size(), 1);
        // The page already owns each live state. A visible plain row should
        // follow it without allocating a second handle on each change.
        QCOMPARE(home.watches_.size(), 128);
        // Coalesce a change that is superseded by revocation before the next turn.
        rows[127] = QVariantMap{{"entity_id","light.lab_127"},{"state","unavailable"},{"available",false}};
        deliver("desktop_states");
        scene.object->setProperty("live", false);
        QTRY_VERIFY(!filter->property("hasMatches").toBool());
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelacePagedFilterAndForegroundCapacity() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantList entities;
        for (int i = 1; i <= 129; ++i) entities.append(QString("light.room_%1").arg(i));
        QVariantMap card{{"type","entity-filter"},{"state_filter",QVariantList{"on"}},
                         {"entities",entities},{"show_empty",false}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",340},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *pager = visualChild(scene.window.contentItem(), "lovelaceFilter");
        QVERIFY(pager);
        const auto page = scene.engine.newQObject(pager);
        QTRY_COMPARE(home.watches_.size(), 128);
        QTRY_VERIFY(scene.object->property("implicitHeight").toDouble() > 0);
        QVERIFY(pager->property("paged").toBool());
        QVERIFY(!pager->property("incomplete").toBool());
        QTRY_VERIFY(!requests.isEmpty());
        const auto respond = [&](const QString &light) {
            const auto sub = requests.takeLast()[2].toJsonObject();
            QCOMPARE(sub["op"].toString(), "subscribe");
            QVariantList rows;
            for (const auto &ref : sub["bindings"].toArray()) {
                QVERIFY(!ref.toObject().contains("filter_watch"));
                const auto entity = ref.toObject()["entity_id"].toString();
                rows.append(QVariantMap{{"entity_id",entity},{"domain","light"},{"state",entity == light ? "on" : "off"}});
            }
            home.receiveMessage("studio", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                {"ok",true},{"rows",rows}});
        };
        respond("light.room_128");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-light.room_128"));
        page.property("nextPage").callWithInstance(page);
        QTRY_COMPARE(home.houses_["studio"].readings.size(), 1);
        QTRY_VERIFY(!requests.isEmpty());
        respond("light.room_129");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-light.room_129"));
        page.property("previousPage").callWithInstance(page);
        QTRY_COMPARE(home.houses_["studio"].readings.size(), 128);
        Scene feed(backend, "widgets/homeassistant/EntitySubscription.qml",
                   {{"bridge", QVariant::fromValue(&home)},{"watching",true},
                    {"binding",QVariantMap{{"installationId","studio"},{"entityId","sensor.outside"}}}});
        QVERIFY2(feed.object, qPrintable(feed.errors));
        QTRY_VERIFY(!feed.object->property("handle").toString().isEmpty());
        QVERIFY(pager->property("pageSize").toInt() < 128);
        QVERIFY(!pager->property("incomplete").toBool());
        scene.object->setProperty("live", false);
        QTRY_COMPARE(home.watches_.size(), 1);
        // With a foreground subscription already occupying a slot, show a
        // partial result, then recover as soon as the slot is free.
        page.property("reset").callWithInstance(page);
        scene.object->setProperty("live", true);
        QTRY_VERIFY(pager->property("incomplete").toBool());
        feed.object->setProperty("watching", false);
        QTRY_VERIFY(!pager->property("incomplete").toBool());
        QTRY_COMPARE(home.houses_["studio"].readings.size(), 128);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCameraUnloadedBeforeQueuedRefresh() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true},{"connected",true}}});
        home.setRoute("house","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml("type: picture-entity\nentity: camera.front\n"
            "visibility: [{entity: sensor.gate, state: 'on'}]\n");
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",360},{"height",540},{"card",data["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","house"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QVariantMap gate{{"entity_id","sensor.gate"},{"domain","sensor"},{"state","on"},{"available",true}};
        const QVariantMap feed{{"entity_id","camera.front"},{"domain","camera"},{"state","idle"},{"available",true}};
        auto subscribe = [&](const QVariantList &rows) {
            QTRY_VERIFY(!requests.isEmpty());
            const auto sub = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(sub["op"].toString(), "subscribe");
            home.receiveMessage("house", "route", {{"type","desktop_result"},{"id",sub["id"].toString()},
                {"ok",true},{"rows",rows},{"snapshot_complete",true}});
        };
        subscribe({gate});
        subscribe({gate,feed});
        QTRY_VERIFY(!requests.isEmpty());
        QCOMPARE(requests.takeFirst()[2].toJsonObject()["op"].toString(), "detail");
        const auto *loader = visualChild(scene.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera && camera->property("ready").toBool());
        QVERIFY(QMetaObject::invokeMethod(camera, "reset"));
        gate["state"] = "off";
        home.receiveMessage("house","route",{{"type","desktop_states"},{"id",home.houses_["house"].subscription},
            {"rows",QVariantList{gate}}});
        QVERIFY(!scene.object->property("matches").toBool());
        // Loader clears a subtree's context before the QObject is deleted.
        // Deliver posted refreshes inside that window, without deferred deletes.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(home.houses_["house"].detailQueue.isEmpty());
        QTRY_COMPARE(home.watches_.size(), 1);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCameraDimensions_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QVariant>("ratio");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<double>("proportion");
        QTest::addColumn<QString>("fit");
        const QString advanced = "custom:advanced-camera-card", picture = "picture-entity";
        QTest::newRow("tablet") << advanced << QVariant("16:9") << QString("static") << 9./16 << QString();
        QTest::newRow("frigate-default") << QString("custom:frigate-card") << QVariant()
            << QString("static") << 9./16 << QString();
        QTest::newRow("slash") << advanced << QVariant("4 / 3") << QString("static") << .75 << QString();
        QTest::newRow("dynamic") << advanced << QVariant("1:1") << QString("dynamic") << 0. << QString();
        QTest::newRow("unconstrained") << advanced << QVariant("4:3") << QString("unconstrained") << 0. << QString();
        QTest::newRow("cover") << picture << QVariant("16x9") << QString("cover") << 9./16 << QString("PreserveAspectCrop");
        QTest::newRow("percent") << QString("picture-glance") << QVariant("75%")
            << QString("contain") << .75 << QString("PreserveAspectFit");
        QTest::newRow("fill") << picture << QVariant(1.25) << QString("fill") << .8 << QString("Stretch");
        QTest::newRow("portrait") << picture << QVariant("9:16") << QString() << 16./9 << QString("PreserveAspectFit");
        QTest::newRow("wide") << picture << QVariant("12.5%") << QString() << .125 << QString("PreserveAspectFit");
        QTest::newRow("zero") << picture << QVariant("0:9") << QString("other") << 0. << QString("PreserveAspectFit");
        QTest::newRow("huge") << picture << QVariant("1:9000") << QString() << 0. << QString();
        QTest::newRow("scripts") << picture << QVariant("16:9; [[[]]]") << QString() << 0. << QString();
    }

    void lovelaceCameraDimensions()
    {
        QFETCH(QString,type);
        QFETCH(QVariant,ratio);
        QFETCH(QString,mode);
        QFETCH(double,proportion);
        QFETCH(QString,fit);
        const bool custom = type.startsWith("custom:");
        QVariantMap card{{"type",type}};
        if (custom) {
            card["cameras"] = QVariantList{QVariantMap{{"camera_entity","camera.front"}}};
            QVariantMap dimensions{{"aspect_ratio_mode",mode}};
            if (ratio.isValid()) dimensions["aspect_ratio"] = ratio;
            card["dimensions"] = dimensions;
        } else {
            card[type=="picture-glance" ? "camera_image" : "entity"] = "camera.front";
            card["aspect_ratio"] = ratio;
            card["fit_mode"] = mode;
        }
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
        home.setRoute("house","route");
        home.receiveMessage("house","route",{{"type","desktop_ready"},{"camera_stream",true}});
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",480},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","house"},{"live",false}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto child = [&](const char *id) { return visualChild(scene.window.contentItem(),id); };
        QTRY_VERIFY(child("lovelaceLeaf-camera.front"));
        auto *leaf = child("lovelaceLeaf-camera.front");
        QTRY_VERIFY(leaf->implicitHeight()>0 && leaf->width()>300);
        const double idleHeight = leaf->implicitHeight();
        QVERIFY(requests.isEmpty());
        QVERIFY(scene.object->setProperty("live",true));
        QTRY_COMPARE(requests.size(),1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        const QVariantMap row{{"entity_id","camera.front"},{"domain","camera"},{"state","idle"},{"available",true}};
        home.receiveMessage("house","route",{{"type","desktop_result"},{"id",sub["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        QTRY_VERIFY(child("cameraFrame") && child("cameraFrame")->width()>200);
        auto *frame = child("cameraFrame");
        QTRY_COMPARE(leaf->implicitHeight(),idleHeight);
        if (!fit.isEmpty()) {
            const auto property = frame->metaObject()->property(frame->metaObject()->indexOfProperty("fillMode"));
            QCOMPARE(QString::fromLatin1(property.enumerator().valueToKey(property.read(frame).toInt())),fit);
            QCOMPARE(frame->clip(),mode=="cover");
        }
        for (const int width : {480,640,360}) {
            QVERIFY(scene.object->setProperty("width",width));
            QTRY_VERIFY(leaf->width()<=width && leaf->width()>width-56);
            if (custom && proportion)
                QTRY_VERIFY(std::abs(leaf->implicitHeight()-leaf->width()*proportion)<=1.);
            else {
                // Vertical feeds can exceed the dashboard's height limit on
                // wide boards. Keep controls operable at the other extreme.
                const auto expected = [&] { return proportion ? qBound(80.,frame->width()*proportion,1080.) : 194.; };
                QTRY_VERIFY2(std::abs(frame->height()-expected())<=1.,
                    qPrintable(QString("at %1 wide, got %2 instead of %3")
                        .arg(frame->width()).arg(frame->height()).arg(expected())));
                if (proportion>1 && width==640) QCOMPARE(frame->height(),1080.);
                if (proportion==.125) QCOMPARE(frame->height(),80.);
            }
        }
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCameraPlaybackPolicy_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("live");
        QTest::addColumn<QVariant>("autoPlay");
        QTest::addColumn<bool>("manual");
        const auto add = [](const char *name, const QString &type, const QString &mode, bool live,
                            const QVariant &policy = {}, bool manual = false) {
            QTest::newRow(name) << type << mode << live << policy << manual;
        };
        const QString advanced = "custom:advanced-camera-card";
        add("omitted","picture-entity",{},false);
        add("automatic","picture-entity","auto",false);
        add("live","picture-entity","live",true);
        add("glance","picture-glance","auto",false);
        add("advanced-live",advanced,"live",true);
        add("advanced-image",advanced,"image",false);
        add("frigate-default","custom:frigate-card",{},true);
        add("tablet",advanced,"live",true,QVariantList{"selected","visible"});
        add("only-selected",advanced,"live",true,QVariantList{"selected"});
        add("only-visible",advanced,"live",true,QVariantList{"visible"});
        add("manual",advanced,"live",true,QVariantList{},true);
        add("malformed",advanced,"live",true,false,true);
        add("invalid-triggers",advanced,"live",true,QVariantList{"visible","invalid"},true);
        add("image-only",advanced,"image",false,QVariantList{});
    }

    void lovelaceCameraPlaybackPolicy() {
        QFETCH(QString, type);
        QFETCH(QString, mode);
        QFETCH(bool, live);
        QFETCH(QVariant, autoPlay);
        QFETCH(bool, manual);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
        home.setRoute("house","route");
        home.receiveMessage("house","route",{{"type","desktop_ready"},{"camera_stream",true}});
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        QVariantMap card{{"type",type}};
        if (type.startsWith("custom:")) {
            card["cameras"] = QVariantList{QVariantMap{{"camera_entity","camera.front"}}};
            if (!mode.isEmpty()) card["view"] = QVariantMap{{"default",mode}};
            if (autoPlay.isValid()) card["live"] = QVariantMap{{"auto_play",autoPlay}};
            card["status_bar"] = QVariantMap{{"style","none"},{"position","bottom"}};
        } else {
            card[type == "picture-glance" ? "camera_image" : "entity"] = "camera.front";
            if (!mode.isEmpty()) card["camera_view"] = mode;
        }
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",360},{"height",540},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","house"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(sub["op"].toString(),"subscribe");
        const QVariantMap row{{"entity_id","camera.front"},{"domain","camera"},{"state","idle"},{"available",true}};
        home.receiveMessage("house","route",{{"type","desktop_result"},{"id",sub["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        if (!manual) {
            QTRY_COMPARE(requests.size(),1);
            const auto first = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(first["op"].toString(), live ? "camera_open" : "detail");
            if (live) QCOMPARE(first["fps"].toInt(),24);
            else QCOMPARE(first["kind"].toString(),"camera");
        }
        const auto *loader = visualChild(scene.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        const auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        QCOMPARE(camera->property("previewFps").toInt(), live ? 24 : 1);
        QCOMPARE(camera->property("waitingForPlay").toBool(),manual);
        const bool advanced = type == "custom:advanced-camera-card" || type == "custom:frigate-card";
        QCOMPARE(camera->property("badgeStyle").toString(), advanced ? "none" : "overlay");
        QCOMPARE(camera->property("badgeAtBottom").toBool(),advanced);
        if (manual) QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelacePicturePreviewAndDetails_data() {
        QTest::addColumn<QString>("primary");
        QTest::addColumn<QString>("media");
        QTest::newRow("live camera") << QString("camera.front") << QString("camera.front");
        QTest::newRow("image") << QString("image.front") << QString("image.front");
        QTest::newRow("door status") << QString("binary_sensor.door") << QString("camera.front");
        QTest::newRow("gate control") << QString("switch.gate") << QString("camera.front");
        QTest::newRow("different camera") << QString("camera.rear") << QString("camera.front");
    }

    void lovelacePicturePreviewAndDetails() {
        QFETCH(QString, primary);
        QFETCH(QString, media);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
        home.setRoute("house","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap card{{"type","picture-entity"},{"entity",primary},{"camera_view","live"}};
        if (primary != media) card["camera_image"] = media;
        const bool control = primary.startsWith("switch.");
        if (control) card["hold_action"] = QVariantMap{{"action","toggle"}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",360},{"height",540},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","house"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(subscription["bindings"].toArray().size(), primary == media ? 1 : 2);
        const auto kind = media.section('.',0,0);
        QVariantList rows{QVariantMap{{"entity_id",media},{"registry_id","picture-id"},{"domain",kind},
            {"name","Front"},{"state","idle"},{"available",true}}};
        if (primary != media) {
            QVariantMap row{{"entity_id",primary},{"registry_id","primary-id"},{"domain",primary.section('.',0,0)},
                {"name","Door"},{"state","on"},{"available",true}};
            if (control) row["actions"] = QVariantList{QVariantMap{{"id","switch.toggle"},{"label","Toggle"},{"fields",QVariantList{}}}};
            rows.append(row);
        }
        home.receiveMessage("house","route",{{"type","desktop_result"},{"id",subscription["id"].toString()},
                            {"ok",true},{"rows",rows}});
        QTRY_COMPARE(requests.size(), 1);
        const auto preview = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(preview["kind"].toString(), kind);
        QCOMPARE(preview["binding"].toObject()["entity_id"].toString(), media);
        QCOMPARE(preview["expected_registry_id"].toString(), "picture-id");
        auto *loader = visualChild(scene.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        QPointer<QObject> camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        QCOMPARE(camera->property("intervalMs").toInt(), kind == "camera" ? 67 : 60000);
        QCOMPARE(scene.object->property("title").toString(), primary == media ? "Front" : "Door");
        if (primary != media) QCOMPARE(scene.object->property("stateText").toString(), "on");

        // Leave the frame request unanswered. More Info must not create another
        // preview for that source, but a different target can have its own.
        QVERIFY(!scene.call("gesture", {"tap_action"}).isError());
        QCOMPARE(scene.object->property("detailTarget").toString(), primary);
        const auto detail = scene.engine.newQObject(scene.object.get()).property("detailWidget");
        QCOMPARE(detail.property("actionBinding").property("entityId").toString(), primary);
        if (primary != media && primary.startsWith("camera.")) {
            QTRY_COMPARE(requests.size(), 1);
            const auto other = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(other["binding"].toObject()["entity_id"].toString(), primary);
            QCOMPARE(other["expected_registry_id"].toString(), "primary-id");
        } else {
            QVERIFY(detail.property("detailBody").toString().isEmpty());
            QCOMPARE(detail.property("bodyPath").toString(), control ? "controls/EntityControls.qml" : "readings/EntityStateTile.qml");
            QVERIFY(requests.isEmpty());
            QVERIFY(home.houses_["house"].detailQueue.isEmpty());
        }
        QVERIFY(!scene.call("gesture", {"tap_action"}).isError());
        QVERIFY(scene.object->property("detailTarget").toString().isEmpty());
        QVERIFY(camera);
        QCOMPARE(camera->property("pending").toString(), preview["id"].toString());
        if (control) {
            QVERIFY(!scene.call("gesture", {"hold_action"}).isError());
            QCOMPARE(requests.size(), 1);
            const auto action = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(action["action"].toString(), "switch.toggle");
            QCOMPARE(action["binding"].toObject()["entity_id"].toString(), primary);
            QCOMPARE(action["expected_registry_id"].toString(), "primary-id");
        }
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceRejectsInvalidCameraSource() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
        home.setRoute("house","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        for (const auto *source : {"https://example.invalid/camera.jpg", "camera.front/foo", "sensor.front"}) {
            const QVariantMap card{{"type","picture-entity"},{"entity","binary_sensor.door"},{"camera_image",source}};
            Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width",360},{"height",540},{"card",card},
                {"board",QVariantMap{{"editing",false}}},{"installationId","house"},{"live",true}});
            QVERIFY2(scene.object, qPrintable(scene.errors));
            QVERIFY(!scene.object->property("warning").toString().isEmpty());
            QVERIFY(!visualChild(scene.window.contentItem(), "cameraFrame"));
            QCOMPARE(home.houses_["house"].readings.size(), 1);
            QVERIFY(home.houses_["house"].readings.contains("binary_sensor.door"));
            QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
        }
    }

    void lovelacePictureFilterLifetime_data() {
        QTest::addColumn<bool>("showEmpty");
        QTest::newRow("hide-when-empty") << false;
        QTest::newRow("keep-when-empty") << true;
    }

    void lovelacePictureFilterLifetime() {
        QFETCH(bool, showEmpty);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap card{{"type","entity-filter"},{"state_filter",QVariantList{"on"}},
                         {"entities",QVariantList{"switch.gate"}},{"show_empty",showEmpty},
                         {"card",QVariantMap{{"type","picture-glance"},{"camera_image","camera.front"}}}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",340},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(!requests.isEmpty());
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        const auto deliver = [&](const QString &type, const QString &state) {
            const QVariantList rows{QVariantMap{{"entity_id","switch.gate"},{"domain","switch"},{"state",state}}};
            home.receiveMessage("studio", "route", {{"type",type},{"id",id},{"ok",true},{"rows",rows}});
        };
        const auto camera = [&] { return home.houses_["studio"].readings.contains("camera.front"); };
        deliver("desktop_result", "off");
        QTRY_COMPARE(camera(), showEmpty);
        QTRY_COMPARE(scene.object->property("implicitHeight").toDouble() > 0, showEmpty);
        deliver("desktop_states", "on");
        QTRY_VERIFY(camera());
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "lovelaceLeaf-switch.gate"));
        deliver("desktop_states", "off");
        QTRY_COMPARE(camera(), showEmpty);
        QTRY_COMPARE(scene.object->property("implicitHeight").toDouble() > 0, showEmpty);
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceSharedFilterPredicates() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVariantList rows, rules;
        for (int i = 0; i < 10; ++i) {
            rows.append(QString("light.room_%1").arg(i));
            rules.append(QVariantMap{{"condition","state"},{"entity_id",QString("switch.check_%1").arg(i)},{"state","on"}});
        }
        rows.append(QVariantMap{{"entity","light.other"},{"state_filter",QVariantList{"off"}}});
        QVariantMap card{{"type","entity-filter"},{"conditions",rules},{"entities",rows},{"show_empty",false}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",340},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *filter = visualChild(scene.window.contentItem(), "lovelaceFilter");
        QVERIFY(filter);
        const auto count = [&] { return scene.engine.newQObject(filter).property("dependencies").property("length").toInt(); };
        QCOMPARE(count(), 0);
        QVERIFY(home.watches_.isEmpty());
        scene.object->setProperty("live", true);
        QTRY_COMPARE(count(), 11);
        QTRY_COMPARE(home.watches_.size(), 11);
        QVERIFY(home.houses_["studio"].readings.contains("light.other"));
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        QTRY_COMPARE(count(), 0);
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceNestedCapacityNoticeRecovers() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QString handle;
        for (int i = 0; i < 128; ++i) {
            handle = home.watch("studio", {{"entity_id",QString("light.lamp_%1").arg(i)}})["handle"].toString();
            QVERIFY(!handle.isEmpty());
        }
        const auto data = backend.parseLovelaceYaml("type: vertical-stack\ncards:\n"
            "  - type: conditional\n    conditions: [{entity: switch.gate, state: 'on'}]\n"
            "    card: {type: entity, entity: sensor.garden}\n");
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",340},{"card",data["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("implicitHeight").toInt() > 0);
        QVERIFY(!visualChild(scene.window.contentItem(), "lovelaceLeaf-sensor.garden"));
        home.unwatch(handle);
        QTRY_VERIFY(home.houses_["studio"].readings.contains("switch.gate"));
        QTRY_COMPARE(scene.object->property("implicitHeight").toInt(), 0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceNestedVisibilitySurvivesScroll() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","studio"},{"enabled",true}}});
        home.setRoute("studio", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto data = backend.parseLovelaceYaml("type: vertical-stack\ncards:\n"
            "  - type: conditional\n    conditions: [{condition: state, entity: switch.gate, state: 'on'}]\n"
            "    card: {type: entity, entity: sensor.garden}\n");
        QVERIFY2(data["error"].toString().isEmpty(), qPrintable(data["error"].toString()));
        QVariantMap viewport{{"width",340},{"height",200},{"contentY",0}};
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",340},{"card",data["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","studio"},{"live",true},{"viewport",viewport}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(!requests.isEmpty());
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        const auto deliver = [&](const QString &type, const QString &state) {
            const QVariantList rows{QVariantMap{{"entity_id","switch.gate"},{"domain","switch"},{"state",state}}};
            home.receiveMessage("studio", "route", {{"type",type},{"id",id},{"ok",true},{"rows",rows}});
        };
        deliver("desktop_result", "on");
        const auto extent = [&] { return scene.object->property("implicitHeight").toInt(); };
        QTRY_VERIFY(extent() > 0);
        QTRY_COMPARE(home.watches_.size(), 2);
        const auto height = extent();
        viewport["contentY"] = 500;
        scene.object->setProperty("viewport", viewport);
        QTRY_COMPARE(home.watches_.size(), 1);
        QVERIFY(home.houses_["studio"].readings.contains("switch.gate"));
        QCoreApplication::processEvents();
        QCOMPARE(extent(), height);
        deliver("desktop_states","off");
        QTRY_COMPARE(extent(), 0);
        deliver("desktop_states","on");
        QTRY_COMPARE(extent(), height);
        viewport["contentY"] = 0;
        scene.object->setProperty("viewport", viewport);
        QTRY_COMPARE(home.watches_.size(), 2);
        QCOMPARE(extent(), height);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void yamlCoversWidgetCatalogue() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        for (const auto &item : backend.widgetCatalogue()) {
            const auto def = item.toMap();
            if (def.contains("page")) continue;
            const auto kind = def["kind"].toString();
            auto widget = profile("default", "card")["widgets"].toList().first().toMap();
            widget["kind"] = kind;
            widget["state"] = QVariantMap{{"collapsed", false}, {"expandedHeight", 300}};
            QString error;
            const auto yaml = backend.widgetYaml(widget);
            const auto doc = DesktopLayoutYaml::parse(yaml.toUtf8(), error);
            QVERIFY2(error.isEmpty(), qPrintable(kind + ": " + error));
            const auto settings = doc["settings"].toObject();
            QVERIFY2(settings.contains("icon") && settings.contains("iconColor"), qPrintable(kind));
            QCOMPARE(settings.contains("display"), def.contains("filter") || kind == "HaLovelace");
            QCOMPARE(settings.contains("lovelaceYaml"), kind == "HaLovelace");
            QCOMPARE(settings.contains("action"), kind == "HaPage" ||
                (def["control"].toBool() && kind != "HaEntity" && kind != "HaLight"));
            QCOMPARE(settings.contains("gaugeMin"), kind == "HaGauge");
            QCOMPARE(settings.contains("measuring"), kind == "Performance");
            QCOMPARE(settings.contains("panDurationMs"), def["navigation"].toBool());
            const auto parsed = backend.parseWidgetYaml(yaml);
            QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(kind + ": " + parsed["error"].toString()));
            QCOMPARE(QJsonObject::fromVariantMap(parsed["widget"].toMap()), QJsonObject::fromVariantMap(widget));
        }
    }

    void desktopPrefersVerifiedLocalSensorForItsHome() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("local.ini"), QSettings::IniFormat);
        const QVariantList homes{QVariantMap{{"id","first"},{"enabled",true}},
                                 QVariantMap{{"id","other"},{"enabled",true}}};
        const QVariantMap binding{{"registry_id","registry"},{"entity_id","sensor.original"}};
        const QVariantList samples{QVariantMap{{"id","hwinfo.cpu"},{"value",38.5},{"unit","C"},
                                               {"kind","number"},{"available",true}}};
        const QSet<QString> ids{"hwinfo.cpu"};
        DesktopHomeAssistant bridge;
        bridge.setLocalSource("this-pc", &settings);
        bridge.setInstallations(homes);
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        for (const auto &home : {QStringLiteral("first"), QStringLiteral("other")}) {
            bridge.setRoute(home, "route-" + home);
            QVERIFY(bridge.watch(home, binding).contains("handle"));
        }
        QVariantMap row{{"registry_id","registry"},{"entity_id","sensor.renamed"},{"domain","sensor"},
                        {"integration","what"},{"state","91"},{"unit","°F"},{"available",true},
                        {"local_reading_id","hwinfo.cpu"},{"local_pc","this-pc"}};
        const auto reply = [&](const QList<QVariant> &request, QVariantMap entity) {
            bridge.receiveMessage(request[0].toString(), request[1].toString(),
                                  {{"type","desktop_result"},{"ok",true},
                                   {"id",request[2].toJsonObject()["id"].toString()},
                                   {"rows",QVariantList{entity}}});
        };
        QTRY_COMPARE(requests.size(), 2);
        for (const auto &request : std::as_const(requests)) {
            auto entity = row;
            if (request[0] == "other") entity["local_pc"] = "another-pc";
            reply(request, entity);
        }
        requests.clear();
        QCOMPARE(bridge.localReadingIds(), ids);
        bridge.updateLocalReadings(ids, samples);
        const auto local = bridge.state("first", binding);
        QVERIFY(local["local"].toBool());
        QCOMPARE(local["state"].toString(), "38.5");
        QCOMPARE(local["unit"].toString(), QStringLiteral("°C"));
        QCOMPARE(bridge.state("other", binding)["state"].toString(), "91");
        QTRY_COMPARE(requests.size(), 1);
        auto request = requests.takeFirst();
        QCOMPARE(request[0].toString(), "first");
        QVERIFY(request[2].toJsonObject()["bindings"].toArray().first().toObject()["prefer_local"].toBool());
        auto metadata = row;
        metadata.remove("state");
        reply(request, metadata);
        QCOMPARE(bridge.state("first", binding)["state"].toString(), "38.5");

        auto attribute = binding;
        attribute["remote_attributes"] = true;
        const auto handle = bridge.watch("first", attribute)["handle"].toString();
        QTRY_COMPARE(requests.size(), 1);
        request = requests.takeFirst();
        QVERIFY(!request[2].toJsonObject()["bindings"].toArray().first().toObject().contains("prefer_local"));
        reply(request, row);
        QCOMPARE(bridge.state("first", attribute)["state"].toString(), "91");
        QVERIFY(!bridge.state("first", attribute)["local"].toBool());
        bridge.unwatch(handle);
        bridge.updateLocalReadings(ids, {});
        QTRY_COMPARE(requests.size(), 1);
        request = requests.takeFirst();
        QVERIFY(!request[2].toJsonObject()["bindings"].toArray().first().toObject().contains("prefer_local"));
        reply(request, row);
        QCOMPARE(bridge.state("first", binding)["state"].toString(), "91");

        DesktopHomeAssistant offline;
        offline.setLocalSource("this-pc", &settings);
        offline.setInstallations(homes);
        const auto localHandle = offline.watch("first", binding)["handle"].toString();
        offline.watch("other", binding);
        QCOMPARE(offline.localReadingIds(), ids);
        offline.updateLocalReadings(ids, samples);
        QVERIFY(offline.state("first", binding)["local"].toBool());
        QCOMPARE(offline.filterStates("first",{localHandle}), QVariantList{"38.5"});
        QVERIFY(!offline.state("other", binding)["available"].toBool());
        // A native combined graph can still show a verified live PC value
        // while offline. Recorder history requires a separate, online grant.
        QSignalSpy offlineRequests(&offline, &DesktopHomeAssistant::request);
        DesktopBackend backend(nullptr, dir.path(), &offline);
        const QVariantMap display{{"installationId","first"},{"entityId","sensor.original"},{"registryId","registry"}};
        Scene view(backend, "widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",400},{"height",224},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",QVariantMap{{"hours_to_show",1}}}}}});
        QVERIFY2(view.object, qPrintable(view.errors));
        const auto label = [&] { return visualChild(view.window.contentItem(), "graphState-0"); };
        QTRY_VERIFY(label());
        QTRY_COMPARE(label()->property("text").toString(), QLocale().toString(38.5, 'f', 1) + " °C");
        QVERIFY(!view.object->property("historyAccessible").toBool());
        QVERIFY(offlineRequests.isEmpty());
        // Disabling an already offline home must invalidate the saved local
        // association as well as the in-memory sample. Only HA can verify it again.
        offline.setInstallations({QVariantMap{{"id","first"},{"enabled",false}}, homes.last()});
        offline.updateLocalReadings(ids, samples);
        offline.setInstallations(homes);
        QVERIFY(!offline.state("first", binding)["available"].toBool());
        QVERIFY(offline.localReadingIds().isEmpty());
        QVERIFY(!offline.filterStates("first",{localHandle}).first().isValid());
        QTRY_VERIFY(label() && label()->property("text").toString() == "—");
        QVERIFY(offlineRequests.isEmpty());
        QVERIFY2(view.warnings.isEmpty(),qPrintable(view.warnings.join('\n')));
        DesktopHomeAssistant disabledRestart;
        disabledRestart.setLocalSource("this-pc", &settings);
        disabledRestart.setInstallations(homes);
        disabledRestart.watch("first", binding);
        QVERIFY(disabledRestart.localReadingIds().isEmpty());
        offline.setRoute("first", "new-connection");
        QVERIFY(!offline.state("first", binding)["local"].toBool());

        row.remove("local_pc");
        row.remove("local_reading_id");
        bridge.receiveMessage("first", "route-first", {{"type","desktop_states"},
            {"id",request[2].toJsonObject()["id"].toString()}, {"rows",QVariantList{row}}});
        QVERIFY(bridge.localReadingIds().isEmpty());
        DesktopHomeAssistant restart;
        restart.setLocalSource("this-pc", &settings);
        restart.setInstallations(homes);
        restart.watch("first", binding);
        QVERIFY(restart.localReadingIds().isEmpty());
    }

    void incompleteSnapshotRecoversOnlyItsOwnHome() {
        DesktopHomeAssistant bridge;
        bridge.setInstallations({QVariantMap{{"id","a"},{"enabled",true}},
                                 QVariantMap{{"id","b"},{"enabled",true}}});
        QSignalSpy requests(&bridge,&DesktopHomeAssistant::request);
        const QVariantMap binding{{"entity_id","sensor.room"}};
        const QVariantMap other{{"entity_id","sensor.other"}};
        const auto reading = [](const QVariantMap &entity, const QString &value) {
            auto row = entity;
            row["state"] = value;
            row["available"] = true;
            row["domain"] = "sensor";
            return row;
        };
        for (const auto &home : {QString("a"),QString("b")}) {
            bridge.setRoute(home,home);
            QVERIFY(bridge.watch(home,binding).contains("handle"));
        }
        QTRY_COMPARE(requests.size(),2);
        for (const auto &event : std::as_const(requests)) {
            const auto home = event[0].toString();
            bridge.receiveMessage(home,home,{{"type","desktop_result"},{"ok",true},{"snapshot_complete",true},
                {"id",event[2].toJsonObject()["id"].toString()},{"rows",QVariantList{reading(binding,"20")}}});
        }
        requests.clear();
        QVERIFY(bridge.watch("a",other).contains("handle"));
        QTRY_COMPARE(requests.size(),1);
        const auto first = requests.takeFirst()[2].toJsonObject()["id"].toString();
        bridge.receiveMessage("a","a",{{"type","desktop_result"},{"ok",true},{"id",first},
            {"snapshot_complete",false},{"rows",QVariantList{reading(other,"19")}}});
        QCOMPARE(bridge.state("a",binding)["state"].toString(),"20");
        QVERIFY(bridge.snapshotDeadlines_.contains("a"));
        QVERIFY(bridge.deadlineTimer_.isActive());
        bridge.snapshotDeadlines_["a"] = QDeadlineTimer(0);
        QVERIFY(QMetaObject::invokeMethod(&bridge.deadlineTimer_,"timeout"));
        QVERIFY(!bridge.state("a",binding)["available"].toBool());
        QCOMPARE(bridge.state("a",other)["state"].toString(),"19");
        QCOMPARE(bridge.state("b",binding)["state"].toString(),"20");
        bridge.receiveMessage("a","a",{{"type","desktop_states"},{"id",first},
            {"snapshot_complete",true},{"rows",QVariantList{reading(binding,"stale")}}});
        QVERIFY(!bridge.state("a",binding)["available"].toBool());
        QTRY_COMPARE(requests.size(),1);
        const auto retry = requests.takeFirst();
        QCOMPARE(retry[0].toString(),"a");
        const auto message = retry[2].toJsonObject();
        QCOMPARE(message["op"].toString(),"subscribe");
        const auto id = message["id"].toString();
        QVERIFY(!id.isEmpty() && id != first);
        bridge.receiveMessage("a","a",{{"type","desktop_result"},{"ok",true},{"id",id},
            {"snapshot_complete",false},{"rows",QVariantList{reading(other,"23")}}});
        bridge.receiveMessage("a","a",{{"type","desktop_states"},{"id",id},
            {"snapshot_complete",true},{"rows",QVariantList{reading(binding,"22")}}});
        QCOMPARE(bridge.state("a",binding)["state"].toString(),"22");
        QVERIFY(bridge.snapshotDeadlines_.isEmpty());
        QVERIFY(!bridge.deadlineTimer_.isActive());
        QVERIFY(requests.isEmpty());
    }

    void multipartSubscriptionsPreserveLocalSamples_data() {
        QTest::addColumn<bool>("endMarker");
        QTest::newRow("current-integration") << true;
        QTest::newRow("legacy-integration") << false;
    }

    void multipartSubscriptionsPreserveLocalSamples() {
        QFETCH(bool, endMarker);
        DesktopHomeAssistant bridge;
        bridge.setLocalSource("pc", nullptr);
        bridge.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        bridge.setRoute("home", "route");
        QSignalSpy requests(&bridge, &DesktopHomeAssistant::request);
        const QVariantMap local{{"registry_id","reg"},{"entity_id","sensor.local"}};
        const QVariantMap remote{{"entity_id","sensor.remote"}};
        const auto handle = bridge.watch("home", local);
        const auto same = bridge.watch("home", local);
        const auto other = bridge.watch("home", remote);
        auto *localUpdates = handle["updates"].value<QObject *>();
        auto *remoteUpdates = other["updates"].value<QObject *>();
        QVERIFY(localUpdates && remoteUpdates && localUpdates != remoteUpdates);
        QCOMPARE(same["updates"].value<QObject *>(), localUpdates);
        QSignalSpy localChange(localUpdates, SIGNAL(changed()));
        QSignalSpy remoteChange(remoteUpdates, SIGNAL(changed()));
        QTRY_COMPARE(requests.size(), 1);
        QString id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto deliver = [&](const QString &type, QVariantList rows, bool complete) {
            QVariantMap data{{"id",id},{"type",type},{"ok",true},{"rows",rows}};
            if (endMarker) data.insert("snapshot_complete", complete);
            bridge.receiveMessage("home", "route", data);
        };
        QVariantMap localRow = local;
        localRow.insert({{"state","50"},{"domain","sensor"},{"integration","what"},
                         {"local_pc","pc"},{"local_reading_id","hwinfo.cpu"}});
        QVariantMap remoteRow = remote;
        remoteRow["state"] = "19";
        deliver("desktop_result", {remoteRow}, false);
        QCOMPARE(bridge.snapshotDeadlines_.contains("home"),endMarker);
        QCOMPARE(localChange.size(), 0);
        QCOMPARE(remoteChange.size(), 1);
        deliver("desktop_states", {localRow}, true);
        QVERIFY(bridge.snapshotDeadlines_.isEmpty());
        const QVariantList sample{QVariantMap{{"id","hwinfo.cpu"},{"available",true},{"value",42}}};
        bridge.updateLocalReadings({"hwinfo.cpu"}, sample);
        QTRY_COMPARE(requests.size(), 1);
        id = requests.takeFirst()[2].toJsonObject()["id"].toString();
        localChange.clear();
        remoteRow["state"] = "20";
        deliver("desktop_result", {remoteRow}, false);
        QCOMPARE(bridge.state("home", local)["state"].toString(), "42");
        QCOMPARE(localChange.size(), 0);
        localRow.remove("state"); // The PC asked HA for metadata only.
        deliver("desktop_states", {localRow}, true);
        bridge.updateLocalReadings({"hwinfo.cpu"}, sample);
        QCOMPARE(bridge.state("home", local)["state"].toString(), "42");
        QVERIFY(!bridge.flushTimer_.isActive());
        bridge.unwatch(handle["handle"].toString());
        localRow.remove("local_pc"); // An explicit revocation must still take effect.
        localRow["available"] = false;
        deliver("desktop_states", {localRow}, true);
        QVERIFY(!bridge.state("home", local)["available"].toBool());
        QVERIFY(bridge.localReadingIds().isEmpty());
    }

    void duplicateHomesKeepDistinctLabels() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QString first = "site-a123456", second = "site-b123456";
        const QVariantMap left{{"id",first},{"name","Home"},{"enabled",true}};
        const QVariantMap right{{"id",second},{"name","Home"},{"enabled",true}};
        const QVariantMap office{{"id","other"},{"name","Office"},{"enabled",true}};
        home.setInstallations({left, right, office}, first);
        auto label = [&](int index) { return home.installations().at(index).toMap()["displayName"].toString(); };
        const auto a = label(0), b = label(1);
        QVERIFY(a != b && a.contains("Home") && b.contains("Home"));
        QCOMPARE(label(2), "Office");
        QCOMPARE(home.installations().first().toMap()["name"].toString(), "Home");
        Scene picker(backend, "widgets/homeassistant/EntityPicker.qml", {{"bridge",QVariant::fromValue(&home)}});
        QVERIFY2(picker.object, qPrintable(picker.errors));
        auto *entityChoice = picker.object->findChild<QObject *>("desktopEntityInstallation");
        QVERIFY(entityChoice);
        QTRY_COMPARE(entityChoice->property("currentText").toString(), a);
        QVERIFY(QMetaObject::invokeMethod(entityChoice, "activated", Q_ARG(int, 1)));
        QCOMPARE(picker.object->property("installationId").toString(), second);
        QCOMPARE(entityChoice->property("currentText").toString(), b);
        Scene page(backend, "widgets/homeassistant/PageInspector.qml");
        QVERIFY2(page.object, qPrintable(page.errors));
        auto *pageChoice = page.object->findChild<QObject *>("desktopPageInstallation");
        QVERIFY(pageChoice);
        QCOMPARE(pageChoice->property("currentText").toString(), a);
        const QVariantMap binding{{"installationId",second},{"installationName","Home"}};
        auto layout = profile("Choices","clock");
        auto widget = layout["widgets"].toList().first().toMap();
        widget["settings"] = QVariantMap{{"templateHome",binding}};
        layout["widgets"] = QVariantList{widget};
        Scene editor(backend, "WidgetTemplateEditor.qml", {{"board",QVariantMap{{"selectedWidget",widget}}}});
        QVERIFY2(editor.object, qPrintable(editor.errors));
        auto *templateChoice = editor.object->findChild<QObject *>("desktopTemplateInstallation");
        QVERIFY(templateChoice);
        QCOMPARE(templateChoice->property("currentText").toString(), b);
        const auto file = dir.filePath("Choices.whatdesktop");
        QCOMPARE(DesktopArchive::writeProfile(file, QJsonObject::fromVariantMap(layout)), QString());
        Scene review(backend, "ProfileImportReview.qml");
        QVERIFY2(review.object, qPrintable(review.errors));
        review.object->setProperty("parent", QVariant::fromValue(review.window.contentItem()));
        backend.importProfile(file);
        QTRY_COMPARE(backend.importSources().size(), 1);
        auto *content = review.object->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        QQuickItem *destination = nullptr;
        QTRY_VERIFY((destination = visualChild(content, "desktopImportInstallation-home-1")));
        QVERIFY(QMetaObject::invokeMethod(destination, "activated", Q_ARG(int, 1)));
        QCOMPARE(destination->property("currentText").toString(), a);
        home.setRoute(second, "old");
        home.setRoute(second, {});
        home.setInstallations({office, right, left}, first);
        home.setRoute(second, "new");
        QCOMPARE(label(2), a);
        QCOMPARE(label(1), b);
        QCOMPARE(destination->property("currentText").toString(), a);
        QCOMPARE(entityChoice->property("currentText").toString(), b);
        QCOMPARE(templateChoice->property("currentText").toString(), b);
        backend.finishProfileImport(review.engine.newQObject(review.object.get()).property("destinations").toVariant().toMap());
        const auto saved = backend.loadProfile("Choices")["widgets"].toList().value(0).toMap();
        const auto mapped = saved["settings"].toMap()["templateHome"].toMap();
        QCOMPARE(mapped["installationId"].toString(), first);
        QCOMPARE(mapped["installationName"].toString(), "Home");
        for (const auto *scene : {&picker, &page, &editor, &review})
            QVERIFY2(scene->warnings.isEmpty(), qPrintable(scene->warnings.join('\n')));
    }

    void actionTemplateLimitAcrossEditors() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        home.receiveMessage("home", "route", {{"type","desktop_ready"},{"widget_templates",true}});
        const QString expression = "{{ states('sensor.level') }}";
        QVariantMap templates, literals;
        QStringList names;
        for (int i = 0; i < 24; ++i) {
            names.append(QString("field_%1").arg(i).leftJustified(64, 'x'));
            if (i < 16) templates.insert(names.last(), expression);
            else literals.insert(names.last(), "literal");
        }
        auto data = templates;
        data.insert(literals);
        const QVariantMap binding{{"installationId","home"},{"entityId","script.example"},{"service","script.example"},
                                  {"variant",names.join(',')}};
        auto invalid = QJsonObject::fromVariantMap(binding);
        invalid["variant"] = names.join(',') + ",extra";
        QVERIFY(!DesktopArchive::validWidgetBindings("HaButton", {{"action", invalid}}));
        invalid["variant"] = names.join(',');
        invalid["service"] = "script.turn_off";
        QVERIFY(!DesktopArchive::validWidgetBindings("HaButton", {{"action", invalid}}));
        auto yamlError = [&](const QVariantMap &values) {
            auto action = binding;
            action["data"] = values;
            QVariantMap widget{{"idKey","button"},{"kind","HaButton"},{"title","Script"},
                               {"posX",40},{"posY",40},{"w",320},{"h",300},
                               {"settings",QVariantMap{{"action",action}}}};
            return backend.parseWidgetYaml(backend.widgetYaml(widget))["error"].toString();
        };
        QCOMPARE(yamlError(data), QString());
        auto excessive = data;
        excessive[names[16]] = expression;
        QVERIFY(yamlError(excessive).contains("16 action templates"));
        Scene editor(backend, "widgets/homeassistant/ActionFields.qml",
                     {{"templateBridge", QVariant::fromValue(&home)}, {"values",data},
                      {"fields",QVariantList{QVariantMap{{"name",names[16]},{"type","text"}}}}});
        QVERIFY2(editor.object, qPrintable(editor.errors));
        auto *toggle = visualChild(editor.window.contentItem(), "desktopActionTemplate-" + names[16]);
        auto *budget = visualChild(editor.window.contentItem(), "desktopActionTemplateBudget");
        QVERIFY(toggle && budget);
        QVERIFY(!toggle->isEnabled());
        QVERIFY(budget->property("text").toString().contains("0 of 16"));
        data[names[0]] = "literal";
        editor.object->setProperty("values", data);
        QVERIFY(toggle->isEnabled());
        QVERIFY(budget->property("text").toString().contains("1 of 16"));
        QVERIFY2(editor.warnings.isEmpty(), qPrintable(editor.warnings.join('\n')));
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QSignalSpy results(&home, &DesktopHomeAssistant::result);
        auto over = templates;
        over.insert(names[16], expression);
        const QVariantMap wire{{"entity_id","script.example"}};
        const auto rejected = home.actWithTemplates("home", wire, "script.example", {}, over);
        QTRY_COMPARE(results.size(), 1);
        QCOMPARE(results.first()[0].toString(), rejected);
        QVERIFY(!results.first()[1].toBool());
        QVERIFY(results.first()[2].toMap()["message"].toString().contains("16 action templates"));
        QVERIFY(requests.isEmpty());
        home.actWithTemplates("home", wire, "script.example", literals, templates);
        QCOMPARE(requests.size(), 1);
        const auto sent = requests.first()[2].toJsonObject();
        QCOMPARE(sent["binding"].toObject()["entity_id"], QJsonValue("script.example"));
        QCOMPARE(sent["action"], QJsonValue("script.example"));
        QCOMPARE(sent["data"].toObject(), QJsonObject::fromVariantMap(literals));
        QCOMPARE(sent["templates"].toObject(), QJsonObject::fromVariantMap(templates));
    }

    void widgetTemplatesRenderWithoutOverwritingYaml() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QString installation = "home", route = "local", source = "{{ states('sensor.level') }}";
        home.setInstallations({QVariantMap{{"id", installation}, {"name", "Home"}, {"enabled", true}, {"connected", true}}});
        home.setRoute(installation, route);
        home.receiveMessage(installation, route, {{"type", "desktop_ready"}, {"widget_templates", true}});
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        scene.call("updateWidgetTitle", {id, source});
        const QVariantMap settings{{"caption", source}, {"templateHome", QVariantMap{{"installationId", installation}}}};
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(settings)});
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QTRY_VERIFY(!requests.isEmpty());
        const auto request = requests.last()[2].toJsonObject();
        QCOMPARE(request["bindings"].toArray().size(), 1);
        QCOMPARE(request["bindings"].toArray().first().toObject()["template"].toString(), source);
        const QJsonObject row{{"template_id", home.bindingKey({{"template", source}})}, {"available", true}, {"state", "19"}};
        home.receiveMessage(installation, route, QJsonObject{{"type", "desktop_result"}, {"id", request["id"]},
            {"ok", true}, {"rows", QJsonArray{row}}}.toVariantMap());
        QTRY_COMPARE(card->property("title").toString(), "19");
        QCOMPARE(card->property("caption").toString(), "19");
        const QString condition = "{{ is_state('switch.show', 'on') }}";
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"visible", condition}})});
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray().size(), 2);
        const auto sub = requests.last()[2].toJsonObject().value("id").toString();
        QJsonObject visibility{{"template_id", home.bindingKey({{"template", condition}})}, {"available", true}, {"state", "False"}};
        home.receiveMessage(installation, route, QJsonObject{{"type", "desktop_result"}, {"id", sub},
            {"ok", true}, {"rows", QJsonArray{row, visibility}}}.toVariantMap());
        QVERIFY(card->isVisible()); // Hidden widgets can still be selected in edit mode.
        scene.object->setProperty("editMode", false);
        QTRY_VERIFY(!card->isVisible());
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray(),
                     QJsonArray{QJsonObject({{"template", condition}})});
        visibility["state"] = "True";
        home.receiveMessage(installation, route, QJsonObject{{"type", "desktop_result"}, {"ok", true},
            {"id", requests.last()[2].toJsonObject()["id"]},
            {"rows", QJsonArray{visibility}}}.toVariantMap());
        QTRY_VERIFY(card->isVisible());
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray().size(), 2);
        home.receiveMessage(installation, route, QJsonObject{{"type", "desktop_result"}, {"ok", true},
            {"id", requests.last()[2].toJsonObject()["id"]}, {"rows", QJsonArray{row, visibility}}}.toVariantMap());
        QTRY_COMPARE(card->property("caption").toString(), "19");
        const QString captionOnly = "{{ states('sensor.caption') }}";
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"caption", captionOnly}})});
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray().size(), 3);
        card->setProperty("collapsed", true);
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray().size(), 2);
        QVERIFY(!requests.last()[2].toJsonObject()["bindings"].toArray().contains(QJsonObject{{"template", captionOnly}}));
        card->setProperty("collapsed", false);
        QTRY_COMPARE(requests.last()[2].toJsonObject()["bindings"].toArray().size(), 3);
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(settings)});
        scene.object->setProperty("editMode", true);
        QVERIFY(scene.call("selectedWidgetYaml").toString().contains(source));
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetTemplateEditor.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(editor.get());
        panel->setParentItem(scene.window.contentItem());
        auto *open = visualChild(panel, "openWidgetTemplates");
        QVERIFY(open && QMetaObject::invokeMethod(open, "clicked"));
        auto *preview = visualChild(panel, "widgetTemplatePreview");
        QVERIFY(preview);
        QTRY_VERIFY(preview->property("text").toString().contains("19"));
        auto *input = visualChild(panel, "widgetTemplateSource");
        auto *apply = visualChild(panel, "applyWidgetTemplate");
        QVERIFY(input && apply);
        input->setProperty("text", "Room temperature");
        QVERIFY(QMetaObject::invokeMethod(input, "textEdited"));
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QTRY_COMPARE(card->property("title").toString(), "Room temperature");
        QCOMPARE(card->property("caption").toString(), "19");
        const auto marker = scene.call("addWidget", {"HomeMarker"}).toString();
        scene.call("patchWidgetSettings", {marker, scene.engine.toScriptValue(QVariantMap{{"label", source},
            {"templateHome", QVariantMap{{"installationId", installation}}}})});
        auto *markerCard = visualChild(scene.window.contentItem(), "card-" + marker);
        QVERIFY(markerCard);
        QTRY_VERIFY(visualChild(markerCard, "homeShortcutLabel"));
        QTRY_COMPARE(visualChild(markerCard, "homeShortcutLabel")->property("text").toString(), "19");
        const auto link = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("patchWidgetSettings", {link, scene.engine.toScriptValue(QVariantMap{{"targetIdKey", id}})});
        scene.call("updateWidgetTitle", {id, source});
        auto *linkCard = visualChild(scene.window.contentItem(), "card-" + link);
        QVERIFY(linkCard);
        QTRY_COMPARE(linkCard->property("shortcutLabel").toString(), "19");
        const auto resolvedWidth = scene.call("measuredJumpWidth", {"19"}).toNumber();
        const auto layout = scene.call("getWidgetsSnapshot", {true}).toVariant().toList();
        for (const auto &entry : layout) {
            const auto widget = entry.toMap();
            if (widget["idKey"] == marker || widget["idKey"] == link)
                QCOMPARE(widget["w"].toDouble(), resolvedWidth);
        }
        scene.call("tidyLayout");
        QTRY_COMPARE(markerCard->width(), resolvedWidth);
        QTRY_COMPARE(linkCard->width(), resolvedWidth);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetInspectorYamlRoundTrip() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        QVERIFY(!id.isEmpty());
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({
            {"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize({320, 650});
        auto *yamlMode = visualChild(panel, "widgetYamlMode");
        auto *guiMode = visualChild(panel, "widgetGuiMode");
        QVERIFY(yamlMode && guiMode && QMetaObject::invokeMethod(yamlMode, "clicked"));
        QTRY_VERIFY(visualChild(panel, "widgetYamlText"));
        auto *field = visualChild(panel, "widgetYamlText");
        const auto initial = field->property("text").toString();
        QVERIFY(initial.contains("Performance"));
        auto pageOnly = initial;
        pageOnly.replace("subtype: \"Performance\"", "subtype: \"GridSettings\"");
        QVERIFY(!scene.call("applyWidgetYaml", {"default", id, initial, pageOnly}).toString().isEmpty());
        QCOMPARE(scene.call("selectedWidgetYaml").toString(), initial);
        field->setProperty("text", "location: [");
        const auto boardApi = scene.engine.newQObject(scene.object.get());
        QCOMPARE(boardApi.property("widgetYamlDrafts").property("size").toInt(), 1);
        QVERIFY(QMetaObject::invokeMethod(guiMode, "clicked"));
        QVERIFY(panel->property("yamlMode").toBool());
        auto *editor = visualChild(panel, "widgetYamlEditor");
        QVERIFY(editor && !editor->property("errorMessage").toString().isEmpty());
        QCOMPARE(scene.call("selectedWidgetYaml").toString(), initial);
        const auto other = scene.call("addWidget", {"Performance"}).toString();
        QTRY_VERIFY(field->property("text").toString().contains(other));
        scene.call("selectWidget", {id});
        QTRY_COMPARE(field->property("text").toString(), "location: [");
        scene.call("moveSelected", {200, 300});
        QVERIFY(QMetaObject::invokeMethod(guiMode, "clicked"));
        QVERIFY(editor->property("errorMessage").toString().contains("changed"));
        auto editorApi = scene.engine.newQObject(editor);
        editorApi.property("loadDraft").callWithInstance(editorApi, {true});
        QVERIFY(field->property("text").toString().contains("300"));
        const auto edit = QString("id: '%1'\nname: Desk monitor\ntype: desktop\nsubtype: Performance\n"
            "location: {x: 123, y: -45}\nsize: {width: 480, height: 350}\n"
            "state: {collapsed: true, expanded_height: 375}\nsettings: {icon: 'mdi:monitor'}").arg(id);
        field->setProperty("text", edit);
        QVERIFY(QMetaObject::invokeMethod(guiMode, "clicked"));
        QVERIFY2(!panel->property("yamlMode").toBool(), qPrintable(editor->property("errorMessage").toString()));
        QCOMPARE(scene.call("titleForWidgetId", {id}).toString(), "Desk monitor");
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card && card->property("collapsed").toBool());
        QCOMPARE(card->property("expandedHeight").toDouble(), 375.0);
        QCOMPARE(card->height(), card->property("headerHeight").toDouble());
        scene.call("updateWidgetTitle", {id, "From GUI"});
        QVERIFY(QMetaObject::invokeMethod(yamlMode, "clicked"));
        QTRY_VERIFY(visualChild(panel, "widgetYamlText"));
        field = visualChild(panel, "widgetYamlText");
        QVERIFY(field->property("text").toString().contains("From GUI"));
        auto revised = edit;
        revised.replace("desktop\nsubtype: Performance", "home_assistant\nsubtype: HaValue");
        revised.replace("{icon: 'mdi:monitor'}", "{}");
        field->setProperty("text", revised);
        auto *apply = visualChild(panel, "applyWidgetYaml");
        QVERIFY(apply && QMetaObject::invokeMethod(apply, "clicked"));
        QVERIFY2(editor->property("errorMessage").toString().isEmpty(), qPrintable(editor->property("errorMessage").toString()));
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), id);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reloaded(nullptr, dir.path());
        const auto saved = reloaded.loadProfile("default")["widgets"].toList().first().toMap();
        QCOMPARE(saved["kind"].toString(), "HaValue");
        QCOMPARE(saved["posX"].toInt(), 123);
        QCOMPARE(saved["posY"].toInt(), -45);
        QCOMPARE(saved["w"].toInt(), 480);
        QCOMPARE(saved["h"].toInt(), 350);
        QVERIFY(saved["settings"].toMap().isEmpty());
        const auto legacyPath = backend.widgetSettingsFile().toLocalFile();
        QSettings stale(legacyPath, QSettings::IniFormat);
        stale.setValue("WHAT Desktop/default/WidgetCard/" + id + "/collapsed", false);
        stale.sync();
        DesktopBackend again(nullptr, dir.path());
        Scene restored(again);
        auto *restoredCard = visualChild(restored.window.contentItem(), "card-" + id);
        QVERIFY(restoredCard && restoredCard->property("collapsed").toBool());
        QCOMPARE(restoredCard->property("expandedHeight").toDouble(), 375.0);
        // Reversing the animation must keep the saved full height.
        QVERIFY(QMetaObject::invokeMethod(restoredCard, "toggleCollapsed"));
        QVERIFY(QMetaObject::invokeMethod(restoredCard, "toggleCollapsed"));
        QCOMPARE(restoredCard->property("expandedHeight").toDouble(), 375.0);
        QVERIFY(QMetaObject::invokeMethod(restoredCard, "toggleCollapsed"));
        QTRY_COMPARE(restoredCard->height(), 375.0);
        QVERIFY(restored.call("flushAutoSave").toBool());
        QVERIFY(again.flushPendingWrites());
        QString archiveError;
        const auto exported = DesktopArchive::captureProfile(dir.path(), "default", archiveError);
        QVERIFY2(archiveError.isEmpty(), qPrintable(archiveError));
        QCOMPARE(exported["widgetState"].toObject()[id].toObject()["collapsed"], QJsonValue(false));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void performancePauseIsSharedByYamlAndTheButton() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "togglePerformanceMeasurement"));
        auto *toggle = visualChild(scene.window.contentItem(), "togglePerformanceMeasurement");
        QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
        const auto paused = scene.call("selectedWidgetYaml").toString();
        QVERIFY(paused.contains("measuring: false"));
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reloaded(nullptr, dir.path());
        Scene restored(reloaded);
        restored.call("selectWidget", {id});
        QCOMPARE(restored.call("selectedWidgetYaml").toString(), paused);
        QTRY_VERIFY(visualChild(restored.window.contentItem(), "togglePerformanceMeasurement"));
        toggle = visualChild(restored.window.contentItem(), "togglePerformanceMeasurement");
        QCOMPARE(toggle->property("text").toString(), "Resume");
        auto resume = paused;
        resume.replace("measuring: false", "measuring: true");
        QCOMPARE(restored.call("applyWidgetYaml", {"default", id, paused, resume}).toString(), QString());
        QTRY_COMPARE(toggle->property("text").toString(), "Pause");
    }

    void liveYamlShowsEachHomeWithoutChangingTheDraft() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVariantList homes;
        for (const auto &id : {"first", "second"})
            homes.append(QVariantMap{{"id", id}, {"name", id}, {"enabled", true}, {"connected", true}});
        home.setInstallations(homes);
        home.setRoute("first", "route-first");
        home.setRoute("second", "route-second");
        Scene scene(backend);
        const auto id = scene.call("addWidget", {"HaToggle"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        card->setProperty("collapsed", true);
        const QVariantMap display{{"installationId", "first"}, {"entityId", "switch.lamp"}};
        const QVariantMap action{{"installationId", "second"}, {"entityId", "switch.lamp"}, {"service", "switch.toggle"}};
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"display", display}, {"action", action}})});
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetYamlEditor.qml"));
        std::unique_ptr<QObject> editor(component.createWithInitialProperties({{"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(editor, qPrintable(component.errorString()));
        auto *item = qobject_cast<QQuickItem *>(editor.get());
        item->setParentItem(scene.window.contentItem());
        item->setSize({320, 650});
        auto *field = visualChild(item, "widgetYamlText");
        QVERIFY(field);
        const auto draft = field->property("text").toString() + "\n# unfinished edit";
        field->setProperty("text", draft);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        editor->setProperty("showLive", true);
        QTRY_COMPARE(requests.count(), 2);
        for (const auto &message : requests) {
            const auto installation = message[0].toString();
            const auto request = message[2].toJsonObject();
            QCOMPARE(request["op"].toString(), "subscribe");
            const auto row = QJsonObject{{"entity_id", "switch.lamp"}, {"state", installation + "-live"}, {"name", "Desk lamp"},
                                         {"attributes", QJsonObject{{"test_attr", 123}}}, {"actions", QJsonArray{}}};
            home.receiveMessage(installation, "route-" + installation, QJsonObject{{"type", "desktop_result"},
                {"ok", true}, {"id", request["id"]}, {"rows", QJsonArray{row}}}.toVariantMap());
        }
        auto *live = visualChild(item, "widgetLiveEntityData");
        QVERIFY(live && live->property("readOnly").toBool());
        QTRY_VERIFY(live->property("text").toString().contains("first-live"));
        QVERIFY(live->property("text").toString().contains("second-live"));
        QVERIFY(live->property("text").toString().contains("Desk lamp"));
        QVERIFY(live->property("text").toString().contains("test_attr"));
        QCOMPARE(field->property("text").toString(), draft);
        QVERIFY(!scene.call("selectedWidgetYaml").toString().contains("test_attr"));
        editor->setProperty("showLive", false);
        QTRY_VERIFY(!visualChild(item, "widgetLiveEntityData"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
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

    void selectionKeepsRejectedOutgoingEdits()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVERIFY(backend.saveProfile("A", profile("A", "a-card")));
        QVERIFY(backend.saveProfile("B", profile("B", "b-card")));
        QVERIFY(backend.saveSetting("profile.current", "A"));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QVERIFY(scene.object->setProperty("snapToGrid", false));
        scene.call("_persistCardMoved", {"a-card", 250, 180});
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store);
        store->readOnly_ = true;
        QVERIFY(!scene.call("selectProfile", {"B"}).toBool());
        QCOMPARE(scene.object->property("_autoSaveProfileName").toString(), "A");
        QCOMPARE(store->currentProfileName(), "A");
        store->readOnly_ = false;
        QVERIFY(scene.call("selectProfile", {"B"}).toBool());
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), "B");
        QVERIFY(backend.flushPendingWrites());
        QCOMPARE(backend.loadProfile("A")["widgets"].toList().first().toMap()["posX"].toInt(), 250);
    }

    void interactiveSelectionDoesNotWaitForDisk()
    {
        QTemporaryDir dir;
        {
            DesktopSettingsStore store(nullptr, dir.path());
            QVERIFY(store.saveProfile("A", profile("A", "one")));
            QVERIFY(store.saveProfile("B", profile("B", "two")));
            QVERIFY(store.saveProfile("C", profile("C", "three")));
            QVERIFY(store.save("profile.current", "A"));
            QVERIFY(store.save("ui.refresh", 125));
            QSemaphore release;
            std::atomic_bool timedOut = false;
            QMetaObject::invokeMethod(store.writer_, [&] {
                if (!release.tryAcquire(1, 3000)) timedOut = true;
            }, Qt::QueuedConnection);
            // Never let an early assertion leave the writer blocked.
            const bool switched = store.selectProfile("B") && store.selectProfile("A") && store.selectProfile("C")
                                  && store.save("ui.refresh", 450);
            release.release();
            QVERIFY(store.flushPendingWrites());
            QVERIFY(switched && !timedOut);
            QCOMPARE(store.currentProfileName(), "C");
            QVERIFY(!store.selectProfile("No longer on disk"));
            QVERIFY(!QFileInfo::exists(store.profileFilePathForName("No longer on disk")));
        }
        DesktopSettingsStore store(nullptr, dir.path());
        QCOMPARE(store.currentProfileName(), "C");
        QCOMPARE(store.load("ui.refresh").toInt(), 450);
        QCOMPARE(store.loadProfile("A")["settings"].toMap()["ui.refresh"].toInt(), 125);
        QCOMPARE(store.loadProfile("B")["widgets"].toList().first().toMap()["idKey"].toString(), "two");
    }

    void interactiveSelectionRetriesWithoutChangingExplicitSaves()
    {
        QTemporaryDir dir;
        {
            DesktopSettingsStore store(nullptr, dir.path());
            QVERIFY(store.saveProfile("B", profile("B")));
            const auto path = store.settingsFilePath();
            QVERIFY(QFile::remove(path));
            QVERIFY(QDir().mkdir(path));
            QVERIFY(!store.save("profile.current", "B"));
            QCOMPARE(store.currentProfileName(), "default");
            QVERIFY(store.selectProfile("B"));
            QCOMPARE(store.currentProfileName(), "B");
            QSignalSpy errors(&store, &DesktopSettingsStore::persistenceError);
            QVERIFY(!store.flushPendingWrites());
            QVERIFY(!errors.isEmpty());
            QVERIFY(!store.save("profile.default", "B"));
            QVERIFY(QDir().rmdir(path));
            QVERIFY(store.flushPendingWrites());
            errors.clear();
            QCoreApplication::sendPostedEvents(&store, QEvent::MetaCall);
            QVERIFY(errors.isEmpty());
        }
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(reopened.currentProfileName(), "B");
        QCOMPARE(reopened.load("profile.default").toString(), "default");
    }

    void interactiveSelectionHonoursVetoAndExplicitChanges()
    {
        QTemporaryDir dir;
        {
            DesktopSettingsStore store(nullptr, dir.path());
            QVERIFY(store.saveProfile("A", profile("A")));
            QVERIFY(store.saveProfile("B", profile("B")));
            const auto veto = connect(&store, &DesktopSettingsStore::profileAboutToChange, &store,
                [&] { store.rejectProfileChange(); });
            QVERIFY(!store.selectProfile("A"));
            QVERIFY(!store.save("profile.current", "A"));
            QCOMPARE(store.currentProfileName(), "default");
            disconnect(veto);
            QVERIFY(store.selectProfile("A"));
            QVERIFY(store.save("profile.default", "B"));
            QVERIFY(store.deleteProfile("A"));
            QCOMPARE(store.currentProfileName(), "B");
            QVERIFY(store.selectProfile("default"));
            // Destroy immediately. No queued GUI callbacks are required to persist the choice.
        }
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(reopened.currentProfileName(), "default");
        QCOMPARE(reopened.load("profile.default").toString(), "B");
        QVERIFY(!QFileInfo::exists(reopened.profileFilePathForName("A")));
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
        QVERIFY(scene.call("selectProfile", {"B"}).toBool());
        QVERIFY(scene.call("selectProfile", {"A"}).toBool());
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

    void closingDesktopDoesNotWaitOnTheGuiThread()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store);
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "earlier")));
        const auto release = std::make_shared<QSemaphore>();
        const auto stalled = std::make_shared<std::atomic_bool>(false);
        QMetaObject::invokeMethod(store->writer_, [release, stalled] {
            if (!release->tryAcquire(1, 3500)) *stalled = true;
        }, Qt::QueuedConnection);
        QSignalSpy closed(scene.object.get(), SIGNAL(closeRequested()));
        scene.call("beginGracefulQuit");
        scene.call("beginGracefulQuit");
        QTimer heartbeat;
        QSignalSpy ticks(&heartbeat, &QTimer::timeout);
        heartbeat.start(20);
        QTRY_VERIFY_WITH_TIMEOUT(ticks.size() >= 3, 1000);
        QVERIFY(!stalled->load());
        QVERIFY(scene.object->property("quitting").toBool());
        QVERIFY(!scene.object->property("outroRunning").toBool());
        QVERIFY(closed.isEmpty());
        // A final deferred callback can change the draft while the first save is in flight.
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "latest")));
        release->release();
        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, 5000);
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(firstId(reopened.loadProfile("Draft")), QString("latest"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void exportKeepsGuiResponsiveWhileSavingLatestLayout()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store && store->flushPendingWrites());
        const auto path = dir.filePath("export.whatdesktop");
        const auto release = std::make_shared<QSemaphore>();
        const auto timeout = std::make_shared<std::atomic_bool>(false);
        QMetaObject::invokeMethod(store->writer_, [release, timeout] {
            if (!release->tryAcquire(1, 3000)) *timeout = true;
        }, Qt::QueuedConnection);
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "earlier")));
        QSignalSpy completed(&backend, &DesktopBackend::transferResult);
        QSignalSpy closed(&backend, &DesktopBackend::closeFlushFinished);
        QTimer heartbeat;
        QSignalSpy ticks(&heartbeat, &QTimer::timeout);
        heartbeat.start(20);
        backend.exportProfile("Draft", path);
        QVERIFY(!timeout->load());
        QVERIFY(backend.transferBusy());
        backend.exportProfile("Draft", dir.filePath("duplicate.whatdesktop"));
        QTRY_VERIFY_WITH_TIMEOUT(ticks.size() >= 3, 1000);
        QVERIFY(!timeout->load() && completed.isEmpty() && !QFile::exists(path));
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "latest")));
        release->release();
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 5000);
        QVERIFY2(completed.first()[1].toBool(), qPrintable(completed.first()[0].toString()));
        QVERIFY(closed.isEmpty());
        QVERIFY(!backend.transferBusy() && !QFile::exists(dir.filePath("duplicate.whatdesktop")));
        QString error;
        const auto exported = DesktopArchive::readProfile(path, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(firstId(exported.toVariantMap()), QString("latest"));
    }

    void closeAndMultipleExportsShareTheLatestSave()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy closed(&backend, &DesktopBackend::closeFlushFinished);
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store);
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "original")));
        auto first = backend.flushForExport();
        backend.requestCloseFlush();
        backend.requestCloseFlush();
        auto second = backend.flushForExport();
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "latest")));
        QTRY_VERIFY(first.isFinished() && second.isFinished() && !closed.isEmpty());
        QVERIFY(first.result() && second.result());
        QCOMPARE(closed.count(), 1);
        QVERIFY(closed.first()[0].toBool());
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(firstId(reopened.loadProfile("Draft")), QString("latest"));
        auto pending = std::make_unique<DesktopBackend>(nullptr, dir.filePath("other"));
        const auto interrupted = pending->flushForExport();
        pending.reset();
        QTRY_VERIFY(interrupted.isCanceled() && interrupted.isFinished());
    }

    void profileExportProtectsWorkingFiles()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.filePath("desktop"));
        QVERIFY(backend.saveProfile("Draft", profile("Draft", "retain")));
        const auto target = dir.filePath("desktop/profiles/Draft.yaml");
        const auto old = bytes(target);
        QVERIFY(!old.isEmpty());
        QSignalSpy result(&backend, &DesktopBackend::transferResult);
        backend.exportProfile("Draft", target);
        QTRY_COMPARE(result.size(), 1);
        QVERIFY(!result.first()[1].toBool());
        QCOMPARE(bytes(target), old);
        backend.exportProfile("Draft", dir.filePath("settings.yaml"));
        QTRY_COMPARE(result.size(), 2);
        QVERIFY(!result.last()[1].toBool());
        QVERIFY(!QFile::exists(dir.filePath("settings.yaml")));
        backend.exportProfile("Draft", dir.filePath("Draft.whatdesktop"));
        QTRY_COMPARE(result.size(), 3);
        QVERIFY(result.last()[1].toBool());
    }

    void failedExportKeepsDraftAndExistingFile()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store && store->flushPendingWrites());
        const auto path = dir.filePath("previous.whatdesktop");
        QFile previous(path);
        QVERIFY(previous.open(QIODevice::WriteOnly));
        QCOMPARE(previous.write("previous"), 8);
        previous.close();
        const auto blocked = store->profileFilePathForName("Draft");
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "retry")));
        QVERIFY(QDir().mkdir(blocked));
        QSignalSpy completed(&backend, &DesktopBackend::transferResult);
        backend.exportProfile("Draft", path);
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 2000);
        QVERIFY(!completed.first()[1].toBool());
        QVERIFY(!completed.first()[0].toString().isEmpty());
        QVERIFY(!backend.transferBusy());
        QCOMPARE(bytes(path), QByteArray("previous"));
        QVERIFY(QDir().rmdir(blocked));
        backend.exportProfile("Draft", path);
        QTRY_COMPARE(completed.count(), 2);
        QVERIFY(completed.last()[1].toBool());
        QString error;
        QCOMPARE(firstId(DesktopArchive::readProfile(path, error).toVariantMap()), QString("retry"));
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void failedCloseCanBeRetriedWithoutLosingTheDraft()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed}, {"width", 1280}, {"height", 800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *store = backend.findChild<DesktopSettingsStore *>();
        QVERIFY(store);
        const auto path = store->profileFilePathForName("Draft");
        QVERIFY(store->queueProfileSave("Draft", profile("Draft", "preserved")));
        QVERIFY(QDir().mkdir(path));
        QSignalSpy closed(scene.object.get(), SIGNAL(closeRequested()));
        scene.call("beginGracefulQuit");
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("quitting").toBool(), 3000);
        QVERIFY(!scene.object->property("saveError").toString().isEmpty());
        QVERIFY(!scene.object->property("outroRunning").toBool());
        QVERIFY(closed.isEmpty());
        QVERIFY(QDir().rmdir(path));
        scene.call("beginGracefulQuit");
        QTRY_COMPARE_WITH_TIMEOUT(closed.size(), 1, 5000);
        DesktopSettingsStore reopened(nullptr, dir.path());
        QCOMPARE(firstId(reopened.loadProfile("Draft")), QString("preserved"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void slowAutosavesKeepOnlyTheLatestRevisionPerProfile()
    {
        QTemporaryDir directory;
        DesktopSettingsStore store(nullptr, directory.path());
        QVERIFY(store.flushPendingWrites());
        QSemaphore release;
        QMetaObject::invokeMethod(store.writer_, [&release] { release.acquire(); }, Qt::QueuedConnection);
        QList<int> observed;
        bool accepted = true;
        for (int revision = 1; revision <= 5; ++revision) {
            for (const auto &name : {QStringLiteral("A"), QStringLiteral("B")}) {
                auto document = profile(name);
                document["settings"] = QVariantMap{{"revision", revision}};
                accepted &= store.queueProfileSave(name, document);
            }
            store.dispatchPendingWrites();
            QMetaObject::invokeMethod(store.writer_, [&] {
                for (const auto &name : {QStringLiteral("A"), QStringLiteral("B")}) {
                    QString error;
                    const auto path = store.profileFilePathForName(name);
                    const auto doc = DesktopLayoutYaml::decodeProfile(DesktopLayoutYaml::read(path, error), error);
                    observed.append(doc["settings"].toObject()["revision"].toInt());
                }
            }, Qt::QueuedConnection);
        }
        release.release();
        QVERIFY(store.flushPendingWrites());
        QVERIFY(accepted);
        QCOMPARE(observed, QList<int>(10, 5));
        QVERIFY(store.deleteProfile("A"));
        QVERIFY(store.flushPendingWrites());
        QVERIFY(!QFile::exists(store.profileFilePathForName("A")));
    }

    void pausedPerformanceNeverDisplaysAZeroRate()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/HUDPerformanceWidget.qml",
            {{"widgetSettings", QVariantMap{{"measuring", false}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QVERIFY(!scene.object->property("sampling").toBool());
        QStringList labels;
        for (auto *child : scene.object->findChildren<QQuickItem *>()) {
            if (child->isVisible()) labels << child->property("text").toString();
        }
        QVERIFY(labels.contains("Paused"));
        QVERIFY(!labels.contains("0.0"));
        QVERIFY(labels.contains("—"));
    }

    void changesStayWithinOneVisibleSource()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/homeassistant/readings/ValueTile.qml", {{"width", 340}, {"height", 105}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QVariantMap tile{{"definition", QVariantMap{{"kind", "HaValue"}}}, {"displayRow", QVariantMap{{"unit", "W"}}},
                         {"activeOnBoard", true}, {"hasReading", true}, {"valueText", "10 W"}};
        auto change = [&](const QString &home, int value) {
            tile["sourceBinding"] = QVariantMap{{"installationId", home}, {"entityId", "sensor.energy"}};
            tile["value"] = value;
            scene.object->setProperty("tile", tile);
        };
        auto length = [&] {
            return scene.object->property("samples").value<QJSValue>().property("length").toInt();
        };
        for (int i = 0; i < 48; ++i) change("A", i);
        QCOMPARE(length(), 32);
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "desktopRecentChanges"));
        change("B", 48);
        QCOMPARE(length(), 1);
        change("B", 48);
        QCOMPARE(length(), 1);
        change("B", 49);
        QCOMPARE(length(), 2);
        tile["displayRow"] = QVariantMap{{"unit", "W"}, {"registry_id", "first"}};
        change("B", 50);
        change("B", 51);
        QCOMPARE(length(), 2);
        tile["displayRow"] = QVariantMap{{"unit", "W"}, {"registry_id", "replacement"}};
        change("B", 52);
        QCOMPARE(length(), 1);
        QCOMPARE(scene.object->property("samples").value<QJSValue>().property(0).toInt(), 52);
        tile["hasReading"] = false;
        change("B", 49);
        QCOMPARE(length(), 0);
        QVERIFY(!visualChild(scene.window.contentItem(), "desktopRecentChanges"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void performanceFrameIntervalsAndMissedRefreshes()
    {
        DesktopFrameSamples data;
        data.hz = 240;
        const double budget = 1000. / data.hz;
        data.submitted(2, 0, 0);
        data.submitted(15000, 0, 0);
        QCOMPARE(data.interval.count, 0);
        QVERIFY(!data.measured);
        data.setActivity(true, true, 20000);
        data.submitted(20000 + budget, 2, 0);
        data.submitted(20000 + 2 * budget, 4, 1);
        QVERIFY(qAbs(1000 / data.interval.value() - 240.) < .001);
        QCOMPARE(data.cpu.value(), 3.);
        QCOMPARE(data.gpu.value(), 1.);
        QCOMPARE(data.misses, 0);
        data.clearInterval();
        data.setActivity(false, false, 20000 + 3 * budget);
        // The final swap lands three refresh cycles after its predecessor.
        data.submitted(20000 + 5 * budget, 1, 0);
        QCOMPARE(data.gpu.count, 0);
        QCOMPARE(data.lastMove.frames, 3);
        QCOMPARE(data.lastMove.cpu.count, 3);
        QCOMPARE(data.lastMove.gpu.count, 1);
        QCOMPARE(data.lastMove.misses, 2);
        QCOMPARE(data.misses, 2);
        QVERIFY(qAbs(data.lastMove.fps - 144.) < .001);
        QVERIFY(qAbs(data.lastMove.first - budget) < .001);
        QVERIFY(qAbs(data.lastMove.worst - 3 * budget) < .001);
        data.submitted(70000, 1, 0);
        QCOMPARE(data.misses, 2);
        data.setActivity(true, false, 100000);
        data.submitted(100001, 0, 0);
        data.submitted(100251, 0, 0);
        QCOMPARE(data.misses, 61);
        QCOMPARE(data.worst, 250.);
        data = {};
        data.setActivity(true, true, 10);
        data.setActivity(false, false, 45);
        data.submitted(50, 1, 1);
        QCOMPARE(data.lastMove.first, 40.);
        QCOMPARE(data.lastMove.misses, 0); // No assumed refresh rate.
        QCOMPARE(data.lastMove.fps, 0.); // No frame rate from one submission.
        data.hz = 240;
        data.beginMove(200);
        data.submitted(201, 9, 2, 198); // The previous tab was still rendering.
        QVERIFY(data.moving);
        QCOMPARE(data.move.frames, 0);
        data.submitted(225, 5, 1, 220);
        QCOMPARE(data.lastMove.first, 25.);
        QCOMPARE(data.lastMove.cpu.value(), 5.);
        QCOMPARE(data.lastMove.misses, 0);
        data.setActivity(false, true, 300);
        data.submitted(310, 1, 1, 306);
        data.setActivity(false, false, 460);
        data.submitted(465, 1, 1, 455); // Last frame before the destination.
        QVERIFY(data.moving);
        data.submitted(475, 1, 1, 470);
        QCOMPARE(data.lastMove.duration, 175.);
        QCOMPARE(data.lastMove.worst, 155.);
        QCOMPARE(data.lastMove.misses, 0); // Waiting for an async profile load.
        data.setActivity(true, true, 500);
        data.submitted(525, 1, 1);
        QCOMPARE(data.misses, 5); // Slow first submission of an actual animation.
        data = {};
        data.hz = 240;
        data.setActivity(true, false, 100);
        data.setActivity(false, false, 104);
        data.submitted(105, 1, 1, 99); // In-flight frame predates the zoom.
        QCOMPARE(data.interval.count, 0);
        data.submitted(125, 1, 1, 108);
        QCOMPARE(data.misses, 5);
        QCOMPARE(data.worst, 25.);
        QCOMPARE(data.lastMove.frames, 0);
        data.submitted(2000, 1, 1, 1999); // Idle after the zoom.
        QCOMPARE(data.misses, 5);
        data.setActivity(true, false, 2200);
        data.submitted(2204, 1, 1, 2201);
        data.setActivity(false, false, 2206);
        data.submitted(2229, 1, 1, 2207);
        QCOMPARE(data.misses, 10);
        QCOMPARE(data.lastMove.frames, 0);
        data = {};
        data.hz = 100;
        data.setActivity(true, false, 3000);
        data.submitted(3020, 1, 1, 2999); // Already in flight when the drag started.
        data.submitted(3080, 1, 1, 3001);
        data.submitted(3090, 1, 1, 3081);
        QCOMPARE(data.misses, 7);
        QCOMPARE(data.worst, 80.);
        QCOMPARE(data.interval.value(), 10.);
    }

    void performanceLatestPageRequestOwnsTheNextFrame()
    {
        DesktopFrameSamples data;
        data.hz = 240;
        // A second tab is selected after the first sync but before its swap.
        data.beginMove(100);
        data.beginMove(105);
        data.submitted(106, 17, 9, 103);
        QVERIFY(data.moving);
        QCOMPARE(data.move.frames, 0);
        data.submitted(113, 3, 1, 108);
        QVERIFY(!data.moving);
        QCOMPARE(data.lastMove.start, 105.);
        QCOMPARE(data.lastMove.first, 8.);
        QCOMPARE(data.lastMove.cpu.value(), 3.);
        QCOMPARE(data.lastMove.frames, 1);

        // A new destination can interrupt an animation. Metadata updates
        // during the new animation must not restart its latency measurement.
        data.setActivity(true, true, 200);
        data.submitted(205, 1, 1, 202);
        data.beginMove(210);
        data.submitted(213, 8, 4, 209);
        data.submitted(215, 2, 1, 212);
        QVERIFY(data.moving);
        data.setActivity(true, true, 216);
        data.setActivity(false, false, 219);
        data.submitted(221, 4, 1, 220);
        QCOMPARE(data.lastMove.start, 210.);
        QCOMPARE(data.lastMove.first, 5.);
        QCOMPARE(data.lastMove.duration, 11.);
        QCOMPARE(data.lastMove.frames, 2);
        QCOMPARE(data.lastMove.cpu.value(), 3.);
    }

    void performanceHistoryUsesOnlyActiveIntervals() {
        DesktopFrameSamples data;
        data.hz = 240;
        data.submitted(1, 1, 1);
        data.submitted(20, 1, 1);
        data.beginMove(40);
        data.submitted(60, 1, 1);
        QVERIFY(data.history.summary().isEmpty());
        data.setActivity(true, false, 100);
        data.submitted(101, 1, 0);
        data.submitted(110, 2, 0);
        data.submitted(114, 4, 2);
        data.clearInterval();
        auto summary = data.history.summary();
        QCOMPARE(summary["count"].toInt(), 2);
        QCOMPARE(summary["cpu"].toDouble(), 3.);
        QCOMPARE(summary["gpu"].toDouble(), 2.);
        QCOMPARE(summary["p95"].toDouble(), 9.);
        QCOMPARE(summary["peaks"].toList().size(), 1);
        data.setActivity(false, false, 115);
        data.submitted(119, 1, 1);
        data.submitted(9000, 1, 1);
        QCOMPARE(data.history.count, 3);
        data.setActivity(true, false, 10000);
        double t = 10001;
        data.submitted(t, 1, 1);
        for (int i = 1; i <= 256; ++i) {
            t += i;
            data.submitted(t, 1, 1);
        }
        summary = data.history.summary();
        QCOMPARE(summary["count"].toInt(), 256);
        QCOMPARE(summary["p95"].toDouble(), 244.);
        QCOMPARE(summary["p99"].toDouble(), 254.);
        const auto peaks = summary["peaks"].toList();
        QCOMPARE(peaks.size(), 32);
        QCOMPARE(peaks.first().toDouble(), 8.);
        QCOMPARE(peaks.last().toDouble(), 256.);
        data = {};
        QVERIFY(data.history.summary().isEmpty());
    }

    void hiddenPerformanceWidgetStopsSampling()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend, "widgets/HUDPerformanceWidget.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("sampling").toBool());
        scene.window.update();
        QTRY_VERIFY(scene.object->property("presentedFrames").toInt() > 0);
        auto *meter = scene.object->findChild<DesktopFrameMeter *>();
        QVERIFY(meter && meter->target() == &scene.window);
        QVERIFY(!meter->continuous());
        auto *benchmark = visualChild(scene.window.contentItem(), "toggleFrameBenchmark");
        QVERIFY(benchmark);
        QVERIFY(QMetaObject::invokeMethod(benchmark, "clicked"));
        QVERIFY(meter->continuous());
        QTRY_VERIFY(meter->sample().value("frameMs").toDouble() > 0);
        QVERIFY(scene.object->property("presentedFrames").toInt() > 1);
        QVERIFY(scene.object->property("fpsPresented").toDouble() > 0);
        const auto frames = meter->sample().value("frames").toLongLong();
        QVERIFY(QMetaObject::invokeMethod(benchmark, "clicked"));
        QVERIFY(!meter->continuous());
        QCOMPARE(meter->sample().value("frames").toLongLong(), frames);
        QVERIFY(QMetaObject::invokeMethod(benchmark, "clicked"));
        QVERIFY(meter->continuous());
        scene.object->setProperty("visible", false);
        QVERIFY(!meter->target());
        QVERIFY(!meter->continuous());
        QVERIFY(!scene.object->property("sampling").toBool());
        scene.object->setProperty("visible", true);
        QTRY_VERIFY(scene.object->property("sampling").toBool());
        QVERIFY(!scene.object->property("benchmarking").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void performanceOverlaySurvivesPanningAndProfileChanges()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        const auto input = qEnvironmentVariable("WHAT_TEST_DASHBOARD");
        const QString yaml = input.isEmpty() ? QStringLiteral(
            "views:\n  - title: Main\n    cards:\n      - type: custom:tabbed-card\n        tabs:\n"
            "          - card: {type: tile, entity: sensor.one}\n"
            "          - card: {type: tile, entity: sensor.two}\n") : QString::fromUtf8(bytes(input));
        QVERIFY(!yaml.isEmpty());
        auto doc = profile("Other", "dashboard");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard", true}, {"lovelaceYaml", yaml}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY(backend.saveProfile("Other", doc));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = scene.window.contentItem();
        const auto child = [board](const QString &name) { return visualChild(board, name); };
        const auto click = [&](const QString &name) {
            auto *item = child(name);
            QVERIFY(item && item->isVisible() && item->isEnabled());
            QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(item->boundingRect().center()).toPoint());
        };
        const auto capture = [&](const QString &name) {
            const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            if (folder.isEmpty() || !input.isEmpty()) return;
            QVERIFY(scene.window.grabWindow().save(folder + "/" + name + ".png"));
        };
        QVERIFY(!scene.call("addWidget", {"Performance", 440, 250}).toString().isEmpty());
        scene.object->setProperty("editMode", false);
        QTRY_VERIFY(child("pinPerformanceOverlay"));
        QVERIFY(!child("performanceOverlayReadings"));
        click("pinPerformanceOverlay");
        QTRY_VERIFY(child("performanceOverlayReadings"));
        auto *hud = child("performanceOverlay");
        auto *meter = child("performanceOverlayReadings")->findChild<DesktopFrameMeter *>();
        QVERIFY(hud && meter && meter->target() == &scene.window);
        QVERIFY(!visualChild(hud, "widgetScrollBar")->isVisible());
        const auto initial = hud->position();
        const auto grip = child("performanceOverlayHandle")->mapToScene(QPointF(70, 15)).toPoint();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, grip);
        QTest::mouseMove(&scene.window, grip + QPoint(140, -170));
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, grip + QPoint(140, -170));
        QTRY_VERIFY(hud->position() != initial);
        const auto position = hud->position();
        click("benchmarkPerformanceOverlay");
        QTest::mouseMove(&scene.window, QPoint(6, 6));
        QSignalSpy reports(meter, &DesktopFrameMeter::sampleChanged);
        for (int i = 0; i < (qEnvironmentVariableIsSet("WHAT_FEATURE_SCREENSHOTS") ? 5 : 1); ++i)
            QVERIFY(reports.wait(2000));
        QTRY_VERIFY(meter->sample().value("frameMs").toDouble() > 0);
        QVERIFY(meter->sample().value("cpuMs").toDouble() > 0);
        QTRY_VERIFY(meter->sample()["history"].toMap()["count"].toInt() > 0);
        auto *chart = visualChild(hud, "canvasFrameHistory");
        QVERIFY(chart && chart->isVisible());
        auto *labels = visualChild(chart, "canvasPercentiles");
        QVERIFY(labels && labels->property("text").toString().contains("P95"));
        if (qEnvironmentVariableIsSet("WHAT_FEATURE_SCREENSHOTS"))
            qInfo() << "Desktop benchmark" << meter->sample();
        capture("performance-benchmark");
        click("pausePerformanceOverlay");
        QVERIFY(!meter->target());
        QVERIFY(!meter->continuous());
        QVERIFY(child("hudPerformanceWidget")->property("sampling").toBool());
        click("pausePerformanceOverlay");
        QVERIFY(meter->target());
        scene.call("centerOnWorldPoint", {3600, 400, scene.engine.toScriptValue(QVariantMap{{"panDurationMs", 250}})});
        QTRY_VERIFY(meter->sample().value("lastStart").toDouble() > 0);
        const auto first = meter->sample().value("lastStart").toDouble();
        QCOMPARE(hud->position(), position);
        QVERIFY(meter->target());
        QVERIFY(!child("hudPerformanceWidget") || !child("hudPerformanceWidget")->property("sampling").toBool());
        capture("performance-move");
        QVERIFY(backend.saveSetting("profile.current", "Other"));
        const auto waitForMove = [&](double previous) {
            for (int i = 0; i < 12 && meter->sample().value("lastStart").toDouble() <= previous; ++i)
                QVERIFY(reports.wait(2000));
            QVERIFY(meter->sample().value("lastStart").toDouble() > previous);
        };
        waitForMove(first);
        QCOMPARE(meter->sample().value("lastMisses").toInt(), 0);
        QTRY_VERIFY(child("lovelaceViewContent"));
        if (!input.isEmpty()) qInfo() << "Desktop profile switch" << meter->sample();
        QCOMPARE(hud->position(), position);
        QCOMPARE(scene.object->property("widgetCount").toInt(), 0);
        if (input.isEmpty()) QTRY_VERIFY(child("communityTab-1"));
        if (auto *tab = child("communityTab-1")) {
            const auto start = meter->sample().value("lastStart").toDouble();
            if (tab->property("checked").toBool()) tab = child("communityTab-0");
            QVERIFY(tab && QMetaObject::invokeMethod(tab, "clicked"));
            waitForMove(start);
            QVERIFY(meter->sample().value("lastFirstMs").toDouble() > 0);
            QCOMPARE(meter->sample().value("lastFrames").toInt(), 1);
            if (!input.isEmpty()) qInfo() << "Desktop tab switch" << meter->sample();
            else QTRY_VERIFY(child("lovelaceLeaf-sensor.two"));
            capture("performance-tab");
        }
        click("resetPerformanceOverlay");
        QVERIFY(!meter->sample().contains("lastStart"));
        scene.window.resize(400, 320);
        QTRY_VERIFY(hud->x() + hud->width() <= scene.window.width());
        QTRY_VERIFY(hud->y() + hud->height() <= scene.window.height());
        click("closePerformanceOverlay");
        QTRY_VERIFY(!child("performanceOverlayReadings"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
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

    void desktopModifiersPreserveWidgetGeometry_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto *name : {"HaCamera", "HaEntity", "Performance", "HaLight"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void desktopModifiersPreserveWidgetGeometry()
    {
        QFETCH(QString, kind);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {kind}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        auto *body = visualChild(card, "cardContentHost");
        auto *loader = visualChild(card, "widgetContent");
        auto *grip = visualChild(card, "resizeHandle");
        QVERIFY(body && loader && grip);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        scene.object->setProperty("editMode", false);
        QTRY_VERIFY(!grip->isVisible());
        const QRectF original(body->position(), body->size());
        QVERIFY(original.height() > 0);
        const auto pos = card->position();
        const auto offset = scene.object->property("offsetY");
        QTest::keyPress(&scene.window, Qt::Key_Shift);
        QCoreApplication::processEvents();
        QCOMPARE(QRectF(body->position(), body->size()), original);
        QCOMPARE(card->position(), pos);
        QCOMPARE(scene.object->property("offsetY"), offset);
        QTest::keyRelease(&scene.window, Qt::Key_Shift);
        for (const auto *mode : {"editModifier", "editMode"}) {
            scene.object->setProperty(mode, true);
            QTRY_VERIFY(grip->isVisible());
            QCOMPARE(QRectF(body->position(), body->size()), original);
            QCOMPARE(loader->size(), original.size());
            scene.object->setProperty(mode, false);
            QTRY_VERIFY(!grip->isVisible());
            QCOMPARE(QRectF(body->position(), body->size()), original);
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void cameraPreviewRatePersists()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QQmlComponent component(&scene.engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetInspector.qml"));
        std::unique_ptr<QObject> inspector(component.createWithInitialProperties({
            {"board", QVariant::fromValue(scene.object.get())}}));
        QVERIFY2(inspector, qPrintable(component.errorString()));
        auto *panel = qobject_cast<QQuickItem *>(inspector.get());
        panel->setParentItem(scene.window.contentItem());
        panel->setSize({320, 650});
        QStringList ids;
        for (const auto *kind : {"HaEntity", "HaCamera"}) {
            const auto id = scene.call("addWidget", {QString::fromLatin1(kind)}).toString();
            ids.append(id);
            const auto bind = [&](const QString &entity) {
                const QVariantMap display{{"entityId", entity}, {"installationId", "house"}};
                scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"display", display}})});
            };
            bind("image.printer");
            QTRY_VERIFY(!visualChild(panel, "cameraPreviewFps"));
            bind("camera.printer");
            QTRY_VERIFY(visualChild(panel, "cameraPreviewFps"));
            auto *rate = visualChild(panel, "cameraPreviewFps");
            QCOMPARE(rate->property("currentIndex").toInt(), 4);
            QVERIFY(QMetaObject::invokeMethod(rate, "activated", Q_ARG(int, 5)));
            const auto yaml = scene.call("selectedWidgetYaml").toString();
            QVERIFY2(yaml.contains("cameraFps: 30"), qPrintable(yaml));
            auto invalid = yaml;
            invalid.replace("cameraFps: 30", "cameraFps: 999");
            QVERIFY(!scene.call("applyWidgetYaml", {"default", id, yaml, invalid}).toString().isEmpty());
        }
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reloaded(nullptr, dir.path());
        Scene restored(reloaded);
        for (const auto &id : ids) {
            restored.call("selectWidget", {id});
            QVERIFY(restored.call("selectedWidgetYaml").toString().contains("cameraFps: 30"));
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void cameraSuspendsInPreloadMargin()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"HaCamera"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        QPointer<QObject> content = loader->property("item").value<QObject *>();
        QTRY_VERIFY(content->property("activeOnBoard").toBool());
        const double right = (card->x() + card->width()) * scene.object->property("zoom").toDouble();
        const double bottom = (card->y() + card->height()) * scene.object->property("zoom").toDouble();
        for (const auto *axis : {"offsetX", "offsetY"}) {
            const auto old = scene.object->property(axis);
            const auto edge = qstrcmp(axis, "offsetX") == 0 ? right : bottom;
            for (double extra : {0.0, 40.0}) {
                scene.object->setProperty(axis, edge + extra);
                QVERIFY(card->property("inViewport").toBool());
                QVERIFY(content && !content->property("activeOnBoard").toBool());
            }
            scene.object->setProperty(axis, edge - 1);
            QVERIFY(content && content->property("activeOnBoard").toBool());
            scene.object->setProperty(axis, old);
        }
        QCOMPARE(loader->property("item").value<QObject *>(), content.data());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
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
        QVERIFY(!visualChild(scene.window.contentItem(), "card-distant-card"));
        scene.call("centerOnWorldPoint", {5100, 100});
        auto *card = visualChild(scene.window.contentItem(), "card-distant-card");
        QVERIFY(card);
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        card->setProperty("collapsed", true);
        scene.call("panBy", {5000, 5000});
        QTRY_VERIFY(!visualChild(scene.window.contentItem(), "card-distant-card"));
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap()["state"].toMap()["collapsed"], true);
        scene.call("centerOnWorldPoint", {5100, 100});
        auto *restored = visualChild(scene.window.contentItem(), "card-distant-card");
        QVERIFY(restored && restored->property("collapsed").toBool());
        QCOMPARE(restored->height(), restored->property("headerHeight").toDouble());
    }

    void largeProfilesBoundInactiveCardShells()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVariantList widgets;
        auto card = profile("default", "seed")["widgets"].toList().first().toMap();
        for (int i = 0; i < backend.maximumWidgets(); ++i) {
            card["idKey"] = QString::number(i);
            card["posX"] = i < 20 ? 5000 : 20000 + i * 400;
            widgets.append(card);
        }
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(widgets), false});
        QCOMPARE(scene.object->property("widgetCount").toInt(), backend.maximumWidgets());
        const auto nearbyShells = [&] {
            int loaded = 0;
            for (int i = 0; i < 20; ++i)
                if (visualChild(scene.window.contentItem(), "card-" + QString::number(i))) ++loaded;
            return loaded;
        };
        QCOMPARE(nearbyShells(), 0);
        scene.call("centerOnWorldPoint", {5100, 100});
        QCOMPARE(nearbyShells(), 20);
        scene.call("centerOnWorldPoint", {100, 100});
        QTRY_VERIFY_WITH_TIMEOUT(nearbyShells() <= 8, 500);
        QTRY_COMPARE(nearbyShells(), 0);
        scene.call("requestRemoveWidget", {"100"});
        QCOMPARE(scene.object->property("widgetCount").toInt(), backend.maximumWidgets() - 1);
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reopened(nullptr, directory.path());
        QCOMPARE(reopened.loadProfile("default")["widgets"].toList().size(), backend.maximumWidgets() - 1);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void offscreenActionOutcomeSurvivesShellEviction_data()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("no-reading") << QStringLiteral("none");
        QTest::newRow("same") << QStringLiteral("original");
        QTest::newRow("replacement") << QStringLiteral("other");
        QTest::newRow("unregistered") << QString();
        QTest::newRow("bound-same") << QStringLiteral("bound");
        QTest::newRow("bound-revoked") << QStringLiteral("revoked");
    }

    void offscreenActionOutcomeSurvivesShellEviction()
    {
        QFETCH(QString, target);
        QTemporaryDir directory;
        DesktopHomeAssistant home;
        const QString installation = "home", route = "test-route";
        home.setInstallations({QVariantMap{{"id", installation}, {"enabled", true}, {"connected", true}}});
        home.setRoute(installation, route);
        DesktopBackend backend(nullptr, directory.path(), &home);
        Scene scene(backend);
        const auto id = scene.call("addWidget", {"HaEntity"}).toString();
        const bool registered = target == "bound" || target == "revoked";
        QVariantMap binding{{"installationId", installation}, {"entityId", "switch.desk"}};
        if (registered) binding.insert("registryId", "original");
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{{"display", binding}})});
        const auto card = [&] { return visualChild(scene.window.contentItem(), "card-" + id); };
        const auto tile = [&]() -> QObject * {
            const auto *loader = card() ? visualChild(card(), "widgetContent") : nullptr;
            return loader ? loader->property("item").value<QObject *>() : nullptr;
        };
        QSignalSpy frames(&home, &DesktopHomeAssistant::request);
        const auto deliver = [&](const QString &registry) {
            QTRY_VERIFY(!frames.isEmpty() && !frames.last()[2].toJsonObject()["bindings"].toArray().isEmpty());
            const auto subscription = frames.takeLast()[2].toJsonObject()["id"].toString();
            if (registry == "revoked") {
                const QVariantMap denied{{"registry_id","original"},{"available",false},{"state","unavailable"},
                                         {"actions",QVariantList{}}};
                home.receiveMessage(installation,route,{{"type","desktop_result"},{"ok",true},
                    {"id",subscription},{"rows",QVariantList{denied}}});
                return;
            }
            const QVariantMap row{{"entity_id","switch.desk"},{"registry_id",registry},{"domain","switch"},
                {"available",true},{"state","off"},{"actions",QVariantList{
                    QVariantMap{{"id","switch.turn_on"},{"label","On"},{"fields",QVariantList{}}}}}};
            home.receiveMessage(installation,route,{{"type","desktop_result"},{"ok",true},
                {"id",subscription},{"rows",QVariantList{row}}});
        };
        QTRY_VERIFY(tile());
        if (target != "none") deliver("original");
        QVariantMap wire{{"entity_id","switch.desk"}};
        if (registered) wire.insert("registry_id", "original");
        const auto request = home.act(installation, wire, "switch.turn_on", {});
        tile()->setProperty("pending", request);
        scene.call("centerOnWorldPoint", {8000, 8000});
        QTest::qWait(1100);
        QVERIFY(tile());
        QCOMPARE(tile()->property("pending").toString(), request);
        const QString error = "Device declined this request.";
        home.receiveMessage(installation, route, {{"type", "desktop_result"}, {"id", request},
                                                  {"ok", false}, {"message", error}});
        QCOMPARE(tile()->property("actionFeedback").toString(), error);
        QTRY_VERIFY(!card());
        frames.clear();
        scene.call("centerOnWidgetId", {id});
        QTRY_VERIFY(tile());
        if (target != "none") {
            // A cached result is private until its source has been rechecked.
            QVERIFY(tile()->property("actionFeedback").toString().isEmpty());
            deliver(target == "bound" ? "original" : target);
        }
        const bool same = target == "none" || target == "original" || target == "bound";
        QCOMPARE(tile()->property("actionFeedback").toString(), same ? error : QString());
        QCOMPARE(tile()->property("actionFailed").toBool(), same);
        QCOMPARE(tile()->property("pending").toString(), QString());
        scene.call("centerOnWorldPoint", {8000, 8000});
        QTRY_VERIFY(!card());
        scene.call("patchWidgetSettings", {id, scene.engine.toScriptValue(QVariantMap{
            {"display", QVariantMap{{"installationId", installation}, {"entityId", "switch.another"}}}})});
        scene.call("centerOnWidgetId", {id});
        QTRY_VERIFY(tile());
        QCOMPARE(tile()->property("actionFeedback").toString(), QString());
        QVERIFY(!tile()->property("actionFailed").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void layoutUsesExpandedHeightAndPreservesNominalSize()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        auto tall = profile("default", "tall")["widgets"].toList().first().toMap();
        tall["posX"] = 0;
        tall["posY"] = 0;
        tall["w"] = 1000;
        tall["h"] = 240;
        tall["state"] = QVariantMap{{"collapsed", false}, {"expandedHeight", 700}};
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(QVariantList{tall}), false});
        const auto id = scene.call("addWidget", {"Performance", 0, 0,
            scene.engine.toScriptValue(QVariantMap{{"x", 0}, {"y", 0}}), false}).toString();
        QVERIFY(!id.isEmpty());
        const auto placed = scene.call("getWidgetsSnapshot", {true}).toVariant().toList();
        QCOMPARE(placed.first().toMap()["h"].toDouble(), 700.0);
        const auto next = placed.last().toMap();
        QVERIFY(!QRectF(0, 0, 1000, 700).intersects(QRectF(next["posX"].toDouble(), next["posY"].toDouble(),
            next["w"].toDouble(), next["h"].toDouble())));
        scene.call("tidyLayout");
        scene.call("undoTidyLayout");
        QCOMPARE(scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap()["h"].toDouble(), 240.0);
        QCOMPARE(scene.call("getWidgetsSnapshot", {true}).toVariant().toList().first().toMap()["h"].toDouble(), 700.0);
    }

    void recoverPreviouslySnappedLocalCoordinates()
    {
        QTemporaryDir directory;
        QString path;
        { DesktopSettingsStore store(nullptr, directory.path()); path = store.profileFilePathForName("default"); }
        auto doc = profile("default", "unaffected");
        auto widgets = doc["widgets"].toList();
        auto broken = widgets.first().toMap();
        broken["idKey"] = "snapped";
        broken["posX"] = 10000008;
        broken["posY"] = -10000008;
        widgets.append(broken);
        doc["widgets"] = widgets;
        auto layout = DesktopLayoutYaml::profileDocument(QJsonObject::fromVariantMap(doc));
        QVERIFY(DesktopLayoutYaml::write(path, layout).isEmpty());
        const auto original = bytes(path);
        QString error;
        QVERIFY(DesktopLayoutYaml::decodeProfile(layout, error).isEmpty());
        QVERIFY(!error.isEmpty()); // The editor and portable import still reject out-of-range coordinates.
        {
            DesktopSettingsStore store(nullptr, directory.path());
            const auto loaded = store.loadProfile("default")["widgets"].toList();
            QCOMPARE(loaded.size(), 2);
            QCOMPARE(loaded[0].toMap()["idKey"].toString(), QString("unaffected"));
            QCOMPARE(loaded[0].toMap()["posX"].toInt(), 40);
            QCOMPARE(loaded[1].toMap()["posX"].toInt(), 10000000);
            QCOMPARE(loaded[1].toMap()["posY"].toInt(), -10000000);
            QCOMPARE(bytes(path), original);
            QVERIFY(store.save("board.gridSize", 24));
            QVERIFY(store.flushPendingWrites());
        }
        error.clear();
        QVERIFY(!DesktopLayoutYaml::decodeProfile(DesktopLayoutYaml::read(path, error), error).isEmpty());
        QVERIFY(error.isEmpty());
        auto invalid = layout["widgets"].toArray();
        auto first = invalid[0].toObject();
        first["location"] = QJsonObject{{"x", 10001001}, {"y", 40}};
        invalid[0] = first;
        layout["widgets"] = invalid;
        QVERIFY(DesktopLayoutYaml::write(path, layout).isEmpty());
        const auto invalidBytes = bytes(path);
        {
            DesktopSettingsStore store(nullptr, directory.path());
            QVERIFY(store.loadProfile("default").isEmpty());
            QVERIFY(!store.lastError().isEmpty());
        }
        QCOMPARE(bytes(path), invalidBytes);
    }

    void validExtremeCoordinatesReopenAfterSnapping()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        const auto id = scene.call("addWidget", {"Performance"}).toString();
        scene.call("selectWidget", {id});
        scene.object->setProperty("gridSize", 24);
        scene.object->setProperty("snapToGrid", true);
        scene.call("moveSelected", {10000000, -10000000});
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reopened(nullptr, directory.path());
        const auto widgets = reopened.loadProfile("default")["widgets"].toList();
        QCOMPARE(widgets.size(), 1);
        QCOMPARE(widgets.first().toMap()["posX"].toDouble(), 10000000.0);
        QCOMPARE(widgets.first().toMap()["posY"].toDouble(), -10000000.0);
    }


    void selectingAnInactiveProfileCannotOverwriteIt()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("Gallery", profile("Gallery", "keep-me")));
        Scene board(backend);
        Scene profiles(backend, "widgets/ProfilesWidget.qml", {{"board", QVariant::fromValue(board.object.get())}});
        QVERIFY2(profiles.object, qPrintable(profiles.errors));
        auto *name = profiles.object->findChild<QObject *>("desktopProfileName");
        auto *save = profiles.object->findChild<QObject *>("desktopSaveProfile");
        QVERIFY(name && save);
        name->setProperty("text", "Gallery");
        QVERIFY(!save->property("enabled").toBool());
        profiles.call("saveProfile", {"Gallery"});
        QVERIFY(profiles.object->property("toastError").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reopened(nullptr, directory.path());
        QCOMPARE(reopened.loadSetting("profile.current", "default").toString(), QString("default"));
        QCOMPARE(firstId(reopened.loadProfile("Gallery")), QString("keep-me"));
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

    void tidyPreservesCompactCardDimensionsOnDisk()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"HaLight"}).toString();
        scene.call("selectWidget", {id});
        scene.call("sizeSelected", {376, 152});
        scene.call("tidyLayout");
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reopened(nullptr, directory.path());
        const auto item = reopened.loadProfile("default")["widgets"].toList().first().toMap();
        QCOMPARE(item["w"].toInt(), 376);
        QCOMPARE(item["h"].toInt(), 152);
    }

    void validHomeShortcutDoesNotScheduleMigrationAgain()
    {
        QTest::failOnWarning(QRegularExpression(".*invalid context.*"));
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto home = scene.call("addWidget", {"HomeMarker"}).toString();
        const auto jump = scene.call("addWidget", {"JumpLink"}).toString();
        scene.call("patchWidgetSettings", {jump, scene.engine.toScriptValue(QVariantMap{{"targetIdKey", home}})});
        scene.call("refreshJumpWidths");
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto document = backend.loadProfile("default");
        for (int pass = 0; pass < 2; ++pass) {
            scene.call("applyProfileData", {scene.engine.toScriptValue(document), "default"});
            QCoreApplication::processEvents();
            QCOMPARE(scene.object->property("_autoSaveProfileName").toString(), QString());
        }
        for (const auto &id : {home, jump}) {
            auto *card = visualChild(scene.window.contentItem(), "card-" + id);
            QVERIFY(card);
            auto *loader = visualChild(card, "widgetContent");
            QVERIFY(loader);
            QTRY_VERIFY(loader->property("item").value<QObject *>());
            QCOMPARE(loader->property("item").value<QObject *>()->property("widgetIdKey").toString(), id);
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
        const auto originalZoom = scene.object->property("zoom");
        for (const int cellSize : {16, 40}) {
            scene.object->setProperty("gridSize", cellSize);
            for (const double zoom : {0.5, 2.0}) {
                scene.object->setProperty("zoom", zoom);
                QCOMPARE(grid->property("u_screenGlowRadius").toDouble(), cellSize * 1.5 * zoom);
            }
        }
        scene.object->setProperty("zoom", originalZoom);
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

    void widgetTitleClickTogglesOneCard_data()
    {
        QTest::addColumn<bool>("editing");
        QTest::addColumn<QString>("kind");
        QTest::newRow("use") << false << QString("Performance");
        QTest::newRow("edit") << true << QString("Performance");
        QTest::newRow("camera") << false << QString("HaCamera");
    }

    void widgetTitleClickTogglesOneCard()
    {
        QFETCH(bool, editing);
        QFETCH(QString, kind);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "desk");
        auto entry = document["widgets"].toList().first().toMap();
        entry["kind"] = kind;
        entry["settings"] = QVariantMap{{"caption", "My PC"}};
        entry["state"] = QVariantMap{{"collapsed", false}, {"expandedHeight", 375}};
        document["widgets"] = QVariantList{entry};
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.object->setProperty("editMode", editing);
        auto *card = visualChild(scene.window.contentItem(), "card-desk");
        QVERIFY(card);
        auto *body = visualChild(card, "cardContentHost");
        auto *loader = visualChild(card, "widgetContent");
        QVERIFY(body && loader);
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        QPointer<QObject> content = loader->property("item").value<QObject *>();
        QTRY_COMPARE(card->opacity(), 1.0);
        QVERIFY(content->property("activeOnBoard").toBool());
        QCOMPARE(card->height(), 375.0);
        const auto original = card->position();
        const auto header = card->property("headerHeight").toDouble();
        auto click = [&](qreal x) {
            QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier,
                              card->mapToScene({x, header / 2}).toPoint());
        };
        QSignalSpy selected(card, SIGNAL(selectedRequested()));
        QSignalSpy toggled(card, SIGNAL(collapsedChanged()));
        QSignalSpy reflows(body, &QQuickItem::heightChanged);
        QVERIFY(selected.isValid() && toggled.isValid());
        click(78);
        QCOMPARE(scene.object->property("widgetCount").toInt(), 1);
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), "desk");
        QCOMPARE(selected.count(), 1);
        QCOMPARE(toggled.count(), 1);
        QTRY_COMPARE(card->height(), header);
        QVERIFY(!body->isVisible());
        QVERIFY(content && !content->property("activeOnBoard").toBool());
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reloaded(nullptr, directory.path());
        Scene restored(reloaded);
        QVERIFY2(restored.object, qPrintable(restored.errors));
        QCOMPARE(restored.object->property("widgetCount").toInt(), 1);
        auto *saved = visualChild(restored.window.contentItem(), "card-desk");
        QVERIFY(saved && saved->property("collapsed").toBool());
        QCOMPARE(saved->height(), header);
        QCOMPARE(saved->property("expandedHeight").toDouble(), 375.0);

        click(18);
        QCOMPARE(toggled.count(), 2);
        QTRY_COMPARE(card->height(), 375.0);
        // Reverse a fold mid-animation from the far edge beside the menu.
        click(card->width() - 4);
        QTest::qWait(40);
        click(card->width() / 2);
        QCOMPARE(toggled.count(), 4);
        QCOMPARE(selected.count(), 4);
        QTRY_COMPARE(card->height(), 375.0);
        QCOMPARE(reflows.count(), 0);
        QVERIFY(body->isVisible());
        QCOMPARE(card->position(), original);
        QCOMPARE(visualChild(scene.window.contentItem(), "card-desk"), card);
        QVERIFY(content);
        QCOMPARE(loader->property("item").value<QObject *>(), content.data());
        QVERIFY(content->property("activeOnBoard").toBool());
        const auto rows = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap()["idKey"].toString(), "desk");
        QCOMPARE(rows.first().toMap()["settings"].toMap()["caption"].toString(), "My PC");
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        QString error;
        const auto after = DesktopArchive::captureProfile(directory.path(), "default", error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(after["widgets"].toArray().size(), 1);
        const auto state = after["widgetState"].toObject()["desk"].toObject();
        QCOMPARE(state["collapsed"], QJsonValue(false));
        QCOMPARE(state["expandedHeight"].toDouble(), 375.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
        QVERIFY2(restored.warnings.isEmpty(), qPrintable(restored.warnings.join('\n')));
    }

    void widgetTitleKeepsMenuBodyAndDragSeparate()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default", "tools")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *card = visualChild(scene.window.contentItem(), "card-tools");
        QVERIFY(card);
        auto *button = visualChild(card, "cardMenuButton");
        auto *menu = card->findChild<QObject *>("widgetContextMenu");
        QVERIFY(button && menu);
        QTRY_COMPARE(card->opacity(), 1.0);
        scene.call("setViewZoom", {0.75});
        scene.call("centerOnWidgetId", {"tools"});
        QSignalSpy toggled(card, SIGNAL(collapsedChanged()));
        const auto title = card->mapToScene({75, 18}).toPoint();
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, card->mapToScene({80, 90}).toPoint());
        QCOMPARE(toggled.count(), 0);
        // The widget's scroll view owns its content. Bare card space selects it.
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, card->mapToScene({6, 90}).toPoint());
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), "tools");
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::ShiftModifier, title);
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::ControlModifier, title);
        QTest::mouseClick(&scene.window, Qt::MiddleButton, Qt::NoModifier, title);
        QCOMPARE(toggled.count(), 0);

        // Use real button hits. The menu sits above the right end of the title.
        auto clickItem = [&](QQuickItem *item) {
            QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(item->boundingRect().center()).toPoint());
        };
        clickItem(button);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(toggled.count(), 0);
        auto context = scene.engine.newQObject(menu);
        auto *toggle = qobject_cast<QQuickItem *>(context.property("itemAt").callWithInstance(context, {1}).toQObject());
        QVERIFY(toggle);
        QCOMPARE(toggle->property("text").toString(), "Collapse");
        clickItem(toggle);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(toggled.count(), 1);
        QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, title);
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(toggled.count(), 1);
        QCOMPARE(toggle->property("text").toString(), "Expand");
        clickItem(toggle);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(toggled.count(), 2);
        QTRY_COMPARE(card->height(), 300.0);

        const auto start = card->position();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, title);
        QTest::mouseMove(&scene.window, title + QPoint(24, 20), 20);
        QTest::mouseMove(&scene.window, title + QPoint(80, 50), 20);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, title + QPoint(80, 50));
        QVERIFY(card->position() != start);
        QCOMPARE(toggled.count(), 2);
        QCOMPARE(scene.object->property("widgetCount").toInt(), 1);

        // Sliding along a locked title is not a click, even if the pointer
        // never crosses the top or bottom edge of the title.
        scene.object->setProperty("editMode", false);
        const auto from = card->mapToScene({60, 18}).toPoint();
        const auto to = card->mapToScene({180, 18}).toPoint();
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(&scene.window, to, 20);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, to);
        QCOMPARE(toggled.count(), 2);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetTitleOnlyTogglesFrontCard()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        auto document = profile("default", "back");
        auto entries = document["widgets"].toList();
        auto front = entries.first().toMap();
        front["idKey"] = "front";
        entries.append(front);
        document["widgets"] = entries;
        QVERIFY(backend.saveProfile("default", document));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *top = visualChild(scene.window.contentItem(), "card-front");
        auto *bottom = visualChild(scene.window.contentItem(), "card-back");
        QVERIFY(top && bottom);
        QTRY_COMPARE(top->opacity(), 1.0);
        QSignalSpy hiddenToggle(bottom, SIGNAL(collapsedChanged()));
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, top->mapToScene({70, 18}).toPoint());
        QVERIFY(top->property("collapsed").toBool());
        QCOMPARE(hiddenToggle.count(), 0);
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), "front");
        QCOMPARE(scene.object->property("widgetCount").toInt(), 2);
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, top->mapToScene({70, 18}).toPoint());
        QTRY_COMPARE(top->height(), 300.0);
        scene.call("_persistCardMoved", {"back", 40, 120});
        const auto covered = bottom->mapToScene({6, 18}).toPoint();
        QVERIFY(top->contains(top->mapFromScene(covered)));
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, covered);
        QCOMPARE(hiddenToggle.count(), 0);
        QCOMPARE(scene.object->property("selectedWidgetId").toString(), "front");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void expandingWidgetRevealsItsBottom_data()
    {
        QTest::addColumn<bool>("animations");
        QTest::newRow("animated") << true;
        QTest::newRow("instant") << false;
    }

    void expandingWidgetRevealsItsBottom()
    {
        QFETCH(bool, animations);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveSetting("ui.menuAnimations", animations));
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
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, card->mapToScene({60, 18}).toPoint());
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

    void widgetWheelDuringInteraction_data()
    {
        QTest::addColumn<bool>("resize");
        QTest::addColumn<bool>("zoom");
        QTest::newRow("drag-pan") << false << false;
        QTest::newRow("resize-pan") << true << false;
        QTest::newRow("drag-zoom") << false << true;
        QTest::newRow("resize-zoom") << true << true;
    }

    void widgetWheelDuringInteraction()
    {
        QFETCH(bool, resize);
        QFETCH(bool, zoom);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        const auto id = scene.call("addWidget", {"Performance", 400, 260}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QTest::qWait(300);
        scene.call("applyDefaultView");
        scene.object->setProperty("snapToGrid", false);
        scene.object->setProperty("smoothZoom", true);
        scene.object->setProperty("zoomCoalesceWheel", true);
        card->setPosition({180, 130});
        card->setSize({300, 260});
        auto *handle = resize ? visualChild(card, "resizeHandle") : card;
        QVERIFY(handle);
        const auto grabbed = [&] { return handle->mapToScene(resize ? QPointF(18, 18) : QPointF(70, 18)); };
        const auto start = grabbed().toPoint();
        const auto cursor = start + QPoint(100, 80);
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&scene.window, start + QPoint(25, 25), 25);
        QTest::mouseMove(&scene.window, cursor, 25);
        const auto before = grabbed();
        const bool held = card->property("interacting").toBool() && !scene.object->property("edgePanning").toBool();
        QWheelEvent event(cursor, scene.window.mapToGlobal(cursor), {}, zoom ? QPoint(0, 120) : QPoint(-120, -120),
                          Qt::LeftButton, zoom ? Qt::ControlModifier : Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&scene.window, &event);
        // No mouse movement during the whole wheel animation. The next pointer
        // event must also use the new camera without jumping to a new anchor.
        const bool settled = QTest::qWaitFor([&] { return !scene.object->property("viewAnimating").toBool(); });
        const auto after = grabbed();
        const QPoint step(16, 12);
        QTest::mouseMove(&scene.window, cursor + step, 25);
        const auto moved = grabbed();
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, cursor + step);
        QVERIFY(held && event.isAccepted() && settled);
        if (zoom) {
            QVERIFY(qAbs(scene.object->property("zoom").toDouble() - 1.1) < 0.000001);
        } else {
            QCOMPARE(scene.object->property("offsetX").toDouble(), 60.);
            QCOMPARE(scene.object->property("offsetY").toDouble(), 60.);
        }
        QVERIFY2(QLineF(before, after).length() < 2, "Wheel detached the held widget from a stationary pointer");
        QVERIFY2(QLineF(before + step, moved).length() < 2, "Widget jumped on the first move after the wheel gesture");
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
        scene.object->setProperty("editMode", true);
        QTRY_VERIFY(handle->isVisible());
        scene.call("sizeSelected", {320, 400});
        QTRY_VERIFY(!bar->isVisible());
        scene.call("sizeSelected", {320, 180});
        QTRY_COMPARE(card->height(), 180.0);
        // Passive performance controls now fit. Force real overflow with
        // the two-row, minimum-width benchmark and both metrics visible.
        QTRY_VERIFY(!bar->isVisible());
        scene.call("sizeSelected", {240, 180});
        QTRY_COMPARE(card->width(), 240.0);
        QTRY_VERIFY(!bar->isVisible());
        QVERIFY(content->setProperty("benchmarking", true));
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
        QVERIFY(!target->property("collapsed").toBool());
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
        scene.call("selectWidget", {targetId});
        scene.call("sizeSelected", {320, 1600});
        target->setProperty("collapsed", true);
        QTRY_COMPARE(target->height(), target->property("headerHeight").toDouble());
        scene.call("centerOnWidgetId", {targetId});
        QCOMPARE(scene.object->property("currentCenterY").toDouble(), target->y() + target->height()/2);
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
        const auto defaultBackground = QColor::fromRgb(16, 21, 30, 153);
        QCOMPARE(backend.loadSetting("board.gridBgAlpha").toDouble(), 0.6);
        QCOMPARE(board->property("gridBgColor").value<QColor>(), defaultBackground);
        QCOMPARE(input->property("text").toString(), QString("rgba(16, 21, 30, 0.6)"));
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
        QCOMPARE(board->property("gridBgColor").value<QColor>(), defaultBackground);
        QVERIFY(!editor->property("invalidInput").toBool());
        QCOMPARE(input->property("text").toString(), QString("rgba(16, 21, 30, 0.6)"));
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
        QSignalSpy edgePanning(scene.object.get(), SIGNAL(edgePanningChanged()));
        QVERIFY(edgePanning.isValid());
        QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&scene.window, start + QPoint(30, 30), 25);
        QTest::mouseMove(&scene.window, start + QPoint(100, 80), 25);
        QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, start + QPoint(100, 80));
        QVERIFY(chip->position() != QPointF(40, 80));
        QCOMPARE(edgePanning.count(), 0);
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

    void smoothWheelZoomPreservesAnchorAndSettles()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = scene.object.get();
        QTRY_VERIFY(board->property("_loadedAfterSplash").toBool());
        QVERIFY(board->setProperty("smoothZoom", true));
        QVERIFY(board->setProperty("smoothZoomMs", 100));
        const auto zoom = [&] { return board->property("zoom").toDouble(); };
        const auto anchor = [&] {
            return QPointF(450 + board->property("offsetX").toDouble(),
                           320 + board->property("offsetY").toDouble()) / zoom();
        };
        const double start = zoom();
        const auto origin = anchor();
        scene.call("queueWheelZoom", {-120, 450, 320});
        scene.call("queueWheelZoom", {-120, 450, 320});
        QVERIFY(board->property("viewAnimating").toBool());
        QTRY_VERIFY(!board->property("viewAnimating").toBool());
        QVERIFY(qAbs(zoom() - start / 1.21) < 0.000001);
        QVERIFY(QLineF(anchor(), origin).length() < 0.01);
        scene.call("queueWheelZoom", {240, 450, 320});
        QTRY_VERIFY(!board->property("viewAnimating").toBool());
        QVERIFY(qAbs(zoom() - start) < 0.000001);
        QVERIFY(QLineF(anchor(), origin).length() < 0.01);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void wheelPanSmoothsBothAxesWithoutChangingDistance()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QVERIFY(backend.saveProfile("default", profile("default")));
        QVERIFY(backend.saveProfile("other", profile("other")));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        const QPoint pos(520, 260);
        const auto wheel = [&](QPoint angle, QPoint pixels = {}, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            QWheelEvent event(pos, scene.window.mapToGlobal(pos), pixels, angle,
                              Qt::NoButton, mods, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&scene.window, &event);
            QVERIFY(event.isAccepted());
        };
        const auto offset = [&] {
            return QPointF(scene.object->property("offsetX").toDouble(), scene.object->property("offsetY").toDouble());
        };
        const auto moving = [&] { return scene.object->property("wheelPanning").toBool(); };
        const auto origin = offset();
        bool intermediate = false;
        const auto observer = QObject::connect(&scene.window, &QQuickWindow::afterAnimating, [&] {
            const auto delta = offset() - origin;
            if (delta.x() > 0 && delta.x() < 60 && delta.y() > 0 && delta.y() < 60)
                intermediate = true;
        });
        wheel({-120, -120});
        QVERIFY(moving());
        QCOMPARE(offset(), origin);
        QTRY_VERIFY(!moving());
        QObject::disconnect(observer);
        QVERIFY(intermediate);
        QCOMPARE(offset(), origin + QPointF(60, 60));
        wheel({120, 120});
        QTRY_VERIFY(!moving());
        QCOMPARE(offset(), origin);

        // Multiple events in a single frame, including precise input with an
        // angle fallback, should apply each physical delta exactly once.
        wheel({0, -120}, {}, Qt::ShiftModifier);
        wheel({-120, 0}, {}, Qt::ShiftModifier);
        wheel({0, -120}, {-7, 9});
        wheel({}, {4, -6});
        wheel({15, -15});
        QTRY_VERIFY(!moving());
        QCOMPARE(offset(), origin + QPointF(115.5, 4.5));
        const auto start = offset();
        wheel({0, -480});
        QTRY_VERIFY(offset().y() > start.y());
        wheel({0, 480});
        QTRY_VERIFY(!moving());
        QCOMPARE(offset(), start);
        wheel({0, -120});
        scene.call("panBy", {17, -31});
        QVERIFY(!moving());
        QCOMPARE(offset(), start + QPointF(17, -31));
        scene.object->setProperty("zoomCoalesceWheel", false);
        scene.object->setProperty("smoothZoom", false);
        wheel({0, 120});
        const auto anchor = offset() + pos;
        wheel({0, 120}, {}, Qt::ControlModifier);
        QVERIFY(!moving());
        const double zoom = scene.object->property("zoom").toDouble();
        QVERIFY(zoom > 1.);
        QVERIFY(QLineF((offset() + pos) / zoom, anchor).length() < 0.01);
        const auto zoomed = offset();
        wheel({120, 0});
        QTRY_VERIFY(!moving());
        QCOMPARE(offset(), zoomed - QPointF(60, 0));
        wheel({0, -120});
        scene.call("fitToWidgets");
        QVERIFY(!moving());
        QCOMPARE(offset(), origin);
        wheel({-120, 120});
        QVERIFY(backend.saveSetting("profile.current", "other"));
        QTRY_COMPARE(scene.object->property("_activeProfileName").toString(), QString("other"));
        QTRY_VERIFY(!moving());
        QCOMPARE(offset(), origin);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void smoothWheelZoomKeepsEveryTickAndStopsWhenHidden()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        const QPoint cursor(560, 370);
        const auto wheel = [&](int angle) {
            QWheelEvent event(cursor, scene.window.mapToGlobal(cursor), {}, QPoint(0, angle),
                              Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(&scene.window, &event);
            QVERIFY(event.isAccepted());
        };
        const auto zoom = [&] { return scene.object->property("zoom").toDouble(); };
        const auto anchor = [&] {
            return (QPointF(scene.object->property("offsetX").toDouble(),
                            scene.object->property("offsetY").toDouble()) + cursor) / zoom();
        };
        const auto moving = [&] { return scene.object->property("viewAnimating").toBool(); };
        scene.object->setProperty("smoothZoom", true);
        scene.object->setProperty("smoothZoomMs", 120);
        for (const bool coalesce : {false, true}) {
            scene.object->setProperty("zoomCoalesceWheel", coalesce);
            const auto origin = anchor();
            wheel(120);
            wheel(120);
            wheel(120);
            QTRY_VERIFY(!moving());
            QVERIFY(qAbs(zoom() - 1.331) < 0.000001);
            QVERIFY(QLineF(anchor(), origin).length() < 0.01);
            wheel(-360);
            QTRY_VERIFY(!moving());
            QVERIFY(qAbs(zoom() - 1.0) < 0.000001);
            wheel(120);
            wheel(-120);
            QTRY_VERIFY(!moving());
            QVERIFY(qAbs(zoom() - 1.0) < 0.000001);
            QVERIFY(QLineF(anchor(), origin).length() < 0.01);
            wheel(240);
            QVERIFY(moving());
            scene.object->setProperty("visible", false);
            QVERIFY(!moving());
            QCOMPARE(scene.object->property("_wheelAccumDy").toDouble(), 0.);
            scene.object->setProperty("visible", true);
            QTRY_VERIFY(scene.object->property("visible").toBool());
        }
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

    void homeAssistantWidgetsLoadFromCatalogue()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QSet<QString> kinds;
        const auto catalogue = backend.widgetCatalogue();
        QVERIFY(catalogue.size() > 20);
        QTRY_VERIFY(backend.iconLibrary()->ready());
        for (const auto &value : catalogue) {
            const auto entry = value.toMap();
            const auto kind = entry["kind"].toString();
            QVERIFY(!kinds.contains(kind));
            QVERIFY2(!backend.iconLibrary()->pathFor(entry["icon"].toString()).isEmpty(), qPrintable(kind));
            if (!entry.contains("page"))
                QVERIFY2(!entry["pickerCategory"].toString().trimmed().isEmpty(), qPrintable(kind));
            kinds.insert(kind);
            if (!kind.startsWith("Ha")) continue;
            for (const auto *role : {"view", "editor", "body"}) {
                auto source = entry[role].toString();
                if (source.isEmpty()) continue;
                if (QString::fromLatin1(role) == "body") source.prepend("widgets/homeassistant/");
                QQmlComponent component(&scene.engine, QUrl(QStringLiteral(WHAT_DESKTOP_QML_URL) + source));
                QVERIFY2(component.isReady(), qPrintable(component.errorString()));
                std::unique_ptr<QObject> object(component.create());
                QVERIFY2(object, qPrintable(component.errorString()));
            }
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void deviceFaceUsesTheDisplayedEntity()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene face(backend, "widgets/homeassistant/DeviceFace.qml");
        QVERIFY2(face.object, qPrintable(face.errors));
        QVariantMap attrs{{"current_temperature", 0}, {"temperature", 20}, {"temperature_unit", "°C"}};
        QVariantMap row{{"domain", "climate"}, {"state", "heat"}, {"attributes", attrs}};
        QVariantMap tile{{"displayRow", row}, {"valueText", "heat"}, {"hasReading", true}};
        const auto update = [&] { face.object->setProperty("tile", tile); };
        update();
        QCOMPARE(face.object->property("headline").toString(), QString("0°C"));
        QVERIFY(face.object->property("caption").toString().contains("20°C"));

        tile["sourceBinding"] = QVariantMap{{"attribute", "current_temperature"}};
        tile["valueText"] = "0";
        update();
        QCOMPARE(face.object->property("headline").toString(), QString("0"));
        tile.remove("sourceBinding");
        tile["displayRow"] = QVariantMap{{"domain","media_player"}, {"state","playing"},
            {"attributes",QVariantMap{{"media_title","Night Drive"},{"media_artist","Mesa"}}}};
        tile["valueText"] = "playing";
        update();
        QCOMPARE(face.object->property("headline").toString(), QString("Night Drive"));
        QVERIFY(face.object->property("caption").toString().contains("Mesa"));
        tile["hasReading"] = false;
        update();
        QVERIFY(face.object->property("headline").toString().isEmpty());
        QVERIFY2(face.warnings.isEmpty(), qPrintable(face.warnings.join('\n')));
    }

    void desktopLimitsArePerHomeAndCountCombinedImports() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}}, QVariantMap{{"id","b"},{"enabled",true}}});
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        for (const QString &site : {QStringLiteral("a"), QStringLiteral("b")}) {
            home.setRoute(site, site + "-test");
            for (int i = 1; i <= 129; ++i) {
                const QVariantMap binding{{"entity_id",QString("sensor.lab_%1").arg(i)}};
                const auto watch = home.watch(site, binding);
                QCOMPARE(watch.contains("handle"), i <= 128);
                QCOMPARE(watch.value("atCapacity").toBool(), i == 129);
                QCOMPARE(home.houses_[site].readings.size(), qMin(i,128));
            }
        }
        QTRY_COMPARE(requests.size(), 2);
        for (const auto &request : std::as_const(requests))
            QCOMPARE(request[2].toJsonObject()["bindings"].toArray().size(), 128);
        for (const int count : {511, 512, 513}) {
            QString yaml = "views:\n  - title: Lab\n    badges:\n      - sensor.lab_1\n    cards:\n"
                           "      - type: entities\n        entities:\n";
            for (int i = 0; i < count - 2; ++i)
                yaml += QString("          - sensor.lab_%1\n").arg(i);
            const auto reply = backend.parseLovelaceYaml(yaml);
            const auto error = reply["error"].toString();
            if (count == 513) {
                QVERIFY2(error.contains("512"), qPrintable(error));
                continue;
            }
            QVERIFY2(error.isEmpty(), qPrintable(error));
            const auto doc = QJsonObject::fromVariantMap(reply["document"].toMap());
            QVERIFY(!doc.isEmpty());
            QCOMPARE(backend.parseLovelaceYaml(backend.lovelaceYaml(doc))["document"], reply["document"]);
        }
    }

    void desktopMediaSwitchRejectsDelayedArtworkAndActions() {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}}, QVariantMap{{"id","b"},{"enabled",true}}});
        home.setRoute("a","first"); home.setRoute("b","second");
        DesktopBackend backend(nullptr, dir.path(), &home);
        const auto settings = [](const QString &site) {
            const QVariantMap source{{"installationId",site},{"entityId","media_player.room"}};
            auto action = source;
            action.insert("service","media_player.media_pause");
            return QVariantMap{{"display",source},{"action",action}};
        };
        const QVariantMap def{{"kind","HaMedia"},{"control",true},{"body","controls/DeviceTile.qml"}};
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",def},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"inCard",true},{"width",360},{"height",156},{"widgetSettings",settings("a")}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto request = [&](const QString &site, const QString &op) {
            for (const auto &args : std::as_const(requests)) {
                const auto msg = args[2].toJsonObject();
                if (args[0].toString() == site && msg["op"] == op && (op != "subscribe" || !msg["bindings"].toArray().isEmpty()))
                    return msg["id"].toString();
            }
            return QString();
        };
        const QVariantMap pause{{"id","media_player.media_pause"},{"label","Pause"}};
        const auto deliver = [&](const QString &site, const QString &route, const QString &name) {
            QVariantMap row{{"domain","media_player"},{"entity_id","media_player.room"},{"state","playing"},
                            {"attributes",QVariantMap{{"media_title",name}}},{"actions",QVariantList{pause}},{"available",true}};
            if (site == "a") row["artwork"] = QVariantMap{{"registry_id","cover"},{"entity_id","image.cover"},{"revision","1"}};
            home.receiveMessage(site,route,{{"type","desktop_result"},{"ok",true},{"id",request(site,"subscribe")},{"rows",QVariantList{row}}});
        };
        auto *root = scene.window.contentItem();
        QTRY_VERIFY(!request("a","subscribe").isEmpty());
        deliver("a","first","Private A");
        QTRY_VERIFY(!request("a","detail").isEmpty());
        const QString stale = request("a","detail");
        QTRY_VERIFY(visualChild(root, "desktopMediaArtwork"));
        scene.object->setProperty("widgetSettings",settings("b"));
        QTRY_VERIFY(!request("b","subscribe").isEmpty());
        deliver("b","second","Track B");
        home.setRoute("a",{}); home.setRoute("a","replacement");
        for (const auto &route : {"first","replacement","second"})
            home.receiveMessage(QString(route) == "second" ? "b" : "a",route,
                {{"type","desktop_result"},{"id",stale},{"ok",true},{"data",QVariantMap{{"image","data:image/png;base64,A"}}}});
        QTRY_VERIFY(!visualChild(root, "desktopMediaArtwork"));
        auto *headline = visualChild(root, "desktopDeviceState");
        QVERIFY(headline);
        QCOMPARE(headline->property("text").toString(), QString("Track B"));
        QVERIFY(scene.object->property("canAct").toBool());
        scene.call("run", {scene.engine.toScriptValue(pause),scene.engine.newObject(),false});
        QVERIFY(request("a","action").isEmpty());
        const QString command = request("b","action");
        QVERIFY(!command.isEmpty());
        QCOMPARE(scene.object->property("pending").toString(),command);
        home.receiveMessage("a","replacement",{{"type","desktop_result"},{"id",command},{"ok",true}});
        QCOMPARE(scene.object->property("pending").toString(),command);
        home.receiveMessage("b","second",{{"type","desktop_result"},{"id",command},{"ok",false},{"message","Denied"}});
        QVERIFY(scene.object->property("actionFailed").toBool());
        QCOMPARE(scene.object->property("feedback").toString(),QString("Denied"));
        auto *status = visualChild(root, "desktopEntityActionStatus");
        QVERIFY(status && status->isVisible());
        QCOMPARE(status->property("text").toString(), QString("Denied"));
        scene.object->setProperty("board",QVariantMap{{"editing",true}});
        const auto previous = requests.size();
        scene.call("run", {scene.engine.toScriptValue(pause),scene.engine.newObject(),false});
        QCOMPARE(requests.size(),previous);
        scene.object->setProperty("board",QVariantMap{{"editing",false}});
        const QVariantMap retired{{"domain","media_player"},{"entity_id","media_player.room"},
            {"available",false},{"state","unavailable"},{"message","No longer shared"}};
        home.receiveMessage("b","second",{{"type","desktop_states"},{"id",request("b","subscribe")},
            {"rows",QVariantList{retired}}});
        QTRY_COMPARE(scene.object->property("statusText").toString(), QString("No longer shared"));
        QCOMPARE(scene.object->property("actionStatus").toString(), QString("No longer shared"));
        QVERIFY(!scene.object->property("canAct").toBool());
        QVERIFY(!status->isVisible());

        // A separate control target still needs its own warning.
        requests.clear();
        auto split = settings("a");
        split["action"] = settings("b")["action"];
        scene.object->setProperty("widgetSettings",split);
        QTRY_VERIFY(!request("a","subscribe").isEmpty());
        home.receiveMessage("a","replacement",{{"type","desktop_result"},{"id",request("a","subscribe")},
            {"ok",true},{"rows",QVariantList{retired}}});
        QTRY_VERIFY(scene.object->property("separateTarget").toBool());
        QTRY_COMPARE(scene.object->property("statusText").toString(), QString("No longer shared"));
        QTRY_COMPARE(status->property("text").toString(), QString("No longer shared"));
        QVERIFY(status->isVisible());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void missingDeviceNumberIsNotZero()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene device(backend, "widgets/homeassistant/DeviceFace.qml");
        QVERIFY2(device.object, qPrintable(device.errors));
        for (const QVariant &temperature : QVariantList{QString("  "), false, QVariantList{}, 0.0}) {
            const QVariantMap attrs{{"current_temperature",temperature},{"temperature_unit","°C"}};
            const QVariantMap row{{"domain","climate"},{"state","heat"},{"attributes",attrs}};
            const QVariantMap tile{{"displayRow",row},{"hasReading",true},{"valueText","heat"}};
            device.object->setProperty("tile",tile);
            QCOMPARE(device.object->property("headline").toString(),
                     temperature.typeId() == QMetaType::Double ? QStringLiteral("0°C") : QStringLiteral("Heat"));
        }
        QVERIFY2(device.warnings.isEmpty(), qPrintable(device.warnings.join('\n')));
    }

    void thermostatStepperUsesTheActionTargetAndGrantedBounds()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene device(backend, "widgets/homeassistant/controls/DeviceTile.qml");
        QVERIFY2(device.object, qPrintable(device.errors));
        const QVariantMap action{{"id","climate.set_temperature"},{"label","Set temperature"},
            {"fields",QVariantList{QVariantMap{{"name","temperature"},{"type","number"},{"min",16},{"max",26},{"step",0.5}}}}};
        QVariantMap actionRow{{"domain","climate"},{"attributes",QVariantMap{{"temperature",25.75}}},
                              {"actions",QVariantList{action}}};
        device.engine.globalObject().setProperty("testSetpoint", -1);
        auto received = device.engine.evaluate("((action,data) => { testSetpoint = data.temperature; })");
        QVariantMap tile{{"displayRow",QVariantMap{{"domain","sensor"},{"state","10"}}},{"hasReading",true},
                         {"valueText","10"},{"actionRow",actionRow},{"actionContext","home/heater"},
                         {"actionBinding",QVariantMap{{"service","climate.set_temperature"}}},{"descriptor",action},
                         {"canAct",true},{"run",QVariant::fromValue(received)}};
        device.object->setProperty("tile",tile);
        QVERIFY(device.object->property("stepper").toBool());
        device.call("adjustTemperature",{1});
        QCOMPARE(device.engine.globalObject().property("testSetpoint").toNumber(), 26.0);
        tile["canAct"] = false;
        device.object->setProperty("tile",tile);
        device.call("adjustTemperature",{-1});
        QCOMPARE(device.engine.globalObject().property("testSetpoint").toNumber(), 26.0);
        actionRow["actions"] = QVariantList{};
        tile["actionRow"] = actionRow;
        device.object->setProperty("tile",tile);
        QVERIFY(!device.object->property("stepper").toBool());
        QVERIFY2(device.warnings.isEmpty(), qPrintable(device.warnings.join('\n')));
    }

    void namedSwitchUsesTheConfiguredAction() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "widgets/homeassistant/controls/ToggleTile.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *button = visualChild(scene.window.contentItem(), "desktopDirectionalSwitch");
        auto *toggle = visualChild(scene.window.contentItem(), "desktopToggleSwitch");
        QVERIFY(button && toggle);
        const QVariantMap off{{"id","switch.turn_off"},{"label","Turn off"}};
        const QVariantMap flip{{"id","switch.toggle"},{"label","Toggle"}};
        QVariantMap tile{{"canAct",true},{"hasReading",true},{"valueText","off"},
            {"actionRow",QVariantMap{{"state","off"},{"actions",QVariantList{flip, off}}}},
            {"descriptor",off},{"run",QVariant::fromValue(scene.engine.evaluate("((a) => { sent = a.id; })"))}};
        scene.engine.globalObject().setProperty("sent", "");
        scene.object->setProperty("tile", tile);
        QVERIFY(button->isVisible() && button->isEnabled() && !toggle->isVisible());
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QCOMPARE(scene.engine.globalObject().property("sent").toString(), QString("switch.turn_off"));
        tile["descriptor"] = flip;
        scene.object->setProperty("tile", tile);
        QVERIFY(toggle->isVisible() && toggle->isEnabled() && !button->isVisible());
        QVERIFY(QMetaObject::invokeMethod(toggle, "clicked"));
        QCOMPARE(scene.engine.globalObject().property("sent").toString(), QString("switch.toggle"));
        tile["descriptor"] = QVariantMap{};
        scene.object->setProperty("tile", tile);
        QVERIFY(!toggle->isEnabled() && !button->isEnabled());
        tile["descriptor"] = QVariantMap{{"id","switch.reload"}};
        scene.object->setProperty("tile", tile);
        QVERIFY(!toggle->isEnabled() && !button->isEnabled());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void activeTimerCountsDownAndPausedTimerKeepsItsReportedValue() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "widgets/homeassistant/DeviceFace.qml");
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto end = QDateTime::currentDateTimeUtc().addMSecs(2500).toString(Qt::ISODateWithMs);
        QVariantMap row{{"domain","timer"},{"state","active"},
                        {"attributes",QVariantMap{{"remaining","0:10:00"},{"finishes_at",end}}}};
        QVariantMap tile{{"displayRow",row},{"valueText","Active"},{"activeOnBoard",true},{"hasReading",true}};
        scene.object->setProperty("tile", tile);
        const auto initial = scene.object->property("headline").toString();
        QVERIFY2(initial.startsWith("0:00:0") && initial != "0:00:00", qPrintable(initial));
        QTRY_COMPARE_WITH_TIMEOUT(scene.object->property("headline").toString(), QString("0:00:00"), 6000);
        row["state"] = "paused";
        row["attributes"] = QVariantMap{{"remaining","0:00:17"}};
        tile["displayRow"] = row;
        scene.object->setProperty("tile", tile);
        QCOMPARE(scene.object->property("headline").toString(), QString("0:00:17"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void compactSwitchUsesItsOwnSizeOnCreateResizeAndReload()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto id = scene.call("addWidget", {"HaToggle"}).toString();
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QCOMPARE(card->height(), 104.0);
        scene.call("sizeSelected", {320, 20});
        QCOMPARE(card->height(), 88.0);
        const auto snapshot = scene.call("getWidgetsSnapshot");
        scene.call("applyWidgetsSnapshot", {snapshot});
        card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QCOMPARE(card->height(), 88.0);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void mediaTileUsesTheConfiguredTargetForItsVolumeSlider()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene device(backend, "widgets/homeassistant/controls/DeviceTile.qml");
        QVERIFY2(device.object, qPrintable(device.errors));
        device.engine.globalObject().setProperty("testVolume", -1);
        device.engine.globalObject().setProperty("lastService", "");
        const QVariantMap field{{"name", "volume_level"}, {"type", "number"}, {"required", true},
                                {"min", 0}, {"max", 1}, {"step", 0.01}};
        const QVariantMap volume{{"id", "media_player.volume_set"}, {"label", "Set volume"}, {"fields", QVariantList{field}}};
        const QVariantMap stop{{"id", "media_player.media_stop"}, {"label", "Stop"}};
        const QVariantMap target{{"domain", "media_player"}, {"actions", QVariantList{stop, volume}},
                                 {"attributes", QVariantMap{{"volume_level", 0.42}}}};
        QVariantMap tile{{"actionContext", "second/tv"}, {"descriptor", volume}, {"canAct", true},
                         {"actionBinding", QVariantMap{{"service", "media_player.volume_set"}}}, {"actionRow", target},
                         {"displayRow", QVariantMap{{"domain", "sensor"}}},
                         {"previewValue", QVariant::fromValue(device.engine.evaluate("((a, f, v) => v)"))},
                         {"grantedEntityAction", QVariant::fromValue(device.engine.evaluate("(a => a)"))},
                         {"run", QVariant::fromValue(device.engine.evaluate("((a, d) => { lastService = a.id; if (d.volume_level !== undefined) testVolume = d.volume_level; })"))}};
        device.object->setProperty("tile", tile);
        auto *slider = visualChild(device.window.contentItem(), "desktopSlider-media_player.volume_set");
        QVERIFY(slider);
        QCOMPARE(slider->property("reading").toDouble(), 0.42);
        auto *more = visualChild(device.window.contentItem(), "desktopAdditionalControls");
        QVERIFY(more);
        QVERIFY(QMetaObject::invokeMethod(more, "activated", Q_ARG(int, 0)));
        QCOMPARE(device.engine.globalObject().property("lastService").toString(), "media_player.media_stop");
        QVERIFY(slider->isVisible());
        QVERIFY(QMetaObject::invokeMethod(slider, "committed", Q_ARG(double, 0.55)));
        QCOMPARE(device.engine.globalObject().property("testVolume").toNumber(), 0.55);
        tile["canAct"] = false;
        device.object->setProperty("tile", tile);
        QVERIFY(!slider->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(slider, "committed", Q_ARG(double, 0.8)));
        QCOMPARE(device.engine.globalObject().property("testVolume").toNumber(), 0.55);
        QVERIFY2(device.warnings.isEmpty(), qPrintable(device.warnings.join('\n')));
    }

    void homeAssistantControlsReflectCurrentAttributes()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVariantMap cover{
            {"actionRow", QVariantMap{{"domain","cover"},{"state","open"},{"attributes",QVariantMap{{"current_position",65}}}}},
            {"primaryField",QVariantMap{{"name","position"},{"min",0},{"max",100}}},
            {"canAct",true},{"hasReading",true},{"valueText","Open"}
        };
        Scene slider(backend, "widgets/homeassistant/controls/SliderTile.qml");
        QVERIFY2(slider.object, qPrintable(slider.errors));
        cover["previewValue"] = QVariant::fromValue(slider.engine.evaluate("((action, field, reported) => reported)"));
        slider.object->setProperty("tile", cover);
        QCOMPARE(slider.object->property("reading").toInt(),65);
        cover["run"] = QVariant::fromValue(slider.engine.evaluate("(function() {})"));
        slider.object->setProperty("tile", cover);
        slider.object->setProperty("width", 320);
        slider.object->setProperty("height", 100);
        auto *level = visualChild(slider.window.contentItem(), "desktopEntitySlider");
        QVERIFY(level);
        QTRY_VERIFY(level->width() > 250);
        const auto at = [&](double fraction) {
            return level->mapToScene({level->width() * fraction, level->height() / 2}).toPoint();
        };
        QSignalSpy committed(level, SIGNAL(committed(double)));
        QVERIFY(committed.isValid());
        QTest::mousePress(&slider.window, Qt::LeftButton, Qt::NoModifier, at(0.65));
        QTest::mouseMove(&slider.window, at(0.80));
        QTRY_VERIFY(level->property("pressed").toBool() && level->property("value").toDouble() > 75);
        const double dragged = level->property("value").toDouble();
        cover["actionRow"] = QVariantMap{{"domain","cover"},{"state","open"},{"attributes",QVariantMap{{"current_position",20}}}};
        slider.object->setProperty("tile", cover);
        QCOMPARE(slider.object->property("reading").toInt(),20);
        QCOMPARE(level->property("value").toDouble(), dragged);
        QTest::mouseRelease(&slider.window, Qt::LeftButton, Qt::NoModifier, at(0.80));
        QCOMPARE(committed.count(), 1);
        QCOMPARE(committed.first().first().toDouble(), dragged);
        const auto checkReportedValue = [&](const QString &domain, const QString &field,
                                            const QString &attribute, double reported) {
            cover["primaryField"] = QVariantMap{{"name", field}, {"min", 0}, {"max", 100}};
            cover["actionRow"] = QVariantMap{{"domain", domain}, {"attributes", QVariantMap{{attribute, reported}}}};
            cover["actionContext"] = field;
            slider.object->setProperty("tile", cover);
            QCOMPARE(slider.object->property("reading").toDouble(), reported);
            QTRY_COMPARE(level->property("value").toDouble(), reported);
        };
        checkReportedValue("cover", "tilt_position", "current_tilt_position", 68);
        checkReportedValue("media_player", "seek_position", "media_position", 76);
        const auto checkOption = [&](const QString &domain, const QString &field,
                                     const QString &state, const QVariantMap &attributes) {
            const QStringList options{"Other","Selected"};
            QVariantMap tile{
                {"actionRow",QVariantMap{{"domain",domain},{"state",state},{"attributes",attributes}}},
                {"primaryField",QVariantMap{{"name",field},{"options",options}}},
                {"canAct",true},{"hasReading",true},{"valueText",state}
            };
            Scene scene(backend, "widgets/homeassistant/controls/SelectTile.qml", {{"tile",tile}});
            QVERIFY2(scene.object, qPrintable(scene.errors));
            auto *choice = scene.object->findChild<QObject *>("desktopEntityChoice");
            QVERIFY(choice);
            QCOMPARE(choice->property("currentIndex").toInt(),1);
            QCOMPARE(choice->property("displayText").toString(),"Selected");
            QSignalSpy modelChanges(choice, SIGNAL(modelChanged()));
            QVERIFY(modelChanges.isValid());
            tile["valueText"] = "Updated";
            scene.object->setProperty("tile", tile);
            QCOMPARE(modelChanges.count(), 0);
            tile["primaryField"] = QVariantMap{{"name",field},{"options",QStringList{"Other","Selected","New"}}};
            scene.object->setProperty("tile", tile);
            QCOMPARE(choice->property("count").toInt(), 3);
            QCOMPARE(modelChanges.count(), 1);
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        };
        checkOption("media_player","source","playing",{{"source","Selected"}});
        checkOption("fan","preset_mode","on",{{"preset_mode","Selected"}});
        checkOption("climate","hvac_mode","Selected",{});
        checkOption("input_select","option","Selected",{});
        checkOption("remote","activity","on",{{"current_activity","Selected"}});
        QVERIFY2(slider.warnings.isEmpty(),qPrintable(slider.warnings.join('\n')));
    }

    void newLightWidgetsUseTheCompactLightHeight()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QVariantMap site{{"id", "home"}, {"name", "Home"}, {"enabled", true}};
        home.setInstallations({site});
        home.setRoute("home", "route");
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const QVariantMap light{{"entity_id", "light.desk"}, {"domain", "light"}, {"name", "Desk light"}};
        const auto fromMenu = scene.call("addWidget", {"HaLight"}).toString();
        const auto fromBrowser = scene.call("addEntityWidget", {scene.engine.toScriptValue(site),
            scene.engine.toScriptValue(light), QJSValue(), false}).toString();
        auto *menuCard = visualChild(scene.window.contentItem(), "card-" + fromMenu);
        auto *browserCard = visualChild(scene.window.contentItem(), "card-" + fromBrowser);
        QVERIFY(menuCard && browserCard);
        QCOMPARE(menuCard->height(), browserCard->height());
        QVERIFY(menuCard->height() <= 160 && menuCard->height() >= menuCard->property("minimumCardHeight").toInt());
        const QVariantMap thermostat{{"entity_id", "climate.radiator"}, {"domain", "climate"}};
        QVERIFY(scene.call("initialEntityHeight", {scene.engine.toScriptValue(thermostat)}).toNumber() > menuCard->height());
    }

    void automaticWidgetTitleFollowsHomeUntilRenamed()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QVariantMap site{{"id","home"},{"name","Home"},{"enabled",true}};
        home.setInstallations({site});
        home.setRoute("home", "route");
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap entity{{"entity_id","binary_sensor.door"},{"domain","binary_sensor"},{"name","Door"}};
        const auto id = scene.call("addEntityWidget", {scene.engine.toScriptValue(site), scene.engine.toScriptValue(entity),
                                                        QJSValue(), false}).toString();
        QVERIFY(!id.isEmpty());
        auto *card = visualChild(scene.window.contentItem(), "card-" + id);
        QVERIFY(card);
        QCOMPARE(card->property("title").toString(), "Door");
        QVERIFY(card->height() >= scene.call("minimumCardHeight", {"HaEntity"}).toNumber());
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.first()[2].toJsonObject()["id"].toString();
        auto update = [&](const QString &type, const QString &name) {
            auto row = entity;
            row["name"] = name;
            row["state"] = "on";
            home.receiveMessage("home", "route", {{"type",type},{"id",subscription},{"ok",true},{"rows",QVariantList{row}}});
        };
        update("desktop_result", "Front door");
        QTRY_COMPARE(card->property("title").toString(), "Front door");
        scene.call("updateWidgetTitle", {id, "Entrance"});
        update("desktop_states", "Porch");
        QCOMPARE(card->property("title").toString(), "Entrance");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void homeAssistantWidgetRebindsCurrentEntity()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}, {"connected", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {{"activeOnBoard", true}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        const auto select = [&](const QString &name) {
            const QVariantMap display{{"installationId", "home"}, {"entityId", "light." + name},
                                      {"registryId", "registry-" + name}};
            widget.object->setProperty("widgetSettings", QVariantMap{{"display", display}});
        };
        const auto nextSubscription = [&](const QString &name, const QString &state) {
            QTRY_COMPARE(requests.size(), 1);
            const auto request = requests.takeFirst().at(2).toJsonObject();
            const QJsonObject binding{{"entity_id", "light." + name}, {"registry_id", "registry-" + name}};
            QCOMPARE(request.value("op").toString(), "subscribe");
            QCOMPARE(request.value("bindings").toArray(), QJsonArray{binding});
            auto row = binding;
            row.insert("state", state);
            home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"ok", true},
                                {"id", request.value("id")}, {"rows", QJsonArray{row}}}.toVariantMap());
            QCOMPARE(widget.object->property("valueText").toString(), state);
        };

        select("first");
        QCOMPARE(widget.object->property("statusText").toString(), QStringLiteral("Waiting for entity…"));
        nextSubscription("first", "on");
        select("second");
        QVERIFY(!widget.object->property("hasReading").toBool());
        QCOMPARE(widget.object->property("statusText").toString(), QStringLiteral("Waiting for entity…"));
        nextSubscription("second", "off");
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void historyHoverUsesRecordedSamples()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "widgets/homeassistant/details/HistoryTile.qml",
                    {{"width", 300}, {"height", 110}, {"showReading", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto chartHour = [&] {
            return scene.object->property("windowEnd").toDouble() - scene.object->property("windowStart").toDouble();
        };
        QCOMPARE(chartHour(), 3600000.);
        scene.object->setProperty("detailData", QVariantMap{{"start", "1970-01-01T00:00:00Z"},
            {"end", "1970-01-01T00:30:00Z"}});
        QCOMPARE(scene.object->property("windowStart").toDouble(), 0.);
        QCOMPARE(chartHour(), 1800000.);
        scene.object->setProperty("detailData", QVariantMap{{"start", ""}, {"end", ""}});
        QCOMPARE(chartHour(), 3600000.);
        auto *plot = scene.object->findChild<QQuickItem *>("historyPlot");
        auto *label = scene.object->findChild<QQuickItem *>("historyHoverLabel");
        QVERIFY(plot && label);
        QVERIFY(QTest::qWaitForWindowExposed(&scene.window));
        QTRY_VERIFY(plot->width() >= 290 && plot->height() > 0);
        const auto setPoints = [&](const QVariantList &points) {
            scene.object->setProperty("detailData", QVariantMap{{"points", points},
                {"start", "2026-12-04T12:00:00Z"}, {"end", "2026-12-04T13:00:00Z"}});
        };
        const auto move = [&](double fraction) {
            QTest::mouseMove(&scene.window, plot->mapToScene({plot->width() * fraction, plot->height() / 2}).toPoint());
        };
        const QString start = "2026-12-04T12:00:00Z", middle = "2026-12-04T12:08:00Z", end = "2026-12-04T12:59:00Z";
        const QVariantMap first{{"time", start}, {"value", -2.5}, {"unit", "°C"}};
        const QVariantMap second{{"time", middle}, {"value", 0}, {"unit", "°F"}};
        const QVariantMap last{{"time", end}, {"value", "317"}};
        setPoints({first, QVariantMap{{"value", 1}}, last});
        QCOMPARE(scene.object->property("history").value<QJSValue>().property("segments").property("length").toInt(), 2);
        const auto expected = [](const QString &value, const QString &iso) {
            return value + " · " + QDateTime::fromString(iso, Qt::ISODate).toLocalTime().toString("HH:mm:ss");
        };
        setPoints({first, second, last});
        QTest::mouseMove(&scene.window, QPoint(800, 600));
        move(0.02);
        QTRY_COMPARE(label->property("text").toString(), expected("-2.5 °C", start));
        move(0.1); // Irregular sample times put zero here despite its early position in the array.
        QTRY_COMPARE(label->property("text").toString(), expected("0 °F", middle));
        move(0.99);
        QTRY_COMPARE(label->property("text").toString(), expected("317", end));
        auto *bubble = label->parentItem();
        QVERIFY(bubble->x() >= 0 && bubble->x() + bubble->width() <= plot->width());
        setPoints({second});
        move(8.0 / 60);
        QTRY_COMPARE(label->property("text").toString(), expected("0 °F", middle));
        move(0.9);
        QTRY_VERIFY(!label->isVisible());
        const QVariantMap freezeC{{"time", start}, {"value", 0}, {"unit", "°C"}};
        const QVariantMap freezeF{{"time", middle}, {"value", 32}, {"unit", "°F"}};
        setPoints({QVariantMap{{"time", start}, {"value", 20}, {"unit", "°C"}, {"temperature_delta", true}},
                   QVariantMap{{"time", middle}, {"value", 36}, {"unit", "°F"}, {"temperature_delta", true}},
                   QVariantMap{{"time", end}, {"value", 20}, {"unit", "K"}, {"temperature_delta", true}}});
        const auto margins = scene.object->property("history").value<QJSValue>().property("segments").property(0);
        QCOMPARE(margins.property("length").toInt(), 3);
        for (int i = 0; i < 3; ++i)
            QCOMPARE(margins.property(i).property("y").toNumber(), 20.0);
        setPoints({freezeC, freezeF, QVariantMap{{"time", "2026-12-04T12:11:00Z"}, {"value", QVariant()}},
                   QVariantMap{{"time", end}, {"value", 10}, {"unit", "°C"}}});
        const auto segments = scene.object->property("history").value<QJSValue>().property("segments");
        QCOMPARE(segments.property("length").toInt(), 2);
        QCOMPARE(segments.property(0).property(0).property("y").toNumber(),
                 segments.property(0).property(1).property("y").toNumber());
        move(0.5);
        QTRY_VERIFY(!label->isVisible());
        QTest::mouseMove(&scene.window, QPoint(800, 600));
        QTRY_VERIFY(!label->isVisible());
        setPoints({});
        move(0.5);
        QTRY_VERIFY(!label->isVisible());
    }

    void homeAssistantLightShowsStateOrReason()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap display{{"installationId", "home"}, {"entityId", "light.led_helper"}};
        const QVariantMap definition{{"control", true}, {"body", "controls/DeviceTile.qml"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"board", QVariantMap{{"editing", false}}},
                      {"definition", definition}, {"widgetSettings", QVariantMap{{"display", display}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        const auto status = [&] { return widget.object->property("statusText").toString(); };
        QCOMPARE(status(), QStringLiteral("Waiting for entity…"));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst().at(2).toJsonObject().value("id").toString();
        auto *reading = visualChild(widget.window.contentItem(), "desktopDeviceState");
        QVERIFY(reading);
        const auto deliver = [&](const QString &type, QJsonObject row) {
            row.insert("entity_id", "light.led_helper");
            row.insert("domain", "light");
            home.receiveMessage("home", "route", QJsonObject{{"type", type}, {"id", id}, {"ok", true},
                                {"rows", QJsonArray{row}}}.toVariantMap());
        };
        deliver("desktop_result", {{"state", "unknown"}, {"available", false}});
        QCOMPARE(status(), QStringLiteral("State unknown in Home Assistant."));
        QVERIFY(!reading->isVisible());
        QVERIFY(widget.object->property("actionStatus").toString().isEmpty());
        deliver("desktop_states", {{"state", "unavailable"}, {"available", false}});
        QCOMPARE(status(), QStringLiteral("Entity unavailable in Home Assistant."));
        deliver("desktop_states", {{"state", "off"}, {"available", true}});
        QVERIFY(status().isEmpty());
        QVERIFY(reading->isVisible());
        QCOMPARE(reading->property("text").toString(), "Off");
        deliver("desktop_states", {{"state", "on"}, {"available", true}});
        QCOMPARE(reading->property("text").toString(), "On");
        display.insert("attribute", "brightness");
        widget.object->setProperty("widgetSettings", QVariantMap{{"display", display}});
        QVERIFY(status().contains("brightness"));
        QVERIFY(!reading->isVisible());
        deliver("desktop_states", {{"state", "on"}, {"attributes", QJsonObject{{"brightness", 0}}}});
        QVERIFY(status().isEmpty());
        QCOMPARE(reading->property("text").toString(), "0");

        // A never-pressed button can be controlled despite reporting an unknown state.
        const QVariantMap action{{"installationId", "home"}, {"entityId", "button.desk"}, {"service", "button.press"}};
        widget.object->setProperty("widgetSettings", QVariantMap{{"action", action}});
        QTRY_COMPARE(requests.size(), 1);
        const auto buttonId = requests.takeFirst().at(2).toJsonObject().value("id").toString();
        const QJsonObject button{{"entity_id", "button.desk"}, {"domain", "button"}, {"state", "unknown"},
                                 {"available", true}, {"actions", QJsonArray{QJsonObject{{"id", "button.press"}, {"label", "Press"}}}}};
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"id", buttonId},
                            {"ok", true}, {"rows", QJsonArray{button}}}.toVariantMap());
        QVERIFY(status().isEmpty());
        QVERIFY(widget.object->property("canAct").toBool());
        widget.object->setProperty("widgetSettings", QVariantMap{{"display", action}, {"action", action}});
        QTRY_VERIFY(status().isEmpty());
        QVERIFY(widget.object->property("canAct").toBool());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void homeAssistantLightUsesOneBindingAndOnlyGrantedControls()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "first"}, {"enabled", true}},
                               QVariantMap{{"id", "second"}, {"enabled", true}}});
        home.setRoute("first", "first-route");
        home.setRoute("second", "second-route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap display{{"installationId", "second"}, {"entityId", "light.desk"}, {"registryId", "lamp-reg"}};
        const QVariantMap definition{{"kind", "HaLight"}, {"control", true}, {"body", "controls/LightTile.qml"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"width", 320}, {"height", 170},
                      {"board", QVariantMap{{"editing", false}}}, {"definition", definition},
                      {"widgetSettings", QVariantMap{{"display", display}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst();
        QCOMPARE(subscription[0].toString(), "second");
        const auto id = subscription[2].toJsonObject().value("id").toString();
        const QJsonArray controls{QJsonObject{{"id", "light.turn_on"}, {"fields", QJsonArray{
                                  QJsonObject{{"name", "brightness_pct"}, {"type", "number"}}}}},
                                  QJsonObject{{"id", "light.turn_off"}}};
        QJsonObject row{{"entity_id", "light.renamed_desk"}, {"registry_id", "lamp-reg"}, {"domain", "light"},
                        {"state", "off"}, {"available", true}, {"attributes", QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}}}}};
        const auto deliver = [&](const QString &type) {
            home.receiveMessage("second", "second-route", QJsonObject{{"type", type}, {"ok", true}, {"id", id},
                                {"rows", QJsonArray{row}}}.toVariantMap());
        };
        auto adjust = [&](const QString &service, const QVariantMap &data = {}) {
            return widget.call("runLightAction", {service, widget.engine.toScriptValue(data)}).toBool();
        };
        deliver("desktop_result");
        QVERIFY(widget.object->property("hasReading").toBool());
        QCOMPARE(widget.object->property("actionStatus").toString(), QStringLiteral("View only"));
        QVERIFY(requests.isEmpty());
        QVERIFY(!adjust("light.turn_on"));
        row["actions"] = controls;
        deliver("desktop_states");
        QVERIFY(widget.object->property("canAct").toBool());
        QVERIFY(widget.object->property("actionStatus").toString().isEmpty());
        QVERIFY(!adjust("light.turn_on", {{"rgb_color", QVariantList{1, 2, 3}}}));
        QVERIFY(!adjust("script.turn_on"));
        QVERIFY(requests.isEmpty());
        auto *power = visualChild(widget.window.contentItem(), "desktopLightPower");
        QVERIFY(power);
        QTRY_VERIFY(power->isVisible() && power->isEnabled() && power->width() > 0 && power->height() > 0);
        QVERIFY(QTest::qWaitForWindowExposed(&widget.window));
        // Render the granted controls before hit-testing. A headless Windows desktop
        // can defer layout when the row switches from view-only to controllable.
        QVERIFY(!widget.window.grabWindow().isNull());
        auto *slider = visualChild(widget.window.contentItem(), "desktopLightBrightness");
        QVERIFY(slider && slider->isVisible());
        auto *state = visualChild(widget.window.contentItem(), "desktopLightState");
        auto *updating = visualChild(widget.window.contentItem(), "desktopLightUpdating");
        QVERIFY(state && updating);
        QCOMPARE(state->property("text").toString(), "Off");
        QVERIFY(!updating->isVisible());
        const auto click = power->mapToScene(QPointF(power->width() / 2, power->height() / 2));
        QVERIFY(!slider->contains(slider->mapFromScene(click)));
        QTest::mouseClick(&widget.window, Qt::LeftButton, Qt::NoModifier,
                          click.toPoint());
        QTRY_COMPARE(requests.size(), 1);
        const auto sent = requests.takeFirst();
        QCOMPARE(sent[0].toString(), "second");
        QCOMPARE(sent[1].toString(), "second-route");
        const auto command = sent[2].toJsonObject();
        QCOMPARE(command["action"].toString(), "light.turn_on");
        QCOMPARE(command["binding"].toObject()["registry_id"].toString(), "lamp-reg");
        QVERIFY2(command["data"].toObject().isEmpty(), QJsonDocument(command).toJson(QJsonDocument::Compact).constData());
        QCOMPARE(state->property("text").toString(), "On");
        QVERIFY(updating->isVisible());
        QVERIFY(!adjust("light.turn_on")); // The first request is still pending.
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", command["id"]}, {"ok", true}}.toVariantMap());
        row["attributes"] = QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}}, {"brightness", 0}};
        deliver("desktop_states"); // The device still reports off after HA accepts the action.
        QCOMPARE(state->property("text").toString(), "On");
        QVERIFY(updating->isVisible());
        row["state"] = "on";
        row["attributes"] = QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}}, {"brightness", 128}};
        deliver("desktop_states");
        QCOMPARE(state->property("text").toString(), "On");
        QVERIFY(!updating->isVisible());
        widget.object->setProperty("board", QVariantMap{{"editing", true}});
        QVERIFY(!adjust("light.turn_off"));
        widget.object->setProperty("board", QVariantMap{{"editing", false}});
        display["reviewRequired"] = true;
        widget.object->setProperty("widgetSettings", QVariantMap{{"display", display}});
        QVERIFY(!adjust("light.turn_off"));
        display.remove("reviewRequired");
        widget.object->setProperty("widgetSettings", QVariantMap{{"display", display}});
        QVERIFY(requests.isEmpty());
        // Review changes on the same device keep the rendered controls.
        QCOMPARE(visualChild(widget.window.contentItem(), "desktopLightBrightness"), slider);
        // A dragged value must survive its release and the old reading echoed by a slow light.
        QVERIFY(!widget.window.grabWindow().isNull());
        const auto point = [&](double fraction) {
            return slider->mapToScene({slider->width() * fraction, slider->height() / 2}).toPoint();
        };
        QTest::mousePress(&widget.window, Qt::LeftButton, Qt::NoModifier, point(0.5));
        QTest::mouseMove(&widget.window, point(0.8));
        const auto level = qRound(slider->property("value").toDouble());
        QVERIFY(level > 60 && level < 100);
        QVERIFY(requests.isEmpty());
        QTest::mouseRelease(&widget.window, Qt::LeftButton, Qt::NoModifier, point(0.8));
        QTRY_COMPARE(requests.size(), 1);
        const auto dim = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(dim["data"].toObject(), (QJsonObject{{"brightness_pct", level}}));
        QCOMPARE(qRound(slider->property("value").toDouble()), level);
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", dim["id"]}, {"ok", true}}.toVariantMap());
        row["attributes"] = QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}}, {"brightness", 140}};
        deliver("desktop_states");
        QCOMPARE(qRound(slider->property("value").toDouble()), level);
        QVERIFY(updating->isVisible());
        row["attributes"] = QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}},
                                        {"brightness", qRound(level * 255.0 / 100)}};
        deliver("desktop_states");
        QVERIFY(!updating->isVisible());

        // Many lights report only off (without a brightness attribute) for a level of zero.
        QVERIFY(adjust("light.turn_on", {{"brightness_pct", 0}}));
        const auto zero = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(state->property("text").toString(), "Off");
        row["state"] = "off";
        row["attributes"] = QJsonObject{{"supported_color_modes", QJsonArray{"brightness"}}};
        deliver("desktop_states");
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", zero["id"]}, {"ok", true}}.toVariantMap());
        QVERIFY(!updating->isVisible());
        QCOMPARE(state->property("text").toString(), "Off");
        row["state"] = "on";
        deliver("desktop_states");

        QVERIFY(adjust("light.turn_off"));
        const auto turningOff = requests.takeFirst()[2].toJsonObject();
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", turningOff["id"]}, {"ok", true}}.toVariantMap());
        // A late report for the first action must not replace the next slider intent.
        QVERIFY(adjust("light.turn_on", {{"brightness_pct", 35}}));
        const auto denied = requests.takeFirst()[2].toJsonObject();
        row["state"] = "off";
        deliver("desktop_states");
        QCOMPARE(state->property("text").toString(), "On");
        QCOMPARE(qRound(slider->property("value").toDouble()), 35);
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", denied["id"]}, {"ok", false}, {"message", "Permission denied"}}.toVariantMap());
        QCOMPARE(state->property("text").toString(), "Off");
        QCOMPARE(qRound(slider->property("value").toDouble()), 0);
        QCOMPARE(widget.object->property("feedback").toString(), "Permission denied");
        QVERIFY(!updating->isVisible());

        row["actions"] = QJsonArray{};
        deliver("desktop_states");
        QVERIFY(!adjust("light.turn_off"));
        QVERIFY(requests.isEmpty());
        row["actions"] = controls;
        deliver("desktop_states");
        QVERIFY(adjust("light.turn_on"));
        QCOMPARE(requests.size(), 1);
        const auto interrupted = requests.takeFirst()[2].toJsonObject();
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"},
                            {"id", interrupted["id"]}, {"ok", true}}.toVariantMap());
        QVERIFY(updating->isVisible());
        home.setRoute("second", {});
        QTRY_VERIFY(!updating->isVisible());
        QVERIFY(!power->isEnabled());
        QVERIFY(!state->isVisible());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void lightControlsKeepTheirPositions_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("narrow") << QSize(216, 124);
        QTest::newRow("standard") << QSize(296, 124);
        QTest::newRow("wide") << QSize(456, 200);
    }

    void lightControlsKeepTheirPositions()
    {
        QFETCH(QSize, size);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}, QVariantMap{{"id", "second"}, {"enabled", true}}});
        home.setRoute("home", "route");
        home.setRoute("second", "second-route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId", "home"}, {"entityId", "light.led_helper"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"width", size.width()}, {"height", size.height()},
                      {"board", QVariantMap{{"editing", false}}}, {"widgetSettings", QVariantMap{{"display", display}}},
                      {"definition", QVariantMap{{"kind", "HaEntity"}, {"control", true}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const QString subscription = requests.takeFirst()[2].toJsonObject().value("id").toString();
        const QJsonObject supported{{"supported_color_modes", QJsonArray{"hs", "color_temp"}}};
        auto activeAttrs = supported;
        activeAttrs["color_mode"] = "hs";
        activeAttrs["rgb_color"] = QJsonArray{255, 170, 100};
        activeAttrs["brightness"] = 255;
        const QJsonArray fields{QJsonObject{{"name", "brightness_pct"}, {"type", "number"}, {"min", 0}, {"max", 100}},
                                QJsonObject{{"name", "rgb_color"}, {"type", "color"}},
                                QJsonObject{{"name", "color_temp_kelvin"}, {"type", "number"}, {"min", 2200}, {"max", 6500}}};
        auto deliver = [&](const char *type, const QString &state, const QJsonObject &attrs, const QJsonArray &actionFields) {
            const QJsonArray actions{QJsonObject{{"id", "light.turn_on"}, {"fields", actionFields}}, QJsonObject{{"id", "light.turn_off"}}};
            const QJsonObject row{{"entity_id", "light.led_helper"}, {"name", "LED Helper"}, {"domain", "light"},
                                  {"state", state}, {"available", true}, {"attributes", attrs}, {"actions", actions}};
            home.receiveMessage("home", "route", QJsonObject{{"type", type}, {"ok", true}, {"id", subscription},
                                {"rows", QJsonArray{row}}}.toVariantMap());
        };
        deliver("desktop_result", "on", activeAttrs, fields);
        QVERIFY(!widget.window.grabWindow().isNull());
        auto *root = qobject_cast<QQuickItem *>(widget.object.get());
        QMap<QString, QRectF> startingBounds;
        for (const auto *id : {"desktopLightState", "desktopLightPower", "desktopLightBrightness",
                               "desktopLightColour", "desktopLightDetails", "desktopLightBulb", "desktopLightBrightnessLabel"}) {
            auto *item = visualChild(root, id);
            QVERIFY2(item && item->isVisible(), id);
            startingBounds.insert(id, item->mapRectToItem(root, QRectF(QPointF(), item->size())));
        }
        const auto compareBounds = [&](const char *phase) {
            QVERIFY(!widget.window.grabWindow().isNull());
            QStringList differences;
            for (auto it = startingBounds.cbegin(); it != startingBounds.cend(); ++it) {
                auto *item = visualChild(root, it.key());
                if (!item || !item->isVisible()) {
                    differences.append(it.key() + " hidden");
                    continue;
                }
                const auto now = item->mapRectToItem(root, QRectF(QPointF(), item->size()));
                const auto before = it.value();
                if ((now.topLeft() - before.topLeft()).manhattanLength() > 1 ||
                    (now.bottomRight() - before.bottomRight()).manhattanLength() > 1) {
                    QString detail;
                    QDebug(&detail) << it.key() << before << "->" << now;
                    differences.append(detail);
                }
            }
            QVERIFY2(differences.isEmpty(), qPrintable(QString("%1: %2").arg(phase, differences.join("; "))));
        };
        deliver("desktop_states", "off", supported, fields);
        compareBounds("off");
        auto *power = visualChild(root, "desktopLightPower");
        auto *updating = visualChild(root, "desktopLightUpdating");
        QVERIFY(power && updating);
        QVERIFY(QMetaObject::invokeMethod(power, "clicked"));
        QTRY_COMPARE(requests.size(), 1);
        const auto request = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(request["action"].toString(), QString("light.turn_on"));
        QVERIFY(updating->isVisible());
        compareBounds("waiting for reply");
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"id", request["id"]}, {"ok", true}}.toVariantMap());
        compareBounds("waiting for state");
        deliver("desktop_states", "on", activeAttrs, fields);
        QVERIFY(!updating->isVisible());
        compareBounds("on");

        // Some devices stop exposing mode details and optional service fields while off.
        deliver("desktop_states", "off", {}, {});
        compareBounds("off with sparse attributes");
        auto *slider = visualChild(root, "desktopLightBrightness");
        auto *colour = visualChild(root, "desktopLightColour");
        auto *details = visualChild(root, "desktopLightDetails");
        QVERIFY(!slider->isEnabled() && !colour->isEnabled());

        deliver("desktop_states", "off", {{"supported_color_modes", QJsonArray{"onoff"}}}, {});
        QVERIFY(!slider->isVisible() && !colour->isVisible() && !details->isVisible());
        deliver("desktop_states", "on", activeAttrs, fields);
        QVERIFY(slider->isVisible() && colour->isVisible() && details->isVisible());

        // Some effects-only lights advertise the feature while their list of effects is absent.
        QJsonObject effectAttrs{{"supported_color_modes", QJsonArray{"onoff"}}, {"supported_features", 4},
                                {"effect_list", QJsonArray{"Blink"}}};
        deliver("desktop_states", "on", effectAttrs, {});
        QVERIFY(!widget.window.grabWindow().isNull());
        QVERIFY(details->isVisible() && details->isEnabled());
        const auto gearPosition = details->mapToScene(QPointF());
        const auto powerPosition = power->mapToScene(QPointF());
        effectAttrs.remove("effect_list");
        deliver("desktop_states", "off", effectAttrs, {});
        QVERIFY(!widget.window.grabWindow().isNull());
        QVERIFY(details->isVisible() && !details->isEnabled());
        QCOMPARE(details->mapToScene(QPointF()), gearPosition);
        QCOMPARE(power->mapToScene(QPointF()), powerPosition);
        deliver("desktop_states", "on", activeAttrs, fields);

        // The same ID in the other home may be a power-only light.
        widget.object->setProperty("widgetSettings", QVariantMap{{"display", QVariantMap{
            {"installationId", "second"}, {"entityId", "light.led_helper"}}}});
        const auto otherWatch = [&]() -> QString {
            for (const auto &signal : requests) {
                const auto request = signal[2].toJsonObject();
                if (signal[0].toString() == "second" && !request["bindings"].toArray().isEmpty())
                    return request["id"].toString();
            }
            return {};
        };
        QTRY_VERIFY(!otherWatch().isEmpty());
        QJsonObject otherRow{{"entity_id", "light.led_helper"}, {"domain", "light"},
                                   {"state", "off"}, {"available", true}, {"attributes", QJsonObject{}},
                                   {"actions", QJsonArray{QJsonObject{{"id", "light.turn_on"}}}}};
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_result"}, {"ok", true},
                            {"id", otherWatch()}, {"rows", QJsonArray{otherRow}}}.toVariantMap());
        QTRY_VERIFY(visualChild(root, "desktopLightPower") && visualChild(root, "desktopLightPower")->isEnabled());
        QVERIFY(!visualChild(root, "desktopLightBrightness")->isVisible());
        QVERIFY(!visualChild(root, "desktopLightColour")->isVisible());
        QVERIFY(!visualChild(root, "desktopLightDetails")->isVisible());
        QVERIFY(!widget.window.grabWindow().isNull());
        const auto beforeDiscovery = visualChild(root, "desktopLightPower")->mapToScene(QPointF());
        otherRow["state"] = "on";
        otherRow["attributes"] = activeAttrs;
        home.receiveMessage("second", "second-route", QJsonObject{{"type", "desktop_states"}, {"id", otherWatch()},
                            {"rows", QJsonArray{otherRow}}}.toVariantMap());
        QVERIFY(!widget.window.grabWindow().isNull());
        QVERIFY(visualChild(root, "desktopLightColour")->isVisible());
        QCOMPARE(visualChild(root, "desktopLightPower")->mapToScene(QPointF()), beforeDiscovery);
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void lightCapabilitiesFromHomeAssistantAttributes_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("dimmable");
        QTest::addColumn<bool>("colour");
        QTest::newRow("power only") << QStringLiteral("onoff") << false << false;
        QTest::newRow("dimmer") << QStringLiteral("brightness") << true << false;
        QTest::newRow("tunable white") << QStringLiteral("color_temp") << true << false;
        QTest::newRow("Nanoleaf group using white temperature") << QStringLiteral("color_temp,hs,xy") << true << true;
        QTest::newRow("RGB with white mode") << QStringLiteral("white,rgb") << true << true;
        for (const char *mode : {"hs", "xy", "rgb", "rgbw", "rgbww"})
            QTest::newRow(mode) << QString::fromLatin1(mode) << true << true;
    }

    void lightCapabilitiesFromHomeAssistantAttributes()
    {
        QFETCH(QString, mode);
        QFETCH(bool, dimmable);
        QFETCH(bool, colour);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"name", "Home Assistant 1"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId", "home"}, {"entityId", "light.desk"}};
        const QVariantMap definition{{"kind", "HaLight"}, {"control", true}, {"body", "controls/LightTile.qml"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"width", 296}, {"height", 124},
                      {"board", QVariantMap{{"editing", false}}}, {"definition", definition},
                      {"widgetSettings", QVariantMap{{"display", display}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject().value("id").toString();
        const auto modes = mode.split(',');
        QJsonObject attrs{{"supported_color_modes", QJsonArray::fromStringList(modes)}, {"color_mode", QJsonValue::Null}};
        if (modes.size() > 1 && modes.contains("color_temp")) {
            attrs["min_color_temp_kelvin"] = 2127;
            attrs["max_color_temp_kelvin"] = 6535;
        }
        QJsonObject row{{"entity_id", "light.desk"}, {"name", "LED Helper"}, {"domain", "light"}, {"available", true},
                        {"state", "off"}, {"attributes", attrs}, {"actions", QJsonArray{}}};
        const auto deliver = [&](const QString &type) {
            home.receiveMessage("home", "route", QJsonObject{{"type", type}, {"id", subscription}, {"ok", true},
                                {"rows", QJsonArray{row}}}.toVariantMap());
        };
        deliver("desktop_result");
        auto *power = visualChild(widget.window.contentItem(), "desktopLightPower");
        auto *slider = visualChild(widget.window.contentItem(), "desktopLightBrightness");
        auto *swatch = visualChild(widget.window.contentItem(), "desktopLightColour");
        QVERIFY(power && slider && swatch);
        QVERIFY(power->isVisible() && !power->isEnabled());
        QCOMPARE(slider->isVisible(), dimmable);
        QCOMPARE(swatch->isVisible(), colour);
        QVERIFY(!slider->isEnabled());
        QVERIFY(!swatch->isEnabled());
        if (modes.contains("color_temp")) {
            // A standard 320 × 200 Desktop widget leaves 296 × 124 for this content.
            QVERIFY(!widget.window.grabWindow().isNull());
            auto *body = qobject_cast<QQuickItem *>(widget.object.get());
            auto *hint = visualChild(body, "desktopEntityActionStatus");
            QVERIFY(hint && hint->isVisible());
            for (auto *control : {slider, swatch, hint}) {
                if (!control->isVisible()) continue;
                const auto bounds = control->mapRectToItem(body, control->boundingRect());
                QVERIFY2(body->boundingRect().adjusted(-1, -1, 1, 1).contains(bounds),
                         qPrintable(QString("%1 outside %2 × %3 at y=%4, height=%5")
                                    .arg(control->objectName()).arg(body->width()).arg(body->height()).arg(bounds.y()).arg(bounds.height())));
            }
            auto *details = visualChild(body, "desktopLightDetails");
            QVERIFY(details && details->isVisible() && details->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(details, "clicked"));
            auto *kelvin = visualChild(widget.window.contentItem(), "desktopLightTemperature");
            QVERIFY(kelvin && kelvin->isVisible() && !kelvin->isEnabled());
            QCOMPARE(kelvin->property("from").toInt(), modes.size() > 1 ? 2127 : 2000);
            QCOMPARE(kelvin->property("to").toInt(), 6535);
            QTest::keyClick(&widget.window, Qt::Key_Escape);
        }

        row["state"] = "on";
        attrs["color_mode"] = modes.first();
        if (dimmable) attrs["brightness"] = 128;
        // Home Assistant can supply a converted RGB value even on a Kelvin-only light.
        if (colour || mode == "color_temp") attrs["rgb_color"] = QJsonArray{255, 185, 97};
        row["attributes"] = attrs;
        deliver("desktop_states");
        QCOMPARE(swatch->isVisible(), colour);
        if (dimmable) QTRY_COMPARE(qRound(slider->property("value").toDouble()), 50);
        QVERIFY(requests.isEmpty());

        if (colour) {
            const QJsonObject level{{"name", "brightness_pct"}, {"type", "number"}, {"min", 0}, {"max", 100}};
            QJsonObject turnOn{{"id", "light.turn_on"}, {"fields", QJsonArray{level}}};
            row["actions"] = QJsonArray{turnOn};
            deliver("desktop_states");
            QVERIFY(slider->isEnabled());
            QVERIFY(swatch->isVisible() && !swatch->isEnabled());
            turnOn["fields"] = QJsonArray{level, QJsonObject{{"name", "rgb_color"}, {"type", "color"}}};
            row["actions"] = QJsonArray{turnOn};
            deliver("desktop_states");
            QVERIFY(swatch->isVisible() && swatch->isEnabled());
            widget.object->setProperty("board", QVariantMap{{"editing", true}});
            QVERIFY(!swatch->isEnabled() && !slider->isEnabled());
            widget.object->setProperty("board", QVariantMap{{"editing", false}});
        }
        row["state"] = "unavailable";
        row["available"] = false;
        row["actions"] = QJsonArray{};
        deliver("desktop_states");
        QCOMPARE(slider->isVisible(), dimmable);
        QCOMPARE(swatch->isVisible(), colour);
        QVERIFY(!power->isEnabled() && !slider->isEnabled() && !swatch->isEnabled());
        QVERIFY(requests.isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void homeAssistantLightOptionsUseAdvertisedFields()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap light{{"installationId", "home"}, {"entityId", "light.desk"}};
        const QVariantMap definition{{"kind", "HaLight"}, {"control", true}, {"body", "controls/LightTile.qml"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"width", 320}, {"height", 170},
                      {"board", QVariantMap{{"editing", false}}}, {"definition", definition},
                      {"widgetSettings", QVariantMap{{"display", light}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto watchId = requests.takeFirst()[2].toJsonObject().value("id");
        const QJsonArray fields{
            QJsonObject{{"name", "color_temp_kelvin"}, {"type", "number"}, {"min", 2750}, {"max", 4200}, {"step", 1}},
            QJsonObject{{"name", "rgb_color"}, {"type", "color"}}};
        const QJsonObject effect{{"name", "effect"}, {"type", "select"}, {"required", true},
                                 {"options", QJsonArray{"Candle", "Breathe"}}};
        QJsonObject row{{"domain", "light"}, {"entity_id", "light.desk"}, {"state", "on"}, {"available", true},
                        {"attributes", QJsonObject{{"supported_color_modes", QJsonArray{"color_temp", "hs"}},
                                                   {"color_mode", "color_temp"}, {"color_temp_kelvin", 3300}, {"effect", "Candle"}}},
                        {"actions", QJsonArray{QJsonObject{{"id", "light.turn_on"}, {"fields", fields}},
                                               QJsonObject{{"id", "light.set_effect"}, {"fields", QJsonArray{effect}}}}}};
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"id", watchId},
                            {"ok", true}, {"rows", QJsonArray{row}}}.toVariantMap());
        auto item = [&](const char *name) { return visualChild(widget.window.contentItem(), name); };
        auto *more = item("desktopLightDetails");
        QVERIFY(more && more->isEnabled() && more->isVisible());
        auto *brightness = item("desktopLightBrightness");
        QVERIFY(brightness && brightness->isVisible() && !brightness->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(more, "clicked"));
        QTRY_VERIFY(item("desktopLightTemperature") && item("desktopLightTemperature")->isVisible());
        auto *kelvin = item("desktopLightTemperature");
        QCOMPARE(kelvin->property("from").toInt(), 2750);
        QCOMPARE(kelvin->property("to").toInt(), 4200);
        QCOMPARE(kelvin->property("value").toInt(), 3300);
        auto *effects = item("desktopLightEffect");
        QVERIFY(effects && effects->isVisible());
        QCOMPARE(effects->property("currentText").toString(), "Candle");
        QVERIFY(requests.isEmpty());

        // Acknowledge each dispatch before operating the next control.
        const auto checkCommand = [&](const QString &action, const QJsonObject &data) {
            QTRY_COMPARE(requests.size(), 1);
            const auto command = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(command.value("action").toString(), action);
            QCOMPARE(command.value("data").toObject(), data);
            home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"id", command.value("id")},
                                {"ok", true}}.toVariantMap());
        };
        const auto location = [&](double fraction) {
            return kelvin->mapToScene({kelvin->width() * fraction, kelvin->height() / 2}).toPoint();
        };
        QTRY_VERIFY(kelvin->width() > 80);
        QTest::mousePress(&widget.window, Qt::LeftButton, Qt::NoModifier, location(0.3));
        QTest::mouseMove(&widget.window, location(0.65));
        QTest::mouseMove(&widget.window, location(0.8));
        QVERIFY(requests.isEmpty());
        const auto releasedValue = qRound(kelvin->property("value").toDouble());
        QVERIFY(releasedValue > 3550 && releasedValue < 4200);
        QTest::mouseRelease(&widget.window, Qt::LeftButton, Qt::NoModifier, location(0.8));
        checkCommand("light.turn_on", QJsonObject{{"color_temp_kelvin", releasedValue}});
        QVERIFY(QMetaObject::invokeMethod(effects, "activated", Q_ARG(int, 1)));
        checkCommand("light.set_effect", QJsonObject{{"effect", "Breathe"}});
        QCOMPARE(kelvin->property("value").toInt(), releasedValue);

        // Exercise the colour conversion without opening the native Windows colour dialog.
        auto *picker = widget.object->findChild<QObject *>("desktopLightColourPicker");
        QVERIFY(picker);
        picker->setProperty("color", QColor("#4477aa"));
        picker->setProperty("targetKey", "earlier-light");
        QVERIFY(QMetaObject::invokeMethod(picker, "accepted"));
        QVERIFY(requests.isEmpty());
        picker->setProperty("targetKey", widget.object->property("actionContext"));
        QVERIFY(QMetaObject::invokeMethod(picker, "accepted"));
        checkCommand("light.turn_on", QJsonObject{{"rgb_color", QJsonArray{68, 119, 170}}});
        auto *updating = item("desktopLightUpdating");
        QVERIFY(updating && updating->isVisible());
        QCOMPARE(effects->property("currentText").toString(), "Breathe");
        auto attributes = row["attributes"].toObject();
        attributes["color_mode"] = "hs";
        // HA converts the selected RGB colour to HS and back at full brightness.
        attributes["rgb_color"] = QJsonArray{102, 179, 255};
        row["attributes"] = attributes;
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_states"}, {"id", watchId},
                            {"rows", QJsonArray{row}}}.toVariantMap());
        QVERIFY(updating->isVisible()); // The colour arrived before the effect.
        QCOMPARE(effects->property("currentText").toString(), "Breathe");
        attributes["effect"] = "Breathe";
        row["attributes"] = attributes;
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_states"}, {"id", watchId},
                            {"rows", QJsonArray{row}}}.toVariantMap());
        QVERIFY(!updating->isVisible());

        QVERIFY(QMetaObject::invokeMethod(effects, "activated", Q_ARG(int, 0)));
        checkCommand("light.set_effect", QJsonObject{{"effect", "Candle"}});
        QCOMPARE(effects->property("currentText").toString(), "Candle");
        QVERIFY(updating->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!updating->isVisible(), 8000);
        QCOMPARE(effects->property("currentText").toString(), "Breathe");
        QVERIFY(widget.object->property("failed").toBool());
        QVERIFY(!widget.object->property("feedback").toString().isEmpty());
        attributes["effect"] = "Candle";
        row["attributes"] = attributes;
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_states"}, {"id", watchId},
                            {"rows", QJsonArray{row}}}.toVariantMap());
        QCOMPARE(effects->property("currentText").toString(), "Candle");
        QVERIFY(!widget.object->property("failed").toBool());
        QVERIFY(widget.object->property("feedback").toString().isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void dashboardWatchChangesHaveABoundedDelay()
    {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}},
                               QVariantMap{{"id","other"},{"enabled",true}}});
        home.setRoute("home", "route");
        home.setRoute("other", "remote");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap first{{"entity_id","sensor.first"}}, second{{"entity_id","sensor.second"}};
        const auto accept = [&](const QJsonObject &msg) {
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",msg["id"].toString()},
                                               {"ok",true},{"snapshot_complete",true}});
        };
        auto board = std::make_unique<QObject>();
        home.setDashboardMotion(board.get(), "home");
        const auto a = home.watch("home", first)["handle"].toString();
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1); // A first snapshot never waits for a gesture.
        auto firstRequest = requests.takeFirst()[2].toJsonObject();
        accept(firstRequest);
        const auto b = home.watch("home", second)["handle"].toString();
        const auto deadline = home.houses_["home"].watchDeadline;
        QVERIFY(!deadline.hasExpired());
        QVERIFY(deadline.remainingTime() <= 135);
        home.watch("other", first);
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.takeFirst()[0].toString(), "other");
        // A current reading stays live while only the membership is pending.
        const QVariantMap value{{"entity_id","sensor.first"},{"domain","sensor"},{"available",true},{"state","42"}};
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",firstRequest["id"].toString()},
                                             {"rows",QVariantList{value}}});
        QCOMPARE(home.state("home",first)["state"].toString(), "42");
        home.unwatch(b);
        QCOMPARE(home.houses_["home"].watchDeadline.deadlineNSecs(), deadline.deadlineNSecs());
        const auto c = home.watch("home", second)["handle"].toString();
        QCOMPARE(home.houses_["home"].watchDeadline.deadlineNSecs(), deadline.deadlineNSecs());
        // Continuous motion must not starve new watches. Let the real timer fire.
        QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1000);
        const auto changed = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(changed["bindings"].toArray().size(), 2);
        accept(changed);
        home.unwatch(c);
        home.setDashboardMotion(board.get(), {});
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1);
        const auto settled = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(settled["bindings"].toArray().size(), 1);
        accept(settled);
        home.setDashboardMotion(board.get(), "home");
        home.unwatch(a);
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1); // Final unsubscribe is never held.
        QVERIFY(requests.takeFirst()[2].toJsonObject()["bindings"].toArray().isEmpty());
        board.reset();
        QVERIFY(home.houses_["home"].movingBoard.isNull());
    }

    void closingLastWatchWhileSubscribeInFlight()
    {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap first{{"entity_id","sensor.first"}}, second{{"entity_id","sensor.second"}};
        auto acknowledge = [&](const QJsonObject &message) {
            home.receiveMessage("home", "route", {{"type", "desktop_result"}, {"ok", true},
                {"id", message["id"].toString()}, {"snapshot_complete", true}});
        };
        const auto handle = home.watch("home", first)["handle"].toString();
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1);
        const auto active = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(active["bindings"].toArray().size(), 1);
        // The peer accepted a nonempty subscription, but the page has already
        // closed. The scheduled flush must still unsubscribe at the peer.
        home.unwatch(handle);
        acknowledge(active);
        home.flushSubscriptions();
        QCOMPARE(requests.size(), 1);
        const auto stop = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(stop["op"].toString(), "subscribe");
        QCOMPARE(stop["bindings"].toArray().size(), 0);
        // A new page can open and close before the empty reply arrives.
        const auto temporary = home.watch("home", second)["handle"].toString();
        acknowledge(stop);
        QVERIFY(home.houses_["home"].subscription.isEmpty());
        home.unwatch(temporary);
        home.flushSubscriptions();
        QVERIFY(requests.isEmpty());
        QVERIFY(home.pending_.isEmpty());
    }

    void subscriptionsRecoverWithoutDroppingLiveStateOrReplayingActions()
    {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap first{{"entity_id", "sensor.first"}}, second{{"entity_id", "sensor.second"}};
        auto deliver = [&](const QString &type, const QString &id, const QString &value) {
            const QVariantList rows{QVariantMap{{"entity_id", "sensor.first"}, {"state", value}}};
            home.receiveMessage("home", "route", {{"type", type}, {"id", id}, {"ok", true}, {"rows", rows}});
        };
        home.watch("home", first);
        QTRY_COMPARE(requests.size(), 1);
        const auto initial = requests.takeFirst()[2].toJsonObject()["id"].toString();
        deliver("desktop_result", initial, "42");
        home.watch("home", second);
        QTRY_COMPARE(requests.size(), 1);
        const auto missed = requests.takeFirst()[2].toJsonObject()["id"].toString();
        deliver("desktop_states", initial, "43");
        QCOMPARE(home.state("home", first)["state"].toString(), QString("43"));

        const auto action = home.act("home", {{"entity_id", "button.identify"}}, "button.press", {});
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.takeFirst()[2].toJsonObject()["id"].toString(), action);
        QVERIFY(home.pending_.contains(missed));
        QVERIFY(home.pending_.contains(action));
        home.pending_[missed].deadline = QDeadlineTimer(0);
        home.pending_[action].deadline = QDeadlineTimer(0);
        QTRY_COMPARE(requests.size(), 1);
        const auto replacement = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(replacement["op"].toString(), QString("subscribe"));
        QCOMPARE(replacement["bindings"].toArray().size(), 2);
        const auto newId = replacement["id"].toString();
        QVERIFY(newId != missed);
        deliver("desktop_result", missed, "stale");
        deliver("desktop_states", initial, "44");
        QCOMPARE(home.state("home", first)["state"].toString(), QString("44"));
        deliver("desktop_result", newId, "45");
        deliver("desktop_states", initial, "stale");
        QCOMPARE(home.state("home", first)["state"].toString(), QString("45"));
        deliver("desktop_states", newId, "46");
        QCOMPARE(home.state("home", first)["state"].toString(), QString("46"));
        QVERIFY(requests.isEmpty());
    }

    void automaticClimateControlsUseLiveCapabilitiesAndGrants()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "first"}, {"enabled", true}},
                               QVariantMap{{"id", "second"}, {"enabled", true}}});
        home.setRoute("first", "first-route");
        home.setRoute("second", "second-route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId", "second"}, {"entityId", "climate.hall"}};
        const QVariantMap definition{{"kind", "HaEntity"}, {"control", true}, {"body", "controls/EntityControls.qml"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard", true}, {"width", 360}, {"height", 540},
                      {"board", QVariantMap{{"editing", false}}}, {"definition", definition},
                      {"widgetSettings", QVariantMap{{"display", display}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst();
        QCOMPARE(subscription[0].toString(), "second");
        const auto id = subscription[2].toJsonObject().value("id");
        const QJsonObject level{{"name","temperature"}, {"type","number"}, {"min",10}, {"max",30},
                                {"step",0.5}, {"required",true}};
        auto low = level, high = level;
        low["name"] = "target_temp_low";
        high["name"] = "target_temp_high";
        const QJsonObject adjust{{"id","climate.set_temperature"},{"label","Set temperature"},{"fields",QJsonArray{level}}};
        const QJsonObject range{{"id","climate.set_temperature_range"},{"label","Temperature range"},{"fields",QJsonArray{low,high}}};
        const QJsonObject mode{{"id","climate.set_hvac_mode"},{"label","HVAC mode"},{"fields",QJsonArray{QJsonObject{
            {"name","hvac_mode"},{"type","select"},{"required",true},{"options",QJsonArray{"off","heat","heat_cool"}}}}}};
        QJsonObject attrs{{"temperature",21.5},{"current_temperature",20},{"target_temp_low",19},{"target_temp_high",24}};
        QJsonObject row{{"entity_id","climate.hall"},{"domain","climate"},{"state","heat"},{"available",true},
                        {"attributes",attrs},{"capabilities",QJsonArray{adjust,range,mode}},{"actions",QJsonArray{}}};
        const auto update = [&](const QString &type) {
            home.receiveMessage("second", "second-route", QJsonObject{{"type",type},{"id",id},{"ok",true},
                                {"rows",QJsonArray{row}}}.toVariantMap());
        };
        const auto child = [&](const QString &name) { return visualChild(widget.window.contentItem(), name); };
        update("desktop_result");
        QTRY_VERIFY(child("desktopSlider-climate.set_temperature"));
        auto *target = child("desktopSlider-climate.set_temperature");
        auto *choice = child("desktopSelect-climate.set_hvac_mode");
        auto *bounds = child("desktopRange-climate.set_temperature_range");
        QVERIFY(choice && bounds);
        QVERIFY(!target->isEnabled() && !choice->isEnabled() && !bounds->isEnabled());
        QCOMPARE(target->property("value").toDouble(), 21.5);
        QCOMPARE(choice->property("currentText").toString(), "heat");
        row["actions"] = QJsonArray{mode};
        update("desktop_states");
        QVERIFY(choice->isEnabled() && !target->isEnabled() && !bounds->isEnabled());
        QSignalSpy modeModelChanges(choice, SIGNAL(modelChanged()));
        QVERIFY(modeModelChanges.isValid());
        attrs["temperature"] = 23.0;
        row["attributes"] = attrs;
        update("desktop_states");
        QCOMPARE(child("desktopSlider-climate.set_temperature"), target);
        QCOMPARE(target->property("value").toDouble(), 23.0);
        QCOMPARE(modeModelChanges.count(), 0);
        QVERIFY(requests.isEmpty());
        QVERIFY(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 2)));
        QCOMPARE(requests.size(), 1);
        const auto sent = requests.takeFirst();
        QCOMPARE(sent[0].toString(), "second");
        QCOMPARE(sent[1].toString(), "second-route");
        const auto command = sent[2].toJsonObject();
        QCOMPARE(command.value("action").toString(), "climate.set_hvac_mode");
        QCOMPARE(command.value("data").toObject(), (QJsonObject{{"hvac_mode","heat_cool"}}));
        home.receiveMessage("second","second-route",QJsonObject{{"type","desktop_result"},{"ok",true},
                            {"id",command.value("id")}}.toVariantMap());
        // Simulate an older bridge where only granted descriptors were sent.
        row.remove("capabilities");
        row["state"] = "heat_cool";
        row["actions"] = QJsonArray{range};
        update("desktop_states");
        QTRY_VERIFY(!child("desktopSelect-climate.set_hvac_mode"));
        bounds = child("desktopRange-climate.set_temperature_range");
        QVERIFY(bounds && bounds->isEnabled());
        QVERIFY(!widget.window.grabWindow().isNull());
        const auto proportion = [&](double fraction) {
            const auto start = bounds->property("leftPadding").toDouble() + 7.0;
            const auto distance = bounds->property("availableWidth").toDouble() - 14.0;
            return bounds->mapToScene({start + distance*fraction, bounds->height()/2}).toPoint();
        };
        QTest::mousePress(&widget.window, Qt::LeftButton, Qt::NoModifier, proportion(0.45));
        QTest::mouseMove(&widget.window, proportion(0.5));
        QTest::mouseMove(&widget.window, proportion(0.55));
        QVERIFY(requests.isEmpty());
        QTest::mouseRelease(&widget.window, Qt::LeftButton, Qt::NoModifier, proportion(0.55));
        QTRY_COMPARE(requests.size(), 1);
        const auto interval = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(interval.value("action").toString(), "climate.set_temperature_range");
        QCOMPARE(interval.value("data").toObject(), (QJsonObject{{"target_temp_low",21.0},{"target_temp_high",24.0}}));
        const auto lowHandle = QQmlProperty(bounds, "first.value");
        QCOMPARE(lowHandle.read().toDouble(), 21.0);
        home.receiveMessage("second","second-route",QJsonObject{{"type","desktop_result"},{"ok",true},
                            {"id",interval.value("id")}}.toVariantMap());
        attrs["current_temperature"] = 21.0;
        row["attributes"] = attrs;
        update("desktop_states");
        QCOMPARE(lowHandle.read().toDouble(), 21.0);
        attrs["target_temp_low"] = 21.0;
        row["attributes"] = attrs;
        update("desktop_states");
        attrs["target_temp_low"] = 20.0;
        row["attributes"] = attrs;
        update("desktop_states");
        QCOMPARE(lowHandle.read().toDouble(), 20.0);
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void automaticEntityControlsFollowEntityAttributes_data()
    {
        QTest::addColumn<QString>("domain");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QString>("service");
        QTest::addColumn<QJsonObject>("attributes");
        QTest::addColumn<QJsonObject>("field");
        QTest::addColumn<QString>("objectPrefix");
        QTest::addColumn<QString>("property");
        QTest::addColumn<QVariant>("expected");
        const auto numeric = [](const QString &name, int max) {
            return QJsonObject{{"name",name},{"type","number"},{"required",true},{"min",0},{"max",max},
                               {"step", max == 1 ? 0.01 : 1.0}};
        };
        const auto boolean = [](const QString &name) {
            return QJsonObject{{"name",name},{"type","boolean"},{"required",true}};
        };
        QTest::newRow("volume") << QString("media_player") << QString("playing") << QString("volume_set")
            << QJsonObject{{"volume_level",0.42}} << numeric("volume_level",1) << QString("desktopSlider-") << QString("value") << QVariant(0.42);
        QTest::newRow("cover-position") << QString("cover") << QString("open") << QString("set_cover_position")
            << QJsonObject{{"current_position",35}} << numeric("position",100) << QString("desktopSlider-") << QString("value") << QVariant(35.);
        QTest::newRow("fan-oscillation") << QString("fan") << QString("on") << QString("oscillate")
            << QJsonObject{{"oscillating",true}} << boolean("oscillating") << QString("desktopBool-") << QString("checked") << QVariant(true);
        QTest::newRow("water-heater-away") << QString("water_heater") << QString("eco") << QString("set_away_mode")
            << QJsonObject{{"away_mode","off"}} << boolean("away_mode") << QString("desktopBool-") << QString("checked") << QVariant(false);
        QTest::newRow("select-option") << QString("input_select") << QString("Night") << QString("select_option")
            << QJsonObject{} << QJsonObject{{"name","option"},{"type","select"},{"options",QJsonArray{"Day","Night"}},{"required",true}}
            << QString("desktopSelect-") << QString("currentText") << QVariant("Night");
    }

    void automaticEntityControlsFollowEntityAttributes()
    {
        QFETCH(QString, domain);
        QFETCH(QString, state);
        QFETCH(QString, service);
        QFETCH(QJsonObject, attributes);
        QFETCH(QJsonObject, field);
        QFETCH(QString, objectPrefix);
        QFETCH(QString, property);
        QFETCH(QVariant, expected);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto entity = domain + ".living_room";
        const auto actionId = domain + "." + service;
        const QVariantMap display{{"installationId","home"},{"entityId",entity}};
        const QVariantMap definition{{"kind","HaEntity"},{"control",true}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"activeOnBoard",true},{"width",330},{"height",220},{"board",QVariantMap{{"editing",false}}},
                      {"definition",definition},{"widgetSettings",QVariantMap{{"display",display}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject().value("id");
        const QJsonArray capabilities{QJsonObject{{"id",actionId},{"label",service},{"fields",QJsonArray{field}}}};
        QJsonObject row{{"entity_id",entity},{"domain",domain},{"state",state},{"available",true},
                        {"attributes",attributes},{"capabilities",capabilities},{"actions",QJsonArray{}}};
        const auto update = [&](const QString &type) {
            home.receiveMessage("home","route",QJsonObject{{"type",type},{"id",id},{"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        update("desktop_result");
        QTRY_VERIFY(visualChild(widget.window.contentItem(), objectPrefix + actionId));
        auto *control = visualChild(widget.window.contentItem(), objectPrefix + actionId);
        QCOMPARE(control->property(qPrintable(property)), expected);
        QVERIFY(!control->isEnabled());
        row["actions"] = capabilities;
        update("desktop_states");
        QTRY_VERIFY(control->isEnabled());
        if (field.value("type") == "number") {
            const double chosen = field.value("max").toDouble() * 0.75;
            QVERIFY(QMetaObject::invokeMethod(control, "committed", Q_ARG(double, chosen)));
            QTRY_COMPARE(requests.size(), 1);
            const auto command = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(command["data"].toObject().value(field["name"].toString()).toDouble(), chosen);
            QCOMPARE(control->property("value").toDouble(), chosen);
            home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",command["id"]},
                                {"ok",false},{"message","Denied"}}.toVariantMap());
            QCOMPARE(control->property("value"), expected);
            QVERIFY(QMetaObject::invokeMethod(control, "committed", Q_ARG(double, chosen)));
            QTRY_COMPARE(requests.size(), 1);
            const auto next = requests.takeFirst()[2].toJsonObject();
            home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",next["id"]},
                                {"ok",true}}.toVariantMap());
            QCOMPARE(control->property("value").toDouble(), chosen);
            if (domain == "media_player") {
                // A 0–255 hardware volume reports 191/255 for the requested 75%.
                auto actual = attributes;
                actual["volume_level"] = 191.0 / 255.0;
                row["attributes"] = actual;
                update("desktop_states");
                QCOMPARE(control->property("value").toDouble(), 191.0 / 255.0);
                row["attributes"] = attributes;
            }
            row["actions"] = QJsonArray{};
            update("desktop_states");
            QCOMPARE(control->property("value"), expected);
            QVERIFY(!control->isEnabled());
        }
        row["available"] = false;
        update("desktop_states");
        QTRY_VERIFY(!control->isEnabled());
        QVERIFY(requests.isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void detailViewsRouteOnlyTheirOwnRecorderReplies() {
        struct ObservableHome : DesktopHomeAssistant {
            int listeners() const { return receivers(SIGNAL(result(QString,bool,QVariantMap))); }
        } home, other;
        for (auto *bridge : {&home, &other}) {
            bridge->setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
            bridge->setRoute("house","route");
        }
        const auto tile = [](DesktopHomeAssistant *bridge) {
            return QVariantMap{{"bridge",QVariant::fromValue(bridge)},{"activeOnBoard",true},
                {"historyAccessible",true},{"displayRow",QVariantMap{{"entity_id","sensor.cpu"}}},
                {"sourceBinding",QVariantMap{{"installationId","house"},{"entityId","sensor.cpu"}}}};
        };
        QSignalSpy sent(&home,&DesktopHomeAssistant::request);
        QSignalSpy results(&home,&DesktopHomeAssistant::result);
        QQmlEngine engine;
        QQmlComponent component(&engine,QUrl(QStringLiteral(WHAT_DESKTOP_QML_URL
            "widgets/homeassistant/details/DetailView.qml")));
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        const auto idle = home.listeners();
        QObject group;
        QList<QObject *> views;
        // All rows read the same entity. The request ID must disambiguate
        // them, including rows that have not left the rate-limited queue.
        for (int i = 0; i < 32; ++i) {
            auto *view = component.createWithInitialProperties({{"tile",tile(&home)},{"kind","history"},
                                                                 {"autoRefresh",false}});
            QVERIFY2(view,qPrintable(component.errorString()));
            view->setParent(&group);
            views.append(view);
        }
        const auto pending = [](QObject *view) { return view->property("pending").toString(); };
        QTRY_VERIFY(!pending(views.last()).isEmpty());
        QTRY_COMPARE(sent.size(),4);
        QCOMPARE(home.listeners(),idle);
        const auto second = sent.at(1).at(2).toJsonObject()["id"].toString();
        const auto recipient = std::find_if(views.cbegin(),views.cend(),
                                             [&](QObject *view){ return pending(view) == second; });
        QVERIFY(recipient != views.cend());
        home.receiveMessage("house","route",{{"type","desktop_result"},{"id",second},{"ok",true},
                                             {"data",QVariantMap{{"marker",42}}}});
        QCOMPARE(results.size(),1);
        for (auto *view : views) {
            QCOMPARE(pending(view).isEmpty(),view == *recipient);
            QCOMPARE(engine.newQObject(view).property("detailData").property("marker").toInt(),
                     view == *recipient ? 42 : 0);
        }
        auto *moving = views.last();
        const auto old = pending(moving);
        QVERIFY(!old.isEmpty());
        QVERIFY(moving->setProperty("tile",tile(&other)));
        QTRY_VERIFY(!pending(moving).isEmpty() && pending(moving) != old);
        home.setRoute("house","new");
        QTRY_VERIFY(std::all_of(views.cbegin(), views.cend(), [&](QObject *view) {
            return pending(view).isEmpty() == (view != moving);
        }));
        QCOMPARE(results.size(),31); // One cancelled read must not emit a result.
        qDeleteAll(views);
        QVERIFY(other.pending_.isEmpty());
        QVERIFY(other.houses_["house"].detailQueue.isEmpty());
    }

    void graphFirstReadsUseIdleCapacityWithoutFloodingHome() {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}},
                               QVariantMap{{"id","other"},{"enabled",true}}});
        home.setRoute("house", "local");
        home.setRoute("other", "remote");
        QSignalSpy sent(&home, &DesktopHomeAssistant::request);
        const auto chart = [&](const QString &house, int i) {
            return home.detail(house, {{"entity_id", QString("sensor.value_%1").arg(i)}}, "history", {});
        };
        QStringList charts;
        for (int i = 0; i < 6; ++i) charts.append(chart("house", i));
        // No elapsed-time thresholds. Run individual scheduling turns directly.
        for (int i = 0; i < 6; ++i) home.flushDetails();
        QCOMPARE(sent.size(), 4);
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(sent.at(i)[2].toJsonObject()["id"].toString(), charts[i]);
            home.receiveMessage("house", "local", {{"type","desktop_result"},{"id",charts[i]},{"ok",true}});
        }
        // An instant recorder answer must not let a large board send an
        // unlimited stream. A second installation still has its own budget.
        const auto elsewhere = chart("other", 1);
        home.flushDetails();
        QCOMPARE(sent.size(), 5);
        QCOMPARE(sent.last()[2].toJsonObject()["id"].toString(), elsewhere);
        home.cancel(charts[4]);
        QTRY_COMPARE(sent.size(), 6);
        QCOMPARE(sent.last()[2].toJsonObject()["id"].toString(), charts[5]);
        home.receiveMessage("house", "local", {{"type","desktop_result"},{"id",charts[5]},
                                               {"ok",false},{"code","busy"}});
        const auto extra = chart("house", 7);
        home.flushDetails();
        QCOMPARE(sent.size(), 6);
        home.setRoute("house", "replacement");
        const auto fresh = chart("house", 8);
        home.flushDetails();
        QCOMPARE(sent.size(), 7);
        QCOMPARE(sent.last()[1].toString(), "replacement");
        QCOMPARE(sent.last()[2].toJsonObject()["id"].toString(), fresh);
        QVERIFY(home.houses_["house"].detailQueue.isEmpty());
        QVERIFY(!home.pending_.contains(extra));
    }

    void cameraPreviewsShareDetailQueue() {
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","house"},{"enabled",true}}});
        home.setRoute("house", "local");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto enqueue = [&](const QString &kind, const QString &name) {
            return home.detail("house", {{"entity_id", name}}, kind, {});
        };
        const auto first = enqueue("camera", "camera.one");
        const auto second = enqueue("camera", "camera.two");
        const auto removed = enqueue("camera", "camera.removed");
        const auto third = enqueue("camera", "camera.three");
        const auto sensor = enqueue("history", "sensor.total");
        const auto calendar = enqueue("calendar", "calendar.events");
        const auto list = enqueue("todo", "todo.shopping");
        const auto last = enqueue("history", "sensor.power");
        home.cancel(removed);
        // Both types make progress without reordering requests within a type.
        // Advance the pacing deadline explicitly and reply after each send.
        for (const auto &id : {sensor, first, calendar, second, list, third, last}) {
            home.houses_["house"].nextDetail = QDeadlineTimer{};
            home.houses_["house"].detailWindow.clear();
            home.flushDetails();
            QCOMPARE(requests.size(), 1);
            const auto request = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(request["id"].toString(), id);
            home.receiveMessage("house", "local", {{"type","desktop_result"},{"id",id},{"ok",true}});
        }
        QVERIFY(home.houses_["house"].detailQueue.isEmpty());
        QVERIFY(home.pending_.isEmpty());
    }

    void cameraSlotAndOverloadRecovery()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        home.receiveMessage("house", "route", {{"type","desktop_ready"},{"camera_stream",true}});
        const auto left = home.openCamera("house", {{"entity_id","camera.left"}}, 24);
        const auto right = home.openCamera("house", {{"entity_id","camera.right"}}, 24);
        QVERIFY(!left.isEmpty() && !right.isEmpty());
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QSignalSpy results(&home, &DesktopHomeAssistant::result);
        const auto take = [&] { return requests.takeFirst()[2].toJsonObject(); };
        const QVariantMap binding{{"installationId", "house"}, {"entityId", "camera.third"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", QVariantMap{{"display", binding}}}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = take();
        const QVariantMap row{{"entity_id","camera.third"},{"domain","camera"},{"state","idle"},{"available",true}};
        home.receiveMessage("house","route",{{"type","desktop_result"},{"id",sub["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        QTRY_COMPARE(requests.size(), 1);
        const auto still = take();
        QCOMPARE(still["op"].toString(), "detail");
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        QVERIFY(camera->property("intervalMs").toInt() >= 500);
        // Hiding one of two live tiles wakes the waiting tile immediately.
        home.cancel(left);
        QTRY_COMPARE(requests.size(), 3);
        QCOMPARE(take()["target"].toString(), left);
        QCOMPARE(take()["target"].toString(), still["id"].toString());
        const auto open = take();
        QCOMPARE(open["op"].toString(), "camera_open");
        QVERIFY(!home.cameraSlotAvailable("house"));
        auto *timer = camera->findChild<QObject *>("cameraStreamRetry");
        QVERIFY(timer);
        // Saturate the local per-home queue during the next camera open.
        camera->setProperty("visible",false);
        QTRY_COMPARE(requests.size(),1);
        QCOMPARE(take()["target"].toString(),open["id"].toString());
        QStringList searches;
        for (int i = 0; i < 59; ++i) searches << home.search("house",QString::number(i),"",0);
        QCOMPARE(requests.size(),59);
        requests.clear();
        results.clear();
        camera->setProperty("visible",true);
        QTRY_COMPARE(results.size(),1);
        QCOMPARE(results.first()[2].toMap()["code"].toString(),"busy");
        QVERIFY(timer->property("running").toBool());
        QCOMPARE(timer->property("interval").toInt(),1500);
        QVERIFY(camera->property("intervalMs").toInt() >= 500);
        for (const auto &id : searches) home.cancel(id);
        const auto hasRequest = [&](const QString &op) {
            for (const auto &event : requests)
                if (event[2].toJsonObject()["op"].toString() == op) return true;
            return false;
        };
        QTRY_VERIFY(hasRequest("detail"));
        QTRY_VERIFY_WITH_TIMEOUT(hasRequest("camera_open"), 4000);
        QVERIFY(!timer->property("running").toBool());
        QVERIFY(!home.cameraSlotAvailable("house"));
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void cameraStreamFollowsVisibleWidget()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto take = [&] { return requests.takeFirst()[2].toJsonObject(); };
        const QVariantMap binding{{"installationId", "house"}, {"entityId", "camera.printer"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", QVariantMap{{"display", binding}}}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = take();
        const QVariantMap row{{"entity_id", "camera.printer"}, {"registry_id", "printer-id"},
                              {"domain", "camera"}, {"state", "idle"}, {"available", true}};
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", true},
                            {"id", subscription["id"].toString()}, {"rows", QVariantList{row}}});
        QTRY_COMPARE(requests.size(), 1);
        const auto snapshot = take();
        QCOMPARE(snapshot["op"].toString(), "detail");
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        auto *frame = camera->findChild<QQuickItem *>("cameraFrame");
        auto *mode = camera->findChild<QQuickItem *>("cameraPlaybackMode");
        auto *timer = camera->findChild<QObject *>("cameraStreamRetry");
        QVERIFY(frame && mode && timer);

        // A late stream capability must retire the outstanding snapshot first.
        home.receiveMessage("house", "route", {{"type", "desktop_ready"}, {"camera_stream", true}});
        QTRY_COMPARE(requests.size(), 2);
        QCOMPARE(take()["target"].toString(), snapshot["id"].toString());
        const auto open = take();
        QCOMPARE(open["op"].toString(), "camera_open");
        QCOMPARE(open["fps"].toInt(), 24);
        QCOMPARE(open["expected_registry_id"].toString(), "printer-id");
        QVERIFY(!camera->property("autoRefresh").toBool());
        const auto jpeg = [](int width) {
            QImage pixels(width, 9, QImage::Format_RGB32);
            pixels.fill(Qt::green);
            QBuffer buffer;
            if (!buffer.open(QIODevice::WriteOnly) || !pixels.save(&buffer, "JPEG")) return QString{};
            return "data:image/jpeg;base64," + QString::fromLatin1(buffer.data().toBase64());
        };
        const auto sendFrame = [&](const QString &id, int sequence, int width) {
            home.receiveMessage("house", "route", {{"type", "desktop_camera"}, {"id", id}, {"seq", sequence},
                {"image", jpeg(width)}});
        };
        const QString id = open["id"].toString();
        sendFrame(id, 1, 16);
        sendFrame(id, 2, 32);
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(32, 9));
        QTRY_COMPARE(mode->property("text").toString(), "Live");
        QTRY_COMPARE(requests.size(), 2);
        for (int sequence : {1, 2}) {
            const auto ack = take();
            QCOMPARE(ack["op"].toString(), "camera_ack");
            QCOMPARE(ack["target"].toString(), id);
            QCOMPARE(ack["seq"].toInt(), sequence);
        }
        sendFrame(id, 3, 32); // Identical pictures still release credit.
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 3);
        sendFrame(id, 4, 64);
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(64, 9));
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 4);
        QVERIFY(!camera->property("autoRefresh").toBool());

        // A previously working camera should not be stuck on snapshots for
        // the full unsupported-source retry period after a short interruption.
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", false},
            {"id", id}, {"code", "stream_unavailable"}});
        QTRY_COMPARE(requests.size(), 1);
        const auto interim = take();
        QCOMPARE(interim["op"].toString(), "detail");
        QVERIFY(timer->property("running").toBool());
        QCOMPARE(timer->property("interval").toInt(), 1500);
        QVERIFY(camera->property("intervalMs").toInt() >= 500);
        QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 2, 4000);
        QCOMPARE(take()["target"].toString(), interim["id"].toString());
        const auto recovered = take();
        QCOMPARE(recovered["op"].toString(), "camera_open");
        QVERIFY(!timer->property("running").toBool());
        sendFrame(recovered["id"].toString(), 1, 80);
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(80, 9));
        QTRY_COMPARE(mode->property("text").toString(), "Live");
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 1);

        // A single still followed by a timeout is not a continuous stream.
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", false},
            {"id", recovered["id"].toString()}, {"code", "timeout"}});
        QTRY_COMPARE(requests.size(), 1);
        const auto afterStill = take();
        QCOMPARE(afterStill["op"].toString(), "detail");
        QCOMPARE(timer->property("interval").toInt(), 30000);
        camera->setProperty("visible", false);
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["target"].toString(), afterStill["id"].toString());
        QVERIFY(!timer->property("running").toBool());
        sendFrame(id, 5, 128);
        QTRY_VERIFY(frame->property("source").toUrl().isEmpty());
        camera->setProperty("visible", true);
        QTRY_COMPARE(requests.size(), 1);
        const auto reopened = take();
        QCOMPARE(reopened["op"].toString(), "camera_open");
        QVERIFY(reopened["id"] != open["id"]);
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", false},
            {"id", reopened["id"].toString()}, {"code", "stream_unavailable"}});
        QTRY_COMPARE(requests.size(), 1);
        const auto still = take();
        QCOMPARE(still["op"].toString(), "detail");
        const auto retained = jpeg(32);
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", true},
            {"id", still["id"].toString()}, {"data", QVariantMap{{"image", retained}}}});
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(32, 9));
        QCOMPARE(mode->property("text").toString(), "Snapshot");
        QTRY_COMPARE(requests.size(), 1);
        const auto fallback = take();
        QCOMPARE(fallback["op"].toString(), "detail");
        QVERIFY(timer->property("running").toBool());
        QCOMPARE(timer->property("interval").toInt(), 30000);
        QCOMPARE(camera->property("intervalMs").toInt(), 67);
        QVERIFY(timer->setProperty("interval", 100));
        QTRY_COMPARE(requests.size(), 2);
        QCOMPARE(take()["target"].toString(), fallback["id"].toString());
        const auto restart = take();
        QCOMPARE(restart["op"].toString(), "camera_open");
        QCOMPARE(frame->property("source").toUrl(), QUrl(retained));
        sendFrame(restart["id"].toString(), 1, 32); // Matches retained snapshot exactly.
        QTRY_COMPARE(mode->property("text").toString(), "Live");
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 1);
        sendFrame(restart["id"].toString(), 2, 48);
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(48, 9));
        QTRY_COMPARE(requests.size(), 1);
        QCOMPARE(take()["seq"].toInt(), 2);
        home.receiveMessage("house", "route", {{"type", "desktop_result"}, {"ok", false},
            {"id", restart["id"].toString()}, {"code", "forbidden"}});
        QTRY_VERIFY(frame->property("source").toUrl().isEmpty());
        QVERIFY(!camera->property("fetchDetails").toBool());
        QVERIFY(!timer->property("running").toBool());
        QVERIFY(requests.isEmpty());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void cameraWidgetRecoversFromCachedFrames()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId", "house"}, {"entityId", "camera.printer"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml", {
            {"definition", QVariantMap{{"kind", "HaCamera"}, {"body", "details/CameraTile.qml"}, {"control", false}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
            {"widgetSettings", QVariantMap{{"display", binding}}}
        });
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscribe = requests.takeFirst()[2].toJsonObject();
        const QJsonObject row{{"entity_id", "camera.printer"}, {"domain", "camera"}, {"state", "idle"}, {"available", true}};
        home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"ok", true},
                            {"id", subscribe["id"]}, {"rows", QJsonArray{row}}}.toVariantMap());
        QTRY_COMPARE(requests.size(), 1);
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *camera = loader->property("item").value<QObject *>();
        QVERIFY(camera);
        auto *frame = camera->findChild<QQuickItem *>("cameraFrame");
        auto *notice = camera->findChild<QQuickItem *>("cameraStaleNotice");
        auto *timer = camera->findChild<QObject *>("cameraUnchangedTimer");
        QVERIFY(frame && notice && timer);
        QCOMPARE(camera->property("intervalMs").toInt(), 67);
        // Shorten the stale-warning delay without changing the real frame cadence.
        QVERIFY(timer->setProperty("interval", 500));
        const auto image = [](Qt::GlobalColor colour) {
            QImage pixels(16, 9, QImage::Format_RGB32);
            pixels.fill(colour);
            QBuffer out;
            out.open(QIODevice::WriteOnly);
            if (!pixels.save(&out, "PNG")) return QString{};
            return "data:image/png;base64," + QString::fromLatin1(out.data().toBase64());
        };
        const QString original = image(Qt::red);
        QVERIFY(!original.isEmpty());
        auto respond = [&](const QString &url, bool fromStream = false, const QString &error = {}) {
            const auto query = requests.takeFirst()[2].toJsonObject();
            QJsonObject reply{{"type", "desktop_result"}, {"id", query["id"]}, {"ok", error.isEmpty()}};
            if (error.isEmpty()) reply["data"] = QJsonObject{{"image", url}, {"stream_frame", fromStream}};
            else reply["code"] = error;
            home.receiveMessage("house", "route", reply.toVariantMap());
        };
        respond(original);
        QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(16, 9));
        const auto renderedPixel = [&] {
            const auto image = widget.window.grabWindow();
            const auto centre = (frame->mapToScene(frame->boundingRect().center()) * widget.window.devicePixelRatio()).toPoint();
            return image.rect().contains(centre) ? image.pixelColor(centre) : QColor();
        };
        QTRY_COMPARE(renderedPixel(), QColor(Qt::red));
        const auto bounds = frame->mapRectToScene(frame->boundingRect());
        QTRY_COMPARE(requests.size(), 1);
        QTRY_VERIFY(notice->isVisible());
        QCOMPARE(frame->mapRectToScene(frame->boundingRect()), bounds);
        QVERIFY(timer->setProperty("interval", 8000));
        respond(original);
        QTRY_COMPARE(requests.size(), 1);
        QVERIFY(notice->isVisible());
        for (const auto colour : {Qt::blue, Qt::green, Qt::red}) {
            QVERIFY(requests.first()[2].toJsonObject()["prefer_stream"].toBool());
            const auto next = image(colour);
            respond(next, true);
            QTRY_COMPARE(frame->property("source").toUrl(), QUrl(next));
            QTRY_COMPARE(renderedPixel(), QColor(colour));
            QCOMPARE(frame->mapRectToScene(frame->boundingRect()), bounds);
            QTRY_COMPARE(requests.size(), 1);
            QVERIFY(frame->property("hasFrame").toBool());
            QVERIFY(!notice->isVisible());
        }
        // Simulate a static provider and verify backoff without a long real-time sleep.
        camera->setProperty("changedAt", camera->property("requestedAt").toDouble() - 4200);
        QCOMPARE(camera->property("intervalMs").toInt(), 1000);
        respond(image(Qt::green));
        QTRY_COMPARE(camera->property("intervalMs").toInt(), 67);
        QTRY_COMPARE(requests.size(), 1);
        respond(original);
        QTRY_COMPARE(requests.size(), 1);
        respond({}, false, "snapshot_unavailable");
        QTRY_VERIFY(notice->isVisible());
        QCOMPARE(frame->property("source").toUrl(), QUrl(original));
        QCOMPARE(camera->property("intervalMs").toInt(), 5000);
        QVERIFY(QMetaObject::invokeMethod(camera, "reload"));
        QTRY_COMPARE(requests.size(), 1);
        respond(image(Qt::blue), true);
        QTRY_VERIFY(!notice->isVisible());
        QTRY_COMPARE(requests.size(), 1);
        respond({}, false, "denied");
        QTRY_VERIFY(frame->property("source").toUrl().isEmpty());
        QVERIFY(!notice->isVisible());
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void automaticEntityReadingsAndDetails_data()
    {
        QTest::addColumn<QString>("domain");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QString>("expected");
        QTest::addColumn<QString>("detail");
        QTest::newRow("temperature sensor") << QString("sensor") << QString("22.3") << QString("22.3 °C") << QString();
        QTest::newRow("door") << QString("binary_sensor") << QString("on") << QString("Open") << QString();
        QTest::newRow("person") << QString("person") << QString("not_home") << QString("Away") << QString();
        QTest::newRow("custom domain") << QString("custom_meter") << QString("Sampling") << QString("Sampling") << QString();
        QTest::newRow("event before its first occurrence") << QString("event") << QString("unknown") << QString("No events yet") << QString();
        QTest::newRow("image before its first update") << QString("image") << QString("unknown") << QString() << QString("image");
        for (const char *domain : {"calendar", "camera", "weather", "image", "todo", "group"})
            QTest::newRow(domain) << QString::fromLatin1(domain) << QString("idle") << QString() << QString::fromLatin1(domain);
    }

    void automaticEntityReadingsAndDetails()
    {
        QFETCH(QString, domain);
        QFETCH(QString, state);
        QFETCH(QString, expected);
        QFETCH(QString, detail);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "house"}, {"enabled", true}}});
        home.setRoute("house", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString entityId = domain + ".test";
        const QVariantMap binding{{"installationId", "house"}, {"entityId", entityId}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"definition", QVariantMap{{"kind", "HaEntity"}, {"control", true}}},
                      {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224},
                      {"widgetSettings", QVariantMap{{"display", binding}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject().value("id").toString();
        QJsonObject row{{"entity_id", entityId}, {"domain", domain}, {"name", "Selected entity"},
                        {"state", state}, {"available", true}, {"attributes", QJsonObject{{"device_class", "door"}}}};
        if (domain == "sensor") row["unit"] = QStringLiteral("°C");
        home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"ok", true}, {"id", id},
                            {"rows", QJsonArray{row}}}.toVariantMap());
        QVERIFY(!widget.object->property("canAct").toBool());
        if (detail.isEmpty()) {
            QQuickItem *reading = nullptr;
            QTRY_VERIFY((reading = visualChild(widget.window.contentItem(), "desktopEntityReading")));
            QCOMPARE(reading->property("text").toString(), expected);
            QVERIFY(widget.object->property("actionStatus").toString().isEmpty());
            QVERIFY(requests.isEmpty());
        } else {
            QTRY_COMPARE(requests.size(), 1);
            const auto args = requests.takeFirst();
            const auto query = args[2].toJsonObject();
            QCOMPARE(args[0].toString(), "house");
            QCOMPARE(query.value("op").toString(), "detail");
            QCOMPARE(query.value("kind").toString(), detail);
            QCOMPARE(query.value("binding").toObject().value("entity_id").toString(), entityId);
            QObject *camera = nullptr;
            if (domain == "camera" || domain == "image") {
                auto *loader = visualChild(widget.window.contentItem(), "desktopEntityDetail");
                QVERIFY(loader);
                camera = loader->property("item").value<QObject *>();
                QVERIFY(camera);
                QCOMPARE(camera->property("intervalMs").toInt(), domain == "image" ? 60000 : 67);
                QVERIFY(!camera->property("autoRefresh").toBool());
            }
            if (domain == "camera") {
                const QString png = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGNgYGAAAAAEAAH2FzhVAAAAAElFTkSuQmCC";
                home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"id", query["id"]},
                    {"ok", true}, {"data", QJsonObject{{"image", png}}}}.toVariantMap());
                auto *frame = camera->findChild<QQuickItem *>("cameraFrame");
                QVERIFY(frame);
                QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(1, 1));
                // A camera must refresh even if HA's entity state remains idle.
                QTRY_COMPARE(requests.size(), 1);
                const auto next = requests.takeFirst()[2].toJsonObject();
                QCOMPARE(next.value("binding"), query.value("binding"));
                QCOMPARE(next.value("kind"), query.value("kind"));
                QVERIFY(!camera->property("autoRefresh").toBool());
                QVERIFY(QMetaObject::invokeMethod(camera, "reload"));
                QVERIFY(requests.isEmpty());
                const QString second = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAIAAAB7QOjdAAAADUlEQVR4nGP4zwAE/wEHAAH/4iOeWQAAAABJRU5ErkJggg==";
                home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"id", next["id"]},
                    {"ok", true}, {"data", QJsonObject{{"image", second}}}}.toVariantMap());
                QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(2, 1));
                QTRY_COMPARE(requests.size(), 1);
                const auto refresh = requests.takeFirst()[2].toJsonObject();
                home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"id", refresh["id"]},
                    {"ok", false}, {"code", "timeout"}, {"message", "Timed out"}}.toVariantMap());
                auto *notice = camera->findChild<QQuickItem *>("cameraStaleNotice");
                QVERIFY(notice);
                QTRY_VERIFY(notice->isVisible());
                QVERIFY(!camera->property("receivedAt").toString().isEmpty());
                QCOMPARE(camera->property("intervalMs").toInt(), 5000);
                QCOMPARE(frame->property("sourceSize").toSize(), QSize(2, 1));
                QVERIFY(QMetaObject::invokeMethod(camera, "reload"));
                QTRY_COMPARE(requests.size(), 1);
                const auto retry = requests.takeFirst()[2].toJsonObject();
                home.receiveMessage("house", "route", QJsonObject{{"type", "desktop_result"}, {"id", retry["id"]},
                    {"ok", true}, {"data", QJsonObject{{"image", png}}}}.toVariantMap());
                QTRY_COMPARE(frame->property("sourceSize").toSize(), QSize(1, 1));
                QTRY_VERIFY(!notice->isVisible());
                QCOMPARE(camera->property("intervalMs").toInt(), 67);
            }
        }
        QVERIFY2(widget.warnings.isEmpty(), qPrintable(widget.warnings.join('\n')));
    }

    void nativeGraphOptionsAndYaml()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr,dir.path(),&home);
        const QVariantMap primary{{"name","CPU"},{"color","#dd5c41"},{"y_axis","primary"}};
        const QVariantMap load{{"entity","sensor.load"},{"y_axis","secondary"},{"decimals",1}};
        const QVariantMap graph{{"hours_to_show",3},{"primary",primary},{"lower_bound_secondary",0},
                                {"upper_bound_secondary",100},{"entities",QVariantList{load}}};
        auto widget = profile("default","chart")["widgets"].toList().first().toMap();
        widget["kind"] = "HaGraph";
        const QVariantMap settings{{"display",QVariantMap{{"installationId","home"},{"entityId","sensor.cpu"}}},
                                    {"graph",graph}};
        widget["settings"] = settings;
        const auto result = backend.parseWidgetYaml(backend.widgetYaml(widget));
        QVERIFY2(result["error"].toString().isEmpty(), qPrintable(result["error"].toString()));
        QCOMPARE(result["widget"].toMap()["settings"].toMap(),settings);
        const auto invalid = [&](QVariantMap options) {
            widget["settings"] = QVariantMap{{"graph",options}};
            return !backend.parseWidgetYaml(backend.widgetYaml(widget))["error"].toString().isEmpty();
        };
        QVERIFY(invalid({{"entities",QVariantList{"bad"}}}));
        QVERIFY(invalid({{"entities",QVariantList{"sensor." + QString(249,'a')}}}));
        QVERIFY(!invalid({{"entities",QVariantList{"sensor." + QString(248,'a')}}}));
        QVERIFY(invalid({{"primary","bad"}}));
        QVERIFY(invalid({{"hours_to_show",-1}}));
        QVERIFY(invalid({{"upper_bound",0},{"lower_bound",100}}));
        QVERIFY(invalid({{"y_axis",QVariantMap{{"secondary",QVariantMap{{"upper_bound",0},{"lower_bound",100}}}}}}));
        QVERIFY(invalid({{"period","5minute"},{"hours_to_show",24 * 32}}));
        QVERIFY(invalid({{"lower_bound","no"}}));
        QVERIFY(!invalid({{"lower_bound","~0"},{"upper_bound","~100"}}));
        Scene scene(backend,"widgets/homeassistant/GraphInspector.qml",{{"width",360},{"settings",settings},
                    {"bridge",QVariant::fromValue(&home)},{"widgetId","chart"}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto find = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QVERIFY(find("graphAxis1") && find("graphAdvanced"));
        QCOMPARE(find("graphAxis1")->property("currentIndex").toInt(),2);
        QSignalSpy changed(scene.object.get(),SIGNAL(changed(QVariant)));
        QVERIFY(changed.isValid());
        auto editor = scene.engine.newQObject(scene.object.get());
        editor.property("addSeries").callWithInstance(editor,{scene.engine.toScriptValue(QVariantMap{{"id","other"}}),
            scene.engine.toScriptValue(QVariantMap{{"entity_id","sensor.other"}})});
        QVERIFY(changed.isEmpty());
        find("graphAdvanced")->setProperty("checked", true);
        QTRY_VERIFY(find("lovelaceOptions"));
        QVERIFY(!find("graphAxis1")->isEnabled());
        QVERIFY(!find("graphWindow")->isEnabled());
        auto panel = scene.engine.newQObject(find("lovelaceOptions"));
        panel.property("select").callWithInstance(panel,{"hours_to_show"});
        panel.setProperty("draft","6");
        QVERIFY(QMetaObject::invokeMethod(find("graphApplyOptions"),"clicked"));
        QTRY_COMPARE(changed.size(),1);
        QVERIFY(find("graphWindow")->isEnabled());
        const auto update = qvariant_cast<QJSValue>(changed[0][0]).toVariant().toMap();
        QCOMPARE(update["hours_to_show"].toInt(),6);
        QCOMPARE(update["entities"].toList().size(),1);
        changed.clear();
        const QVariantMap nested{{"lower_bound",5},{"upper_bound",55}};
        auto extraOnly = graph;
        extraOnly["entities"] = QVariantList{load,"sensor.memory"};
        extraOnly["show"] = QVariantMap{{"legend",false},{"graph","bar"}};
        extraOnly["y_axis"] = QVariantMap{{"primary",nested}};
        scene.object->setProperty("settings",QVariantMap{{"graph",extraOnly}});
        const auto takeChange = [&] { return changed.takeFirst()[0].value<QJSValue>().toVariant().toMap(); };
        editor.property("editRow").callWithInstance(editor,{1,scene.engine.toScriptValue(QVariantMap{{"name","RAM"}})});
        QCOMPARE(changed.size(),1);
        const auto renamed = takeChange();
        QCOMPARE(renamed["primary"].toMap(),primary);
        QCOMPARE(renamed["entities"].toList().first().toMap(),load);
        QCOMPARE(renamed["entities"].toList().last().toMap()["entity"].toString(),"sensor.memory");
        editor.property("editRow").callWithInstance(editor,{0,QJSValue(QJSValue::NullValue)});
        QCOMPARE(changed.size(),1);
        QCOMPARE(takeChange()["entities"].toList(),QVariantList{"sensor.memory"});
        QCOMPARE(find("graphType")->property("currentIndex").toInt(),1);
        QVERIFY(!find("graphLegend")->property("checked").toBool());
        editor.property("setGraphType").callWithInstance(editor,{"line"});
        editor.property("setLegend").callWithInstance(editor,{true});
        QCOMPARE(changed.size(),2);
        QCOMPARE(takeChange()["show"].toMap()["graph"].toString(),"line");
        QVERIFY(takeChange()["show"].toMap()["legend"].toBool());
        auto *lower = find("graphBound-lower_bound");
        QVERIFY(lower);
        QCOMPARE(lower->property("text").toString(),"5");
        for (const auto bad : {"not a number", "55", "60"}) {
            lower->setProperty("text",bad);
            QVERIFY(QMetaObject::invokeMethod(lower,"editingFinished"));
            QVERIFY(changed.isEmpty());
            QCOMPARE(lower->property("text").toString(),"5");
        }
        editor.property("setBound").callWithInstance(editor,{"lower_bound","12"});
        QCOMPARE(changed.size(),1);
        QCOMPARE(takeChange()["y_axis"].toMap()["primary"].toMap()["lower_bound"].toInt(),12);
        find("graphBoundSide")->setProperty("currentIndex",1);
        QTRY_COMPARE(lower->property("text").toString(),"0");
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void graphSparseStatsAndTemperatureChanges()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import "widgets/homeassistant/details/Graph.js" as Graph
            QtObject {
                function check() {
                    const hour = 3600000;
                    const cfg = Graph.configuration({hours_to_show:24, period:"hour", graph:"bar",
                        stat_types:["mean"]},"sensor.sample","white");
                    const model = Graph.layout(cfg,[{data:{start:0, end:24*hour, period:"hour",
                        points:[{time:hour,stats:{mean:5},duration_ms:hour},
                            {time:8*hour,stats:{mean:11},break_before:true,duration_ms:hour}]}}],24*hour);
                    const line = model.lines[0], pt = line.segments[1][0];
                    const box = Graph.barBox(pt,line,cfg,model,480,0,1);
                    if (box.w !== 18 || box.x !== 161) return "bar covers outage";
                    if (Graph.nearest(line, 4*hour, hour, hour)) return "gap has value";
                    if (Graph.nearest(line, 8.8*hour, hour, hour)?.raw !== 11) return "wrong period";
                    const multi = Graph.configuration({hours_to_show:3,period:"hour",
                        stat_types:["mean","max"]},"sensor.sample","white");
                    const series = Graph.layout(multi,[{data:{start:0,end:3*hour,period:"hour",
                        points:[{time:0,stats:{mean:5,max:8}},
                            {time:2*hour,stats:{mean:7,max:9},break_stats:["mean"]}]}}],3*hour).lines;
                    if (series[0].segments.length !== 2 || series[1].segments.length !== 1)
                        return "downsampled gap broke the wrong series";
                    // Switching to a longer range retains the short-range settings.
                    for (const mode of ["diff","delta"]) {
                        const longRange = Graph.configuration({hours_to_show:72, aggregate_func:mode,
                            stat_types:["mean","change"], primary:{unit:"°C"}},"sensor.sample","white");
                        const request = Graph.query(longRange, longRange.rows[0]);
                        if (request.period !== "day" || request.aggregate_func) return "unexpected statistics query";
                        const lines = Graph.layout(longRange,[{data:{start:hour,end:73*hour,period:"day",points:[
                            {time:hour,unit:"°F",stats:{mean:68,change:-18}},
                            {time:25*hour,unit:"°F",stats:{mean:77,change:9}}]}}],73*hour).lines;
                        if (lines[0].stats.minimum !== 20 || lines[0].stats.last !== 25 ||
                            lines[1].stats.minimum !== -10 || lines[1].stats.last !== 5)
                            return "raw " + mode + " changed recorder statistics";
                    }
                    const opts = Graph.configuration({period:"auto", aggregate_func:"diff",
                        primary:{unit:"°C"}},"sensor.sample","white");
                    if (opts.period) return "auto requested statistics for short range";
                    const change = Graph.layout(opts,[{data:{start:0,end:hour,aggregate_func:"diff",
                        points:[{time:0,value:18,unit:"°F"},{time:hour,value:-18,unit:"°F"}]}}],hour).lines[0];
                    if (change.stats.minimum !== -10 || change.stats.maximum !== 10) return "converted as absolute";
                    if (Graph.nearest(change,0.5*hour,1000)) return "distant reading reported";
                    const mapCfg = Graph.configuration({state_map:[{value:"away",label:"Out"},"home","home"],
                        aggregate_func:"last"},"person.resident","white");
                    const query = Graph.query(mapCfg,mapCfg.rows[0]);
                    if (JSON.stringify(query.state_map) !== '["away","home"]' || query.buckets)
                        return "mapped states not requested as raw tokens";
                    const mapped = Graph.layout(mapCfg,[{data:{start:0,end:hour,points:[
                        {time:0,value:"away"},{time:hour,value:"home",break_before:true}]}}],hour).lines[0];
                    if (mapped.segments.length !== 2 || mapped.stats.minimum !== 0 || mapped.stats.last !== 1)
                        return "mapped history differs from live";
                    const longId = "sensor." + "a".repeat(248);
                    const exact = Graph.configuration({entities:[longId + "x"]},longId,"white");
                    if (exact.rows.length !== 1 || exact.rows[0].entity !== longId) return "entity was truncated";
                    const ref = Graph.configuration({primary:{unit:"°C",fixed_value:true},aggregate_func:"diff"},
                        "sensor.reference","white");
                    const constant = Graph.layout(ref,[{value:68,recordedUnit:"°F"}],hour).lines[0];
                    if (constant.stats.last !== 20) return "absolute reference treated as a delta";
                    for (const x of [0,hour]) {
                        const bars = [0,1,2].map(i => Graph.barBox({x},change,opts,{start:0,end:hour},1200,i,3));
                        if (bars[0].x < 0 || bars[2].x + bars[2].w > 1200.001
                            || bars[2].x - bars[0].x < 2 * bars[0].w - 0.001) return "overlapping bars";
                    }
                    return "ok";
                }
            })", QUrl(WHAT_DESKTOP_QML_URL "GraphProbe.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object,qPrintable(component.errorString()));
        const auto api = engine.newQObject(object.get());
        QCOMPARE(api.property("check").callWithInstance(api).toString(),"ok");
    }

    void graphAxisSettingsFollowResolvedUnits()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import "widgets/homeassistant/details/Graph.js" as Graph
            QtObject {
                function check() {
                    const input = (unit, value) => ({unit, data:{points:[{time:1000,value}]}});
                    const chart = (options, inputs) => Graph.layout(
                        Graph.configuration(options,"sensor.temp","white"), inputs, 1000);
                    const pair = [input("°C", 54), input("%", 35)];
                    const options = {entities:["sensor.load"], y_axis:{secondary:{value_factor:2}}};
                    const auto = chart(options, pair).lines[1];
                    if (auto.axis.key !== "secondary" || auto.stats.last !== 70) return "auto multiplier";
                    if (chart(options, [pair[1],pair[1]]).lines[1].stats.last !== 35) return "unit changed";
                    options.entities = [{entity:"sensor.load",value_factor:3}];
                    if (chart(options, pair).lines[1].stats.last !== 105) return "series override";
                    options.entities = [{entity:"sensor.load",y_axis:"primary"}];
                    if (chart(options, pair).lines[1].stats.last !== 35) return "explicit left";
                    options.entities = ["sensor.load"];
                    const flat = (v,b) => chart(b,[input("%",v)]).axes[0];
                    const lo = flat(0,{lower_bound:0}), hi = flat(100,{upper_bound:100});
                    if (lo.lo !== 0 || lo.hi <= 0 || hi.hi !== 100 || hi.lo >= 100) return "flat hard end";
                    const min = flat(1,{lower_bound:0,min_bound_range:10});
                    const max = flat(99,{upper_bound:100,min_bound_range:10});
                    if (min.lo !== 0 || min.hi !== 10 || max.lo !== 90 || max.hi !== 100)
                        return "range must expand only on free side";
                    const both = flat(3,{lower_bound:0,upper_bound:5,min_bound_range:10});
                    if (both.lo !== 0 || both.hi !== 5) return "fixed limits outrank minimum range";
                    const soft = flat(100,{upper_bound:"~100",min_bound_range:10});
                    if (soft.lo !== 95 || soft.hi !== 105) return "soft limits must still allow padding";
                    const inverted = flat(1,{logarithmic:true,y_axis:{primary:{lower_bound:1,invert:true}}});
                    if (inverted.hi !== 0 || inverted.lo <= inverted.hi) return "inverted log limit";
                    const recorded = [{data:{points:[{time:1000,value:68,unit:"°F"}]}},
                                      {data:{points:[{time:1000,value:25,unit:"W"}]}}];
                    const card = {type:"history-graph", _whatGraphType:"what-sensor-graph-card",
                        entities:[{entity:"sensor.temp",unit:"°C"},{entity:"sensor.power",unit:"°C"}]};
                    const imported = () => Graph.layout(Graph.configuration(card,"","white"), recorded, 1000);
                    const separate = imported();
                    if (separate.axes.length !== 2 || separate.lines[0].stats.last !== 68
                            || separate.lines[0].unit !== "°F") return "slot labels changed recorded units";
                    card.scale = "shared";
                    if (imported().axes.length !== 1) return "explicit shared scale";
                    card._whatGraphType = "mini-graph-card";
                    if (imported().lines[0].stats.last !== 20
                            || chart({primary:{unit:"°C"}}, [recorded[0]]).lines[0].stats.last !== 20)
                        return "ordinary graph conversion";
                    return "ok";
                }
            })", QUrl(WHAT_DESKTOP_QML_URL "AxisProbe.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        const auto api = engine.newQObject(object.get());
        QCOMPARE(api.property("check").callWithInstance(api).toString(),"ok");
    }

    void dashboardIncubatedChartShowsRecordedPoints()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","flat"},{"enabled",true},{"connected",true}}}, "flat");
        home.setRoute("flat","local");
        home.receiveMessage("flat","local",{{"type","desktop_ready"},{"widget_templates",true}});
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        auto doc = profile("Graphs", "dash");
        auto widget = doc["widgets"].toList().first().toMap();
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard", true},
            {"lovelaceYaml", "views:\n  - cards:\n      - {type: sensor, entity: sensor.cpu, graph: line}\n"},
            {"display", QVariantMap{{"installationId","flat"}}}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY(backend.saveProfile("Graphs", doc));
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        scene.object->setProperty("editMode", false);
        scene.engine.setIncubationController(scene.window.incubationController());
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        QVERIFY(backend.selectProfile("Graphs"));
        const auto chart = [&] { return visualChild(scene.window.contentItem(), "combinedHistory"); };
        QTRY_VERIFY(chart());
        QTRY_VERIFY(!requests.isEmpty());
        const auto sub = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(sub["op"].toString(), "subscribe");
        const QVariantList readings{QVariantMap{{"entity_id","sensor.cpu"},{"domain","sensor"},{"state","55"},
            {"state_present",true},{"unit","%"},{"available",true}}};
        home.receiveMessage("flat","local",{{"type","desktop_result"},{"ok",true},{"id",sub["id"].toString()},
            {"rows",readings}});
        QTRY_VERIFY(!requests.isEmpty());
        const auto request = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(request["kind"].toString(), "history");
        auto reply = QJsonDocument::fromJson(R"({
            "type":"desktop_result","ok":true,
            "data":{"start":1700000000000,"end":1700086400000,
                    "points":[{"time":1700000000000,"value":51,"unit":"%"},
                              {"time":1700086400000,"value":55,"unit":"%"}]}
        })").object();
        reply["id"] = request["id"].toString();
        home.receiveMessage("flat","local",reply.toVariantMap());
        // Repeater.count can report the full model before asynchronous
        // delegates are available. The completed chart must see those items.
        const auto graph = [&] { return scene.engine.newQObject(chart()); };
        QTRY_COMPARE(graph().property("sources").property("length").toInt(), 1);
        QTRY_VERIFY(graph().property("geometry").property("hasData").toBool());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void graphBeforeRecorderReplyAndAfterRevocation()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.cpu"}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",QVariantMap{{"hours_to_show",1}}}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto find = [&] { return visualChild(scene.window.contentItem(),"combinedHistory"); };
        QTRY_VERIFY(find());
        auto chart = scene.engine.newQObject(find());
        const auto geometry = [&] { return chart.property("geometry"); };
        QTRY_COMPARE(requests.size(),1);
        const auto sub = requests.takeFirst()[2].toJsonObject()["id"].toString();
        QVERIFY(!geometry().property("hasData").toBool());
        const QVariantMap row{{"entity_id","sensor.cpu"},{"domain","sensor"},{"state","55"},
            {"state_present",true},{"unit","%"},{"available",true}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",sub},{"ok",true},{"rows",QVariantList{row}}});
        QTRY_COMPARE(requests.size(),1);
        const auto history = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(history["kind"].toString(),"history");
        // The initial live sample must wake an empty chart even when the
        // recorder has yet to answer. Do not depend on the sampling timer.
        chart.property("captureSeries").callWithInstance(chart);
        QTRY_VERIFY(geometry().property("hasData").toBool());
        QCOMPARE(geometry().property("lines").property(0).property("stats").property("last").toInt(),55);
        // Empty history can still carry an incompatible time range.
        const auto end = QDateTime::currentMSecsSinceEpoch() + 1000;
        const QVariantMap reply{{"start",end - 7200000},{"end",end},{"points",QVariantList{}}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",history["id"].toString()},
            {"ok",true},{"data",reply}});
        QTRY_VERIFY(geometry().property("incomplete").toBool());
        QVERIFY(!geometry().property("hasData").toBool());
        QVERIFY(chart.property("notice").toString().contains("Update the WHAT integration"));
        const QVariantMap withdrawn{{"entity_id","sensor.cpu"},{"state","unavailable"},{"available",false}};
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",sub},{"rows",QVariantList{withdrawn}}});
        QTRY_VERIFY(!geometry().property("incomplete").toBool());
        QVERIFY(!geometry().property("hasData").toBool());
        QVERIFY(!chart.property("notice").toString().contains("Update the WHAT integration"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void graphStatisticsThroughDesktopBridge()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.temp"}};
        const QVariantMap graph{{"entities",QVariantList{"sensor.load"}},{"hours_to_show",3},
            {"period","hour"},{"stat_types",QStringList{"mean","max"}},{"value_factor_secondary",2}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto find = [&](const QString &key) { return visualChild(scene.window.contentItem(), key); };
        QTRY_VERIFY(find("combinedHistory"));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject();
        const QVariantList rows{
            QVariantMap{{"entity_id","sensor.temp"},{"domain","sensor"},{"state","54"},{"unit","°C"},{"available",true}},
            QVariantMap{{"entity_id","sensor.load"},{"domain","sensor"},{"state","35"},{"unit","%"},{"available",true}}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",subscription["id"].toString()},
            {"ok",true},{"rows",rows}});
        for (int i = 0; i < 2; ++i) {
            QTRY_VERIFY(!requests.isEmpty());
            const auto request = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(request["kind"].toString(), "history");
            // Use the bridge signal and JSON conversion. A literal JavaScript
            // array in a QML fixture hides QVariantList conversion errors.
            auto reply = QJsonDocument::fromJson(R"({
                "type":"desktop_result","ok":true,
                "data":{"start":1700000000000,"end":1700010800000,"period":"hour",
                        "points":[{"time":1700000000000,"stats":{"mean":30,"max":36}},
                                  {"time":1700007200000,"stats":{"mean":35,"max":38},"break_stats":["mean"]}]}
            })").object();
            reply["id"] = request["id"].toString();
            home.receiveMessage("home","route",reply.toVariantMap());
        }
        const auto lines = scene.engine.newQObject(find("combinedHistory")).property("geometry").property("lines");
        QCOMPARE(lines.property("length").toInt(),4);
        QCOMPARE(lines.property(0).property("segments").property("length").toInt(),2);
        QCOMPARE(lines.property(1).property("segments").property("length").toInt(),1);
        QCOMPARE(lines.property(2).property("axis").property("key").toString(),"secondary");
        QCOMPARE(lines.property(2).property("stats").property("last").toNumber(),70.);
        QVERIFY(find("graphState-1"));
        QCOMPARE(find("graphState-1")->property("text").toString(),"70 %");
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void graphAutoMappingTracksUnitChanges()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap display{{"installationId","home"},{"entityId","sensor.temp"}};
        const QVariantMap axes{
            {"primary",QVariantMap{{"state_map",QStringList{"boost","eco"}}}},
            {"secondary",QVariantMap{{"state_map",QStringList{"eco","boost"}}}}};
        const QVariantMap graph{{"entities",QVariantList{"sensor.mode"}},{"y_axis",axes},
                                {"primary",QVariantMap{{"fixed_value",true}}}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto find = [&](const QString &key) { return visualChild(scene.window.contentItem(), key); };
        QTRY_VERIFY(find("combinedHistory") && find("graphState-1"));
        QTRY_COMPARE(requests.size(), 1);
        const auto sub = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto send = [&](const QString &type, const QString &unit) {
            const QVariantList rows{
                QVariantMap{{"entity_id","sensor.temp"},{"domain","sensor"},{"state","54"},{"unit",unit},{"available",true}},
                QVariantMap{{"entity_id","sensor.mode"},{"domain","sensor"},{"state","boost"},{"available",true}}};
            home.receiveMessage("home","route",{{"type",type},{"id",sub},{"ok",true},{"rows",rows}});
        };
        const auto verify = [&](int expected, const QString &first) {
            QTRY_COMPARE(requests.size(),1);
            const auto request = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(request["binding"].toObject()["entity_id"].toString(),"sensor.mode");
            QCOMPARE(request["state_map"].toArray().first().toString(),first);
            QVERIFY(!request.contains("buckets"));
            const auto end = QDateTime::currentMSecsSinceEpoch();
            const QVariantList points{QVariantMap{{"time",end},{"value","boost"}}};
            home.receiveMessage("home","route",{{"type","desktop_result"},{"ok",true},{"id",request["id"].toString()},
                {"data",QVariantMap{{"start",end-3600000},{"end",end},{"points",points}}}});
            const auto lines = scene.engine.newQObject(find("combinedHistory")).property("geometry").property("lines");
            QCOMPARE(lines.property(1).property("stats").property("last").toNumber(),double(expected));
            QCOMPARE(find("graphState-1")->property("text").toString(),QString::number(expected));
        };
        send("desktop_result","°C");
        verify(1,"eco");
        send("desktop_states",{});
        verify(0,"boost");
        send("desktop_states","°C");
        verify(1,"eco");
        QCoreApplication::processEvents();
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceGraphPreviewSizesOnlyRenderedSeries()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QVariantList rows;
        for (int i = 0; i < 96; ++i)
            rows.append(QVariantMap{{"entity", QString("sensor.room_%1").arg(i)}, {"show_legend", i < 3}});
        QVariantMap card{{"type", "history-graph"}, {"entities", rows}};
        Scene scene(backend, "lovelace/LovelaceLeaf.qml", {{"width", 210}, {"card", card},
            {"board", QVariantMap{}}, {"installationId", ""}, {"live", false}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *leaf = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(leaf);
        QTRY_VERIFY(leaf->implicitHeight() > 200 && leaf->implicitHeight() < 400);
        const auto threeLabels = leaf->implicitHeight();
        card["show_names"] = false;
        QVERIFY(leaf->setProperty("card", card));
        QTRY_COMPARE(leaf->implicitHeight(), threeLabels - 3 * 25.);
        card["show_names"] = true;
        for (int i = 0; i < rows.size(); ++i) rows[i] = rows[i].toMap()["entity"].toString();
        card["entities"] = rows;
        QVERIFY(leaf->setProperty("card", card));
        QTRY_COMPARE(leaf->implicitHeight(), threeLabels + (16 - 3) * 25.);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceWhatGraphUnitLabelsKeepSensorScales()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home", "route");
        DesktopBackend backend(nullptr, dir.path(), &home);
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto parsed = backend.parseLovelaceYaml(QStringLiteral(
            "type: custom:what-sensor-graph-card\nscale: unit\nshow_legend: false\nslots:\n"
            "  - {entity: sensor.temp, unit: '°C'}\n"
            "  - {entity: sensor.power, unit: '°C'}\n"
            "  - {entity: sensor.load, unit: ''}\n"
            "  - {entity: sensor.total, unit: ' 1234567890123456789012345'}\n"));
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        Scene scene(backend, "lovelace/LovelaceCard.qml", {{"width",760},{"card",parsed["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        const auto label = [&](int index) {
            const auto *item = visualChild(scene.window.contentItem(), "graphState-" + QString::number(index));
            return item ? item->property("text").toString() : QString();
        };
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(subscription["bindings"].toArray().size(), 4);
        const QStringList ids{"sensor.temp","sensor.power","sensor.load","sensor.total"};
        QVariantList rows;
        for (int i = 0; i < ids.size(); ++i)
            rows.append(QVariantMap{{"entity_id",ids[i]},{"domain","sensor"},{"available",true},
                                    {"state",QString::number(68 + i)},{"unit",i ? "W" : "°F"}});
        home.receiveMessage("home", "route", {{"type","desktop_result"},{"id",subscription["id"].toString()},
                                                {"ok",true},{"rows",rows}});
        // Empty text falls back to the sensor unit. Other captions preserve
        // whitespace and stop at 24 characters, just like the HA card.
        QTRY_COMPARE(label(0), QLocale().toString(68., 'f', 1) + " °C");
        QCOMPARE(label(1), QLocale().toString(69., 'f', 1) + " °C");
        QCOMPARE(label(2), QLocale().toString(70., 'f', 1) + " W");
        QCOMPARE(label(3), QLocale().toString(71., 'f', 1) + "  12345678901234567890123");
        auto *chart = visualChild(scene.window.contentItem(), "combinedHistory");
        QVERIFY(chart && QMetaObject::invokeMethod(chart, "captureSeries"));
        const auto model = scene.engine.newQObject(chart).property("geometry");
        QCOMPARE(model.property("axes").property("length").toInt(), 2);
        QCOMPARE(model.property("lines").property(0).property("stats").property("last").toInt(), 68);
        QCOMPARE(model.property("lines").property(3).property("axis").property("unit").toString(), "W");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void lovelaceCombinedGraphKeepsAxesAndGrants()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto parsed = backend.parseLovelaceYaml(QStringLiteral(
            "type: custom:mini-graph-card\nname: Processor\nhours_to_show: 1\npoints_per_hour: 30\n"
            "line_width: 4\nsmoothing: false\nfrom: 0\nto: 100\nupdate_interval: 1\n"
            "show: {labels: true, labels_secondary: true, legend: true, extrema: true, average: true}\n"
            "entities:\n"
            "  - {entity: sensor.temp, name: CPU, color: '#dd5c41', show_state: true}\n"
            "  - {entity: sensor.load, name: LOAD, color: '#4096d7', show_state: true, show_fill: false}\n"
            "  - {entity: sensor.memory, name: RAM, color: '#efc53c', show_state: true, show_fill: false, y_axis: secondary, decimals: 1}\n"));
        QVERIFY2(parsed["error"].toString().isEmpty(),qPrintable(parsed["error"].toString()));
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",560},{"card",parsed["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto find = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY_WITH_TIMEOUT(find("combinedHistory"), 3000);
        QTRY_COMPARE(requests.size(), 1);
        auto *chart = find("combinedHistory");
        const auto message = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(message["bindings"].toArray().size(), 3);
        QVariantList rows;
        const QStringList names{"sensor.temp","sensor.load","sensor.memory"};
        const QStringList values{"66","18.414759952543424","35.12345"};
        for (int i=0; i<3; ++i)
            rows.append(QVariantMap{{"entity_id",names[i]},{"state",values[i]},{"domain","sensor"},
                                   {"available",true},{"unit",i ? "%" : "°C"}});
        const auto send = [&](const QString &type) {
            home.receiveMessage("home","route",{{"type",type},{"id",message["id"].toString()},{"ok",true},{"rows",rows}});
        };
        send("desktop_result");
        const auto end = QDateTime::currentDateTimeUtc();
        const auto start = end.addSecs(-3600);
        for (int n=0; n<3; ++n) {
            QTRY_VERIFY(!requests.isEmpty());
            const auto request = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(request["kind"].toString(), "history");
            QCOMPARE(request["hours"].toInt(), 1);
            QCOMPARE(request["buckets"].toInt(), 30);
            QCOMPARE(request["aggregate_func"].toString(), "avg");
            const auto i = names.indexOf(request["binding"].toObject()["entity_id"].toString());
            QVERIFY(i >= 0);
            QVariantList points;
            for (int j=0; j<=30; ++j)
                points.append(QVariantMap{{"time",start.addSecs(120*j + (i == 1 && j == 15 ? 10 : 0)).toString(Qt::ISODateWithMs)},
                    {"value", i == 0 ? 55 + (j % 5)*6 : i == 1 ? 15 + ((j * 23) % 14) : 35 + j % 3},
                    {"unit",i ? "%" : "°C"},{"break_before",i==1 && j==16}});
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",request["id"].toString()},
                {"ok",true},{"data",QVariantMap{{"start",start.toString(Qt::ISODateWithMs)},
                {"end",end.toString(Qt::ISODateWithMs)},{"points",points}}}});
        }
        auto geometry = [&] { return scene.engine.newQObject(chart).property("geometry"); };
        QTRY_COMPARE(geometry().property("axes").property("length").toInt(), 2);
        const auto lines = geometry().property("lines");
        QCOMPARE(lines.property("length").toInt(), 3);
        QCOMPARE(lines.property(1).property("segments").property("length").toInt(), 2);
        QCOMPARE(lines.property(1).property("axis").property("key").toString(), "secondary");
        QCOMPARE(lines.property(1).property("axis").property("hi").toInt(), 100);
        QCOMPARE(lines.property(1).property("spec").property("color").toString(), "#4096d7");
        QVERIFY(!lines.property(1).property("spec").property("fill").toBool());
        QVERIFY(find("graphState-2") && find("graphLegend-2"));
        QCOMPARE(find("graphState-2")->property("text").toString(), QLocale().toString(35.1, 'f', 1) + " %");
        QVERIFY(find("historyPlot"));
        const auto plot = scene.engine.newQObject(find("historyPlot")->parentItem());
        const auto middle = start.addSecs(1800).toLocalTime();
        const auto hover = plot.property("readingsAt").callWithInstance(plot,
            {static_cast<double>(middle.toMSecsSinceEpoch())}).toString();
        QVERIFY2(hover.contains(middle.toString("hh:mm:ss") + "   CPU"), qPrintable(hover));
        QVERIFY2(hover.contains(middle.addSecs(10).toString("hh:mm:ss") + "   LOAD"), qPrintable(hover));
        // A removed series must leave the first composed frame, even when
        // the chart's other two series stay active and painting is deferred.
        scene.window.resize(560,qCeil(scene.object->property("implicitHeight").toReal()));
        QVERIFY(QTest::qWaitForWindowExposed(&scene.window));
        const auto colourVisible = [&](const QColor &ink) {
            const auto image = scene.window.grabWindow();
            const auto *canvas = find("historyPlot");
            if (!canvas || image.isNull() || !canvas->isVisible()) return false;
            const auto bounds = canvas->mapRectToScene(canvas->boundingRect());
            // Qt's offscreen backing store returns physical pixels with
            // image DPR 1, even for a window at 150% or 200%.
            const auto dpr = scene.window.devicePixelRatio();
            const auto area = QRectF(bounds.topLeft()*dpr, bounds.size()*dpr).toAlignedRect().intersected(image.rect());
            int pixels = 0;
            for (int y=area.top(); y<=area.bottom(); ++y)
                for (int x=area.left(); x<=area.right(); ++x) {
                    const auto pixel = image.pixelColor(x,y);
                    if (qAbs(pixel.red()-ink.red()) < 6 && qAbs(pixel.green()-ink.green()) < 6 &&
                        qAbs(pixel.blue()-ink.blue()) < 6 && ++pixels > 12) return true;
                }
            return false;
        };
        QTRY_VERIFY(colourVisible(QColor("#4096d7")));
        if (const auto folder=qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS"); !folder.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(scene.window.grabWindow().save(folder + "/graph.png"));
        }
        rows[1] = QVariantMap{{"entity_id",names[1]},{"state","unavailable"},{"available",false}};
        send("desktop_states");
        QTRY_COMPARE(geometry().property("lines").property(1).property("segments").property("length").toInt(), 0);
        QCOMPARE(geometry().property("lines").property(0).property("segments").property("length").toInt(), 1);
        QVERIFY(!colourVisible(QColor("#4096d7")));
        QTRY_VERIFY(colourVisible(QColor("#dd5c41")));
        scene.object->setProperty("live", false);
        QTRY_VERIFY(home.houses_["home"].readings.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void graphAttributeReferencesAndStatistics()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        QVariantMap display{{"installationId","home"},{"entityId","sensor.cpu"},{"registryId","registry"}};
        QVariantMap primary{{"attribute","temperature"},{"fixed_value",true},{"unit","°C"},{"y_axis","secondary"}};
        QVariantMap reference{{"static_value",55},{"unit","%"}};
        QVariantMap graph{{"primary",primary},{"period","hour"},{"stat_types",QStringList{"mean","max"}},
                          {"entities",QVariantList{reference}}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",440},{"height",252},
             {"widgetSettings",QVariantMap{{"display",display},{"graph",graph}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto find = [&] { return visualChild(scene.window.contentItem(),"combinedHistory"); };
        QTRY_VERIFY(find());
        QTRY_COMPARE(requests.size(),1);
        const auto req = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(req["bindings"].toArray().size(),1);
        QCOMPARE(home.houses_["home"].readings.value("registry").attributeReferences,1);
        const QVariantMap row{{"registry_id","registry"},{"entity_id","sensor.cpu"},{"domain","sensor"},
            {"state","12"},{"unit","%"},{"attributes",QVariantMap{{"temperature",64}}},{"available",true}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",req["id"].toString()},
            {"ok",true},{"rows",QVariantList{row}}});
        const auto lines = [&] { return scene.engine.newQObject(find()).property("geometry").property("lines"); };
        QTRY_COMPARE(lines().property("length").toInt(),2);
        for (const int i : {0,1}) {
            const auto line = lines().property(i);
            QCOMPARE(line.property("axis").property("key").toString(),i ? "primary" : "secondary");
            QCOMPARE(line.property("segments").property(0).property("length").toInt(),2);
            QCOMPARE(line.property("stats").property("last").toInt(),i ? 55 : 64);
        }
        QVERIFY(requests.isEmpty());
        // Attributes have raw history but no sensor statistics. Explain the
        // setting locally instead of repeatedly asking HA for an invalid query.
        primary.remove("fixed_value");
        graph["primary"] = primary;
        scene.object->setProperty("widgetSettings",QVariantMap{{"display",display},{"graph",graph}});
        QTRY_VERIFY(find() && find()->property("notice").toString().contains("24 hours"));
        QCoreApplication::processEvents();
        QVERIFY(requests.isEmpty());
        const int activeLines = lines().property("length").toInt();
        QVERIFY(activeLines > 0);
        scene.object->setProperty("activeOnBoard",false);
        QTRY_VERIFY(home.houses_["home"].readings.isEmpty());
        QTRY_COMPARE(lines().property("length").toInt(), 0);
        // The same mounted chart must recover its static line before a new HA reply.
        scene.object->setProperty("activeOnBoard",true);
        QTRY_COMPARE(lines().property("length").toInt(), activeLines);
        QCOMPARE(lines().property(activeLines - 1).property("stats").property("last").toInt(), 55);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void desktopGraphPrecisionOnlyChangesLabels()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap settings{{"display",QVariantMap{{"installationId","home"},{"entityId","sensor.cpu"}}}};
        Scene widget(backend,"widgets/homeassistant/EntityWidget.qml",
            {{"definition",QVariantMap{{"kind","HaGraph"},{"body","details/HistoryTile.qml"}}},
             {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},{"width",360},{"height",224},
             {"widgetSettings",settings}});
        QVERIFY2(widget.object,qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto id = requests.first()[2].toJsonObject()["id"].toString();
        const QString raw = "18.414759952543424";
        const QVariantMap row{{"entity_id","sensor.cpu"},{"domain","sensor"},{"state",raw},{"unit","%"},{"available",true}};
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",id},{"ok",true},{"rows",QVariantList{row}}});
        const auto label = [&] { return widget.object->property("valueText").toString(); };
        QTRY_COMPARE(label(), QLocale().toString(18.41,'f',2) + " %");
        auto *loader = visualChild(widget.window.contentItem(),"desktopEntityBody");
        QVERIFY(loader);
        auto *graph = loader->property("item").value<QObject *>();
        QVERIFY(graph);
        const QVariantMap point{{"time","2026-12-10T10:00:00Z"},{"value",raw},{"unit","%"}};
        graph->setProperty("detailData",QVariantMap{{"points",QVariantList{point}}});
        QTRY_COMPARE(graph->property("rangeLabel").toString(),label());
        for (const int digits : {0, 4}) {
            settings["decimals"] = digits;
            widget.object->setProperty("widgetSettings",settings);
            QTRY_COMPARE(label(),QLocale().toString(raw.toDouble(),'f',digits) + " %");
            QTRY_COMPARE(graph->property("rangeLabel").toString(),label());
            QCOMPARE(widget.object->property("value").toString(),raw);
        }
        QVERIFY2(widget.warnings.isEmpty(),qPrintable(widget.warnings.join('\n')));
    }

    void historyKeepsSamplesThroughAnOutageAndClearsOnRevocation()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId", "home"}, {"entityId", "sensor.test"}};
        Scene widget(backend, "widgets/homeassistant/EntityWidget.qml",
                     {{"definition", QVariantMap{{"kind", "HaGraph"}, {"body", "details/HistoryTile.qml"}}},
                      {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 330}, {"height", 224},
                      {"widgetSettings", QVariantMap{{"display", binding}}}});
        QVERIFY2(widget.object, qPrintable(widget.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto id = requests.takeFirst()[2].toJsonObject().value("id");
        QJsonObject row{{"entity_id", "sensor.test"}, {"domain", "sensor"}, {"state", "20"}, {"available", true},
                        {"registry_id", "original"}};
        const auto send = [&](const QString &type) {
            home.receiveMessage("home", "route", QJsonObject{{"type", type}, {"ok", true},
                {"id", id}, {"rows", QJsonArray{row}}}.toVariantMap());
        };
        send("desktop_result");
        QTRY_COMPARE(requests.size(), 1);
        const auto detail = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(detail["kind"].toString(), QString("history"));
        QJsonArray points{QJsonObject{{"time", "2026-12-10T10:00:00Z"}, {"value", 20}}};
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"ok", true},
            {"id", detail["id"]}, {"data", QJsonObject{{"points", points}}}}.toVariantMap());
        auto *loader = visualChild(widget.window.contentItem(), "desktopEntityBody");
        QVERIFY(loader);
        auto *graph = loader->property("item").value<QObject *>();
        QVERIFY(graph);
        const auto segments = [&] {
            return graph->property("history").value<QJSValue>().property("segments").property("length").toInt();
        };
        QTRY_COMPARE(segments(), 1);
        row["state"] = "unavailable";
        row["available"] = false;
        send("desktop_states");
        QTRY_VERIFY(!widget.object->property("hasReading").toBool());
        QCOMPARE(segments(), 1);
        row["available"] = true;
        row["state"] = "88";
        row["registry_id"] = "replacement";
        send("desktop_states");
        QCOMPARE(segments(), 0);
        QTRY_COMPARE(requests.size(), 1);
        const auto fresh = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(fresh["kind"].toString(), QString("history"));
        QVERIFY(fresh["id"] != detail["id"]);
        home.receiveMessage("home", "route", QJsonObject{{"type", "desktop_result"}, {"ok", true},
            {"id", fresh["id"]}, {"data", QJsonObject{{"points", points}}}}.toVariantMap());
        QTRY_COMPARE(segments(), 1);
        row.remove("domain");
        row["available"] = false;
        row["state"] = "unavailable";
        send("desktop_states");
        QTRY_COMPARE(segments(), 0);
    }

    void automaticAirConditionerKeepsPermissionsSeparateAcrossHomes()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "first"}, {"enabled", true}},
                               QVariantMap{{"id", "second"}, {"enabled", true}}});
        home.setRoute("first", "first-route");
        home.setRoute("second", "second-route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString entityId = "climate.air_con";
        const auto settings = [&](const QString &site) { return QVariantMap{{"display",
            QVariantMap{{"installationId", site}, {"entityId", entityId}, {"registryId", "ac"}}}}; };
        const auto properties = [&](const QString &site) { return QVariantMap{
            {"widgetSettings", settings(site)}, {"definition", QVariantMap{{"kind", "HaEntity"}, {"control", true}}},
            {"board", QVariantMap{{"editing", false}}}, {"activeOnBoard", true}, {"width", 336}, {"height", 224}}; };
        Scene first(backend, "widgets/homeassistant/EntityWidget.qml", properties("first"));
        Scene second(backend, "widgets/homeassistant/EntityWidget.qml", properties("second"));
        QVERIFY(first.object && second.object);
        QTRY_COMPARE(requests.size(), 2);
        const QJsonArray modes{"off", "auto", "cool", "dry", "heat", "fan_only"};
        const QJsonArray fans{"auto", "quiet", "low", "medium", "high"};
        const QJsonObject mode{{"id", "climate.set_hvac_mode"}, {"label", "HVAC mode"},
                               {"fields", QJsonArray{QJsonObject{{"name", "hvac_mode"}, {"type", "select"}, {"required", true}, {"options", modes}}}}};
        const QJsonObject fan{{"id", "climate.set_fan_mode"}, {"label", "Fan mode"},
                               {"fields", QJsonArray{QJsonObject{{"name", "fan_mode"}, {"type", "select"}, {"required", true}, {"options", fans}}}}};
        const QJsonObject temperature{{"id", "climate.set_temperature"}, {"label", "Target temperature"}, {"fields",
            QJsonArray{QJsonObject{{"name", "temperature"}, {"type", "number"}, {"required", true}, {"min", 10}, {"max", 31}, {"step", 0.5}}}}};
        const QJsonArray controls{mode, fan, temperature};
        for (const auto &args : std::as_const(requests)) {
            const auto site = args[0].toString();
            const bool writable = site == "second";
            QJsonObject row{{"entity_id", entityId}, {"registry_id", "ac"}, {"domain", "climate"},
                {"state", writable ? "cool" : "heat"}, {"available", true}, {"capabilities", controls},
                {"actions", writable ? controls : QJsonArray{}},
                {"attributes", QJsonObject{{"supported_features", 953}, {"hvac_modes", modes}, {"fan_modes", fans},
                {"min_temp", 10}, {"max_temp", 31}, {"target_temp_step", 0.5}, {"temperature", 23.5}, {"fan_mode", "quiet"}}}};
            home.receiveMessage(site, args[1].toString(), QJsonObject{{"type", "desktop_result"}, {"ok", true},
                                {"id", args[2].toJsonObject().value("id")}, {"rows", QJsonArray{row}}}.toVariantMap());
        }
        requests.clear();
        auto control = [](Scene &s, const QString &name) { return visualChild(s.window.contentItem(), name); };
        QTRY_VERIFY(control(first, "desktopSlider-climate.set_temperature") && control(second, "desktopSlider-climate.set_temperature"));
        QVERIFY(!control(first, "desktopSlider-climate.set_temperature")->isEnabled());
        auto *slider = control(second, "desktopSlider-climate.set_temperature");
        QVERIFY(slider->isEnabled());
        QCOMPARE(slider->property("from").toDouble(), 10.0);
        QCOMPARE(slider->property("to").toDouble(), 31.0);
        QCOMPARE(slider->property("stepSize").toDouble(), 0.5);
        auto *selector = control(second, "desktopSelect-climate.set_hvac_mode");
        QVERIFY(selector && selector->isEnabled());
        QCOMPARE(selector->property("currentText").toString(), "cool");
        QCOMPARE(control(first, "desktopSelect-climate.set_hvac_mode")->property("currentText").toString(), "heat");
        QVERIFY(requests.isEmpty());
        QCOMPARE(first.object->property("actionStatus").toString(), QStringLiteral("View only"));
        QVERIFY(second.object->property("actionStatus").toString().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(selector, "activated", Q_ARG(int, 3)));
        QTRY_COMPARE(requests.size(), 1);
        const auto sent = requests.takeFirst();
        QCOMPARE(sent[0].toString(), "second");
        QCOMPARE(sent[1].toString(), "second-route");
        const auto command = sent[2].toJsonObject();
        QCOMPARE(command.value("action").toString(), "climate.set_hvac_mode");
        QCOMPARE(command.value("data").toObject(), (QJsonObject{{"hvac_mode", "dry"}}));
        const auto reply = QJsonObject{{"type", "desktop_result"}, {"id", command.value("id")}, {"ok", true}}.toVariantMap();
        home.receiveMessage("first", "first-route", reply);
        QVERIFY(!second.object->property("pending").toString().isEmpty());
        home.receiveMessage("second", "second-route", reply);
        QVERIFY(second.object->property("pending").toString().isEmpty());
        second.object->setProperty("widgetSettings", settings("first"));
        QTRY_VERIFY(control(second, "desktopSelect-climate.set_hvac_mode") &&
                    !control(second, "desktopSelect-climate.set_hvac_mode")->isEnabled());
        QVERIFY(!second.object->property("canAct").toBool());
        QCOMPARE(second.object->property("actionStatus").toString(), QStringLiteral("View only"));
        QVERIFY2(first.warnings.isEmpty(), qPrintable(first.warnings.join('\n')));
        QVERIFY2(second.warnings.isEmpty(), qPrintable(second.warnings.join('\n')));
    }

    void homeAssistantSubscriptionCapacityCountsDistinctEntities()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}},
                               QVariantMap{{"id", "away"}, {"enabled", true}}});
        QStringList handles;
        for (int i = 0; i < 128; ++i) {
            const auto attempt = home.watch("home", {{"entity_id", QString("light.lamp_%1").arg(i)}});
            const auto handle = attempt.value("handle").toString();
            QVERIFY(!handle.isEmpty());
            handles.append(handle);
        }
        const QVariantMap first{{"entity_id", "light.lamp_0"}};
        const QString duplicate = home.watch("home", first).value("handle").toString();
        QVERIFY(!duplicate.isEmpty());
        QVERIFY(!home.watch("away", {{"entity_id", "light.extra"}}).value("handle").toString().isEmpty());
        QVERIFY(home.watch("missing", first).isEmpty());
        QVERIFY(home.watch("home", {}).isEmpty());

        Scene feed(backend, "widgets/homeassistant/EntitySubscription.qml",
                   {{"bridge", QVariant::fromValue(&home)}, {"watching", true}});
        QVERIFY2(feed.object, qPrintable(feed.errors));
        const auto select = [&](const QString &id) {
            feed.object->setProperty("binding", QVariantMap{{"installationId", "home"}, {"entityId", id}});
        };
        select(QString(300, QChar('x')));
        QVERIFY(feed.object->property("handle").toString().isEmpty());
        QVERIFY(!feed.object->property("limitReached").toBool());
        select("light.extra");
        QVERIFY(feed.object->property("limitReached").toBool());
        home.unwatch(handles.first());
        feed.call("restart");
        QVERIFY(feed.object->property("limitReached").toBool());
        home.unwatch(duplicate);
        QTRY_VERIFY(!feed.object->property("handle").toString().isEmpty());
        QVERIFY(!feed.object->property("limitReached").toBool());
        QVERIFY2(feed.warnings.isEmpty(), qPrintable(feed.warnings.join('\n')));
    }

    void templateSubscriptionResumesWhenByteCapacityOpens()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id", "home"}, {"enabled", true}}});
        home.setRoute("home", "route");
        home.receiveMessage("home", "route", {{"type", "desktop_ready"}, {"widget_templates", true}});
        QStringList handles;
        QString waiting;
        for (int i = 0; i < 128; ++i) {
            const auto source = QString("{{ '%1-%2' }}").arg(i).arg(QString(980, 'a'));
            const auto attempt = home.watch("home", {{"template", source}});
            if (attempt.value("atCapacity").toBool()) {
                waiting = source;
                break;
            }
            QVERIFY(!attempt.value("handle").toString().isEmpty());
            handles.append(attempt["handle"].toString());
        }
        QVERIFY(!waiting.isEmpty() && !handles.isEmpty() && handles.size() < 128);
        Scene feed(backend, "widgets/homeassistant/EntitySubscription.qml",
            {{"bridge", QVariant::fromValue(&home)}, {"watching", true},
             {"binding", QVariantMap{{"installationId", "home"}, {"template", waiting}}}});
        QVERIFY2(feed.object, qPrintable(feed.errors));
        QVERIFY(feed.object->property("limitReached").toBool());
        home.unwatch(handles.last());
        QTRY_VERIFY(!feed.object->property("handle").toString().isEmpty());
        QVERIFY(!feed.object->property("limitReached").toBool());
        QVERIFY2(feed.warnings.isEmpty(), qPrintable(feed.warnings.join('\n')));
    }

    void activeScriptReviewTracksFieldsPerHome()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","a"},{"enabled",true}},
                               QVariantMap{{"id","b"},{"enabled",true}}});
        home.setRoute("a", "route-a");
        home.setRoute("b", "route-b");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        auto properties = [](const QString &site) {
            const QVariantMap binding{{"installationId",site},{"entityId","script.example"},
                                      {"service","script.example"},{"variant","morning,shared"},
                                      {"data",QVariantMap{{"shared","old default"}}}};
            const QVariantMap definition{{"kind","HaButton"},{"control",true},{"body","controls/ButtonTile.qml"}};
            return QVariantMap{{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                               {"widgetSettings",QVariantMap{{"action",binding}}}};
        };
        Scene a(backend, "widgets/homeassistant/EntityWidget.qml", properties("a"));
        Scene b(backend, "widgets/homeassistant/EntityWidget.qml", properties("b"));
        QVERIFY2(a.object && b.object, qPrintable(a.errors + b.errors));
        QTRY_COMPARE(requests.size(), 2);
        QHash<QString, QString> subscriptions;
        for (const auto &request : requests)
            subscriptions.insert(request[0].toString(), request[2].toJsonObject()["id"].toString());
        requests.clear();
        auto publish = [&](const QString &site, const QString &field, bool initial = false,
                           const QString &registry = "original") {
            QJsonArray fields;
            if (!field.isEmpty()) {
                fields.append(QJsonObject{{"name",field},{"type","text"},{"required",true}});
                fields.append(QJsonObject{{"name","shared"},{"type","text"},{"required",false}});
            }
            const QJsonObject run{{"id","script.example"},{"fields",fields}};
            const QJsonObject row{{"entity_id","script.example"},{"domain","script"},{"state","off"},
                                  {"registry_id",registry},{"available",true},{"actions",QJsonArray{run}}};
            home.receiveMessage(site, "route-" + site,
                QJsonObject{{"type",initial ? "desktop_result" : "desktop_states"},{"id",subscriptions[site]},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        auto start = [](Scene &scene) {
            const auto tile = scene.engine.newQObject(scene.object.get());
            scene.call("run", {tile.property("descriptor"),scene.engine.newObject()});
        };
        auto draft = [](Scene &scene, const QString &key, const QString &value) {
            auto review = scene.engine.newQObject(visualChild(scene.window.contentItem(), "desktopActionReviewFields"));
            review.property("changed").callWithInstance(review, {key,value});
        };
        auto staged = [](Scene &scene) {
            return scene.engine.newQObject(scene.object.get()).property("staged").toVariant().toMap();
        };
        publish("a","morning",true);
        publish("b","morning",true);
        for (auto *scene : {&a,&b}) {
            QTRY_VERIFY(scene->object->property("canAct").toBool());
            start(*scene);
            QVERIFY(scene->object->property("reviewing").toBool());
            QCOMPARE(staged(*scene)["shared"].toString(), "old default");
            draft(*scene,"morning","coffee");
            QCOMPARE(staged(*scene)["morning"].toString(), "coffee");
        }
        publish("a","morning");
        QVERIFY(a.object->property("reviewing").toBool());
        publish("a","evening");
        QTRY_VERIFY(!a.object->property("reviewing").toBool());
        QVERIFY(staged(a).isEmpty());
        QVERIFY(b.object->property("reviewing").toBool());
        QCOMPARE(staged(b)["morning"].toString(), "coffee");
        start(a);
        QVERIFY(a.object->property("reviewing").toBool());
        QVERIFY(staged(a).isEmpty());
        draft(a,"evening","tea");
        a.call("submit");
        QCOMPARE(requests.size(), 1);
        const auto action = requests.takeFirst();
        QCOMPARE(action[0].toString(), "a");
        const auto sent = action[2].toJsonObject();
        QCOMPARE(sent["data"].toObject(), QJsonObject({{"evening","tea"}}));
        home.receiveMessage("a","route-a",QJsonObject{{"type","desktop_result"},{"id",sent["id"]},
                            {"ok",true}}.toVariantMap());
        publish("a","");
        start(a);
        QVERIFY(a.object->property("reviewing").toBool());
        QVERIFY(requests.isEmpty());
        a.call("submit");
        QCOMPARE(requests.size(), 1);
        QVERIFY(requests.first()[2].toJsonObject()["data"].toObject().isEmpty());
        QCOMPARE(staged(b)["morning"].toString(), "coffee");
        requests.clear();
        publish("b", "morning", false, "replacement");
        b.call("submit");
        QVERIFY(requests.isEmpty());
        QVERIFY(!b.object->property("reviewing").toBool());
        QVERIFY(staged(b).isEmpty());
        // A control being retired cannot submit or start a new review.
        start(b);
        QVERIFY(!b.object->property("reviewing").toBool());
        QVERIFY(requests.isEmpty());
        auto *body = visualChild(b.window.contentItem(), "desktopEntityBody");
        QVERIFY(body);
        QTRY_VERIFY(body->property("item").value<QObject *>());
        start(b);
        QVERIFY(b.object->property("reviewing").toBool());
        QVERIFY(!staged(b).contains("morning"));
        QVERIFY2(a.warnings.isEmpty(), qPrintable(a.warnings.join('\n')));
        QVERIFY2(b.warnings.isEmpty(), qPrintable(b.warnings.join('\n')));
    }

    void savedButtonRechecksEntityFields_data()
    {
        QTest::addColumn<QString>("domain");
        QTest::addColumn<QJsonObject>("initial");
        QTest::addColumn<QJsonObject>("revised");
        QTest::addColumn<QJsonValue>("saved");
        QTest::addColumn<QJsonValue>("corrected");
        QTest::newRow("removed-option") << QString("input_select")
            << QJsonObject{{"options",QJsonArray{"dawn","night"}}} << QJsonObject{{"options",QJsonArray{"day","night"}}}
            << QJsonValue("dawn") << QJsonValue("day");
        QTest::newRow("smaller-range") << QString("input_number")
            << QJsonObject{{"max",10}} << QJsonObject{{"max",5}} << QJsonValue(7) << QJsonValue(0);
        QTest::newRow("shorter-text") << QString("input_text")
            << QJsonObject{{"max_length",50}} << QJsonObject{{"max_length",3}} << QJsonValue("dawn") << QJsonValue("day");
    }

    void savedButtonRechecksEntityFields()
    {
        QFETCH(QString, domain);
        QFETCH(QJsonObject, initial);
        QFETCH(QJsonObject, revised);
        QFETCH(QJsonValue, saved);
        QFETCH(QJsonValue, corrected);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const auto entity = domain + ".helper";
        const bool select = domain == "input_select";
        const auto service = domain + (select ? ".select_option" : ".set_value");
        const QString key = select ? "option" : "value";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity},{"service",service},{"variant",key},
                                  {"data",QVariantMap{{key,saved.toVariant()}}}};
        const QVariantMap definition{{"kind","HaButton"},{"control",true},{"filter","button"},{"body","controls/ButtonTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto tile = scene.engine.newQObject(scene.object.get());
        auto publish = [&](QJsonObject spec, bool first) {
            spec["type"] = domain.section('_', 1);
            spec["name"] = key;
            spec["required"] = true;
            const QJsonObject action{{"id",service},{"fields",QJsonArray{spec}}};
            const QJsonObject row{{"entity_id",entity},{"domain",domain},{"state","1"},{"available",true},
                                  {"actions",QJsonArray{action}}};
            home.receiveMessage("home","route",QJsonObject{{"type",first ? "desktop_result" : "desktop_states"},
                {"id",subscription},{"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        auto run = [&] { scene.call("run", {tile.property("descriptor"),scene.engine.newObject()}); };
        publish(initial,true);
        QTRY_VERIFY(tile.property("canAct").toBool());
        run();
        QCOMPARE(requests.size(), 1);
        const auto sent = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(sent["data"].toObject(), QJsonObject({{key,saved}}));
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",sent["id"]},{"ok",true}}.toVariantMap());
        publish(revised,false);
        run();
        QVERIFY(tile.property("reviewing").toBool());
        QVERIFY(tile.property("staged").property(key).isUndefined());
        QVERIFY(requests.isEmpty());
        auto *form = visualChild(scene.window.contentItem(), "desktopActionReviewFields");
        QVERIFY(form && form->isVisible());
        auto review = scene.engine.newQObject(form);
        auto edit = [&](const QJsonValue &value) {
            review.property("changed").callWithInstance(review, {key,scene.engine.toScriptValue(value.toVariant())});
        };
        edit(saved);
        QVERIFY(!tile.property("valid").toBool());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        edit(corrected);
        QVERIFY(tile.property("valid").toBool());
        publish(initial,false);
        QVERIFY(!tile.property("reviewing").toBool());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        publish(revised,false);
        run();
        edit(corrected);
        scene.call("submit");
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject(), QJsonObject({{key,corrected}}));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void numericActionOnlyTracksReportedValues_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("domain");
        QTest::newRow("script-slider") << QString("HaSlider") << QString("script");
        QTest::newRow("script-number") << QString("HaNumber") << QString("script");
        QTest::newRow("stateful-number") << QString("HaSlider") << QString("input_number");
    }

    void numericActionOnlyTracksReportedValues()
    {
        QFETCH(QString, kind);
        QFETCH(QString, domain);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const bool script = domain == "script";
        const auto entity = domain + ".example";
        const auto service = script ? entity : domain + ".set_value";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity},{"service",service},{"field","value"}};
        const QVariantMap definition{{"kind",kind},{"control",true},{"filter","slider"},{"body","controls/SliderTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const QJsonObject field{{"name","value"},{"type","number"},{"required",true},{"min",0},{"max",10}};
        const QJsonObject descriptor{{"id",service},{"fields",QJsonArray{field}}};
        const QJsonObject row{{"entity_id",entity},{"domain",domain},{"state",script ? "off" : "2"},
                              {"available",true},{"actions",QJsonArray{descriptor}}};
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        const auto tile = scene.engine.newQObject(scene.object.get());
        QTRY_VERIFY(tile.property("canAct").toBool());
        const auto action = tile.property("descriptor");
        scene.call("run", {action,scene.engine.toScriptValue(QVariantMap{{"value",7}})});
        QCOMPARE(requests.size(), 1);
        const auto sent = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(sent["data"].toObject(), QJsonObject({{"value",7}}));
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",sent["id"]},
                            {"ok",true},{"message","Accepted"}}.toVariantMap());
        // An untracked dispatch cannot time out later. Stateful sliders keep
        // their pending value until the updated reading arrives.
        QCOMPARE(scene.call("previewValue", {action,"value",2}).toInt(), script ? 2 : 7);
        QCOMPARE(tile.property("feedback").toString().isEmpty(), !script);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void optionalActionEditorsRejectInvalidDrafts()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId","home"},{"entityId","script.scene"}};
        const QVariantMap definition{{"kind","HaEntity"},{"control",true}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"display",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const QJsonArray fields{
            QJsonObject{{"name","level"},{"type","number"},{"required",false},{"min",0},{"max",5}},
            QJsonObject{{"name","constructor"},{"type","text"},{"required",false}},
            QJsonObject{{"name","toString"},{"type","text"},{"required",false}},
            QJsonObject{{"name","__proto__"},{"type","text"},{"required",false}},
            QJsonObject{{"name","colour"},{"type","color"},{"required",false}}};
        const QJsonObject action{{"id","script.scene"},{"fields",fields}};
        const QJsonObject row{{"entity_id","script.scene"},{"domain","script"},{"state","off"},
                              {"available",true},{"actions",QJsonArray{action}}};
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        QTRY_VERIFY(scene.object->property("canAct").toBool());
        QVERIFY(scene.call("runEntityAction",{scene.engine.toScriptValue(action.toVariantMap()),
                                             scene.engine.newObject(),true}).toBool());
        auto *level = visualChild(scene.window.contentItem(),"desktopActionInput-level");
        auto *colour = visualChild(scene.window.contentItem(),"desktopActionInput-colour");
        QVERIFY(level && colour);
        level->forceActiveFocus();
        QTest::keyClick(&scene.window, Qt::Key_8);
        QVERIFY(!scene.object->property("valid").toBool());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        QTest::keyClick(&scene.window, Qt::Key_Backspace);
        QVERIFY(scene.object->property("valid").toBool());
        QTest::keyClick(&scene.window, Qt::Key_0);
        colour->forceActiveFocus();
        colour->setProperty("text","#ff");
        QVERIFY(QMetaObject::invokeMethod(colour,"textEdited"));
        QVERIFY(!scene.object->property("valid").toBool());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        colour->setProperty("text","#00ff33");
        QVERIFY(QMetaObject::invokeMethod(colour,"textEdited"));
        scene.call("submit");
        QCOMPARE(requests.size(),1);
        const QJsonObject expected{{"level",0},{"colour",QJsonArray{0,255,51}}};
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject(),expected);
        const auto sent = requests.takeFirst()[2].toJsonObject();
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",sent["id"].toString()},{"ok",true}});
        QVERIFY(scene.call("runEntityAction",{scene.engine.toScriptValue(action.toVariantMap()),
                                             scene.engine.newObject(),true}).toBool());
        auto *review = visualChild(scene.window.contentItem(),"desktopActionReviewFields");
        QVERIFY(review);
        auto api = scene.engine.newQObject(review);
        QJsonObject supplied;
        for (const QString name : {QString("constructor"),QString("toString"),QString("__proto__")}) {
            api.property("changed").callWithInstance(api,{name,"provided"});
            supplied.insert(name,"provided");
        }
        scene.call("submit");
        QCOMPARE(requests.size(),1);
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject(),supplied);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));

        Scene defaults(backend,"widgets/homeassistant/ActionFields.qml",
                       {{"fields",fields.toVariantList()},{"values",QVariantMap{{"level",3}}}});
        QVERIFY2(defaults.object,qPrintable(defaults.errors));
        QSignalSpy changed(defaults.object.get(),SIGNAL(changed(QString,QVariant)));
        QVERIFY(changed.isValid());
        auto *input = visualChild(defaults.window.contentItem(),"desktopActionInput-level");
        QVERIFY(input);
        input->forceActiveFocus();
        input->setProperty("text","8");
        QVERIFY(QMetaObject::invokeMethod(input,"textEdited"));
        QVERIFY(QMetaObject::invokeMethod(input,"editingFinished"));
        QVERIFY(changed.isEmpty());
        input->setProperty("text","0");
        QVERIFY(QMetaObject::invokeMethod(input,"textEdited"));
        QVERIFY(QMetaObject::invokeMethod(input,"editingFinished"));
        QCOMPARE(changed.size(),1);
        QCOMPARE(changed.first()[1].toInt(),0);
        QVERIFY2(defaults.warnings.isEmpty(),qPrintable(defaults.warnings.join('\n')));
    }

    void namedScriptInputsPreservePropertyNames_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("name");
        QTest::newRow("constructor-text") << QString("HaText") << QString("constructor");
        QTest::newRow("toString-text") << QString("HaText") << QString("toString");
        QTest::newRow("proto-text") << QString("HaText") << QString("__proto__");
        QTest::newRow("proto-selector") << QString("HaSelect") << QString("__proto__");
        QTest::newRow("proto-slider") << QString("HaSlider") << QString("__proto__");
        QTest::newRow("ordinary-selector") << QString("HaSelect") << QString("mode");
    }

    void namedScriptInputsPreservePropertyNames()
    {
        QFETCH(QString, kind);
        QFETCH(QString, name);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const bool select = kind == "HaSelect", slider = kind == "HaSlider";
        const QString service = "script.scene";
        const QVariantMap binding{{"installationId","home"},{"entityId",service},{"service",service},
                                  {"variant",name},{"field",name}};
        const QVariantMap definition{{"kind",kind},{"control",true},
            {"filter",select ? "selector" : slider ? "slider" : "text"},
            {"body",select ? "controls/SelectTile.qml" : slider ? "controls/SliderTile.qml" : "controls/InputTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        QJsonObject field{{"name",name},{"type",select ? "select" : slider ? "number" : "text"},{"required",false}};
        if (select) field["options"] = QJsonArray{"other","provided"};
        const QJsonObject action{{"id",service},{"fields",QJsonArray{field}}};
        const QJsonObject row{{"entity_id",service},{"domain","script"},{"state","off"},
                              {"available",true},{"actions",QJsonArray{action}}};
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",subscription},
            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        QTRY_VERIFY(scene.object->property("canAct").toBool());
        auto child = [&](const QString &id) { return visualChild(scene.window.contentItem(), id); };
        if (select) {
            auto *choice = child("desktopEntityChoice");
            QVERIFY(choice && choice->isEnabled());
            QCOMPARE(choice->property("currentIndex").toInt(), -1);
            QVERIFY(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1)));
        } else if (slider) {
            auto *level = child("desktopEntitySlider");
            QVERIFY(level && level->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(level, "committed", Q_ARG(double, 7.0)));
        } else {
            auto *input = child("desktopActionInput-" + name);
            auto *apply = child("desktopNamedInputApply");
            QVERIFY(input && apply);
            QCOMPARE(input->property("text").toString(), QString());
            QVERIFY(!apply->isEnabled());
            input->forceActiveFocus();
            input->setProperty("text", "provided");
            QVERIFY(QMetaObject::invokeMethod(input, "textEdited"));
            QVERIFY(apply->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        }
        QCOMPARE(requests.size(), 1);
        const QJsonObject expected{{name, slider ? QJsonValue(7) : QJsonValue("provided")}};
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject(), expected);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void conflictingActionInputsOpenReview_data()
    {
        QTest::addColumn<bool>("light");
        QTest::addColumn<QVariantMap>("saved");
        QTest::addColumn<QVariantMap>("live");
        const QVariantList red{255,0,0};
        QTest::newRow("saved-light") << true << QVariantMap{{"rgb_color",red},{"color_temp_kelvin",3000}} << QVariantMap{};
        QTest::newRow("light-template") << true << QVariantMap{{"rgb_color","{{ '[255, 0, 0]' }}"}}
                                        << QVariantMap{{"color_temp_kelvin",3000}};
        QTest::newRow("saved-range") << false << QVariantMap{{"target_temp_low",25},{"target_temp_high",20}} << QVariantMap{};
        QTest::newRow("live-range") << false << QVariantMap{{"target_temp_high",20}} << QVariantMap{{"target_temp_low",25}};
        QTest::newRow("missing-bound") << false << QVariantMap{{"target_temp_high",20}} << QVariantMap{};
    }

    void conflictingActionInputsOpenReview()
    {
        QFETCH(bool, light);
        QFETCH(QVariantMap, saved);
        QFETCH(QVariantMap, live);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr,dir.path(),&home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        home.receiveMessage("home","route",{{"type","desktop_ready"},{"widget_templates",true}});
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QString domain = light ? "light" : "climate";
        const QString service = light ? "light.turn_on" : "climate.set_temperature_range";
        const QString first = light ? "rgb_color" : "target_temp_low";
        const QString second = light ? "color_temp_kelvin" : "target_temp_high";
        const QVariantMap binding{{"installationId","home"},{"entityId",domain + ".desk"},{"service",service},
                                  {"variant",first + "," + second},{"data",saved}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
                    {{"definition",QVariantMap{{"kind","HaButton"},{"control",true},{"body","controls/ButtonTile.qml"}}},
                     {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const QJsonArray fields{QJsonObject{{"name",first},{"type",light ? "color" : "number"},{"required",!light}},
                                QJsonObject{{"name",second},{"type","number"},{"required",!light}}};
        const QJsonObject action{{"id",service},{"fields",fields}};
        const QJsonObject row{{"entity_id",domain + ".desk"},{"domain",domain},{"state","on"},
                              {"available",true},{"actions",QJsonArray{action}}};
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        const auto tile = scene.engine.newQObject(scene.object.get());
        QTRY_VERIFY(tile.property("canAct").toBool());
        scene.call("run",{tile.property("descriptor"),scene.engine.toScriptValue(live)});
        QVERIFY(tile.property("reviewing").toBool());
        QVERIFY(!tile.property("valid").toBool());
        QVERIFY(visualChild(scene.window.contentItem(),"desktopActionInput-" + first));
        QVERIFY(visualChild(scene.window.contentItem(),"desktopActionInput-" + second));
        auto *review = visualChild(scene.window.contentItem(),"desktopActionReviewFields");
        QVERIFY(review);
        auto api = scene.engine.newQObject(review);
        if (!light)
            api.property("changed").callWithInstance(api,{first,25});
        QVERIFY(!tile.property("inputConflict").toString().isEmpty());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        // Omitting one optional colour mode and equal temperature bounds are both valid.
        api.property("changed").callWithInstance(api,{first,light ? QJSValue(QJSValue::UndefinedValue) : QJSValue(20)});
        QVERIFY(tile.property("valid").toBool());
        scene.call("submit");
        QCOMPARE(requests.size(),1);
        const auto sent = requests.first()[2].toJsonObject();
        QVERIFY(!sent.contains("templates"));
        const auto expected = light ? QJsonObject{{second,3000}} : QJsonObject{{first,20},{second,20}};
        QCOMPARE(sent["data"].toObject(),expected);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void actionRangeTemplatePreviewChecksBothBounds()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr,dir.path(),&home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        home.receiveMessage("home","route",{{"type","desktop_ready"},{"widget_templates",true}});
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const QString low = "{{ states('sensor.low') }}", high = "{{ states('sensor.high') }}";
        const QVariantList fields{QVariantMap{{"name","target_temp_low"},{"type","number"}},
                                  QVariantMap{{"name","target_temp_high"},{"type","number"}}};
        Scene scene(backend,"widgets/homeassistant/ActionFields.qml",
                    {{"templateBridge",QVariant::fromValue(&home)},{"templateHome","home"},
                     {"service","climate.set_temperature_range"},{"fields",fields},
                     {"values",QVariantMap{{"target_temp_low",low},{"target_temp_high",high}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        auto result = [&](const QString &source, const QString &value) {
            return QVariantMap{{"template_id",home.bindingKey({{"template",source}})},{"state",value},{"available",true}};
        };
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",subscription},{"ok",true},
                            {"rows",QVariantList{result(low,"25"),result(high,"20")}}});
        QTRY_VERIFY(!scene.object->property("previewConflict").toString().isEmpty());
        home.receiveMessage("home","route",{{"type","desktop_states"},{"id",subscription},
                            {"rows",QVariantList{result(low,"20")}}});
        QTRY_VERIFY(scene.object->property("previewConflict").toString().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void automaticInputUsesActionContract_data()
    {
        QTest::addColumn<QString>("domain");
        QTest::addColumn<QString>("invalid");
        QTest::addColumn<QString>("valid");
        QTest::newRow("date") << QString("date") << QString("2025-02-29") << QString("2026-W53-1");
        QTest::newRow("time") << QString("time") << QString("29:00") << QString("16:20:00+01:00");
        QTest::newRow("time-offset-seconds") << QString("time") << QString("12:34:00+05:3015") << QString("12:34:00+05:30:15");
        QTest::newRow("datetime-lowercase-t") << QString("datetime") << QString("2025-02-29t12:30:00Z")
                                              << QString("2025-12-12t12:30:00Z");
        QTest::newRow("unicode") << QString("input_text") << QString("abc") << QStringLiteral("\U0001F600a");
    }

    void automaticInputUsesActionContract()
    {
        QFETCH(QString,domain);
        QFETCH(QString,invalid);
        QFETCH(QString,valid);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr,dir.path(),&home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto entity = domain + ".example", service = domain + ".set_value";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity}};
        Scene scene(backend,"widgets/homeassistant/EntityWidget.qml",
                    {{"definition",QVariantMap{{"kind","HaEntity"},{"control",true}}},
                     {"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"display",binding}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        QJsonObject field{{"name","value"},{"type",domain},{"required",true}};
        if (domain == "input_text") {
            field["type"] = "text";
            field["max_length"] = 2;
        }
        const QJsonObject descriptor{{"id",service},{"fields",QJsonArray{field}}};
        const QJsonObject row{{"entity_id",entity},{"domain",domain},{"state","unknown"},
                              {"available",true},{"actions",QJsonArray{descriptor}}};
        home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        QQuickItem *input = nullptr;
        QTRY_VERIFY((input = visualChild(scene.window.contentItem(),"desktopActionInput-value")));
        auto *apply = visualChild(scene.window.contentItem(),"desktopApply-" + service);
        QVERIFY(apply);
        input->forceActiveFocus();
        input->setProperty("text",invalid);
        QVERIFY(QMetaObject::invokeMethod(input,"textEdited"));
        QVERIFY(!apply->isEnabled());
        input->setProperty("text",valid);
        QCOMPARE(input->property("text").toString(),valid);
        QVERIFY(QMetaObject::invokeMethod(input,"textEdited"));
        QVERIFY(apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        QCOMPARE(requests.size(),1);
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject()["value"].toString(),valid);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void actionTemplatePreviewUsesFieldContract()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQml
            import "widgets/homeassistant/Bindings.js" as Bindings
            QtObject {
                function valid(type, text) { return Bindings.validActionResult({type: type}, text); }
            })", QUrl(WHAT_DESKTOP_QML_URL "TemplateProbe.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        const auto probe = engine.newQObject(object.get());
        auto valid = [&](const QString &type, const QString &value) {
            return probe.property("valid").callWithInstance(probe, {type,value}).toBool();
        };
        QVERIFY(valid("date","2024-02-29"));
        QVERIFY(!valid("date","2025-02-29"));
        QVERIFY(valid("time","23:59:59"));
        QVERIFY(valid("time","12:34:00+05:30:15.5"));
        QVERIFY(valid("time","12:34:00-053015"));
        QVERIFY(!valid("time","12:34:00+05:3015"));
        QVERIFY(!valid("time","12:34:00-24:00:00"));
        QVERIFY(!valid("time","99:99"));
        QVERIFY(valid("datetime","2026-12-11T16:20:00+01:00"));
        QVERIFY(valid("datetime","2025-12-12t12:30:00Z"));
        QVERIFY(valid("datetime","2025-12-12T12:30:00+00:00:00"));
        QVERIFY(!valid("datetime","2025-12-12t29:00:00Z"));
        QVERIFY(!valid("datetime","2026-12-11 29:00"));
        QVERIFY(valid("number","1.6e1"));
        QVERIFY(!valid("number","0x10"));
        QVERIFY(valid("color","[255, 0, 0]"));
        QVERIFY(!valid("color","[255.0, 0, 0]"));
        QVERIFY(!valid("color","[1e2, 0, 0]"));
        QVERIFY(!valid("color","[256, 0, 0]"));
    }

    void namedScriptRechecksSavedValuesAndLiveDrafts()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        home.receiveMessage("home", "route", {{"type","desktop_ready"},{"widget_templates",true}});
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString source = "{{ states('sensor.scene') }}";
        const QVariantMap data{{"mode","dawn"},{"level",8},{"active",false},{"other",source}};
        const QVariantMap binding{{"installationId","home"},{"entityId","script.scene"},{"service","script.scene"},
                                  {"variant","mode,level,active,other"},{"data",data}};
        const QVariantMap definition{{"kind","HaButton"},{"control",true},{"body","controls/ButtonTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto tile = scene.engine.newQObject(scene.object.get());
        auto publish = [&](const QString &choice, int maximum, bool granted = true, bool initial = false) {
            const QJsonArray fields{
                QJsonObject{{"name","mode"},{"type","select"},{"required",true},{"options",QJsonArray{choice,"night"}}},
                QJsonObject{{"name","level"},{"type","number"},{"required",false},{"min",0},{"max",maximum}},
                QJsonObject{{"name","active"},{"type","boolean"},{"required",true}},
                QJsonObject{{"name","other"},{"type","select"},{"required",true},{"options",QJsonArray{"night"}}}};
            const QJsonArray actions{QJsonObject{{"id","script.scene"},{"fields",fields}}};
            const QJsonObject row{{"entity_id","script.scene"},{"domain","script"},{"state","off"},{"available",true},
                                  {"actions",granted ? actions : QJsonArray{}},{"capabilities",actions}};
            home.receiveMessage("home","route",
                QJsonObject{{"type",initial ? "desktop_result" : "desktop_states"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        auto start = [&] { scene.call("run", {tile.property("descriptor"),scene.engine.newObject()}); };
        auto draft = [&](QString key, QJSValue value) {
            auto review = scene.engine.newQObject(visualChild(scene.window.contentItem(), "desktopActionReviewFields"));
            review.property("changed").callWithInstance(review, {key,value});
        };
        auto sent = [&] {
            const auto request = requests.takeFirst()[2].toJsonObject();
            home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",request["id"]},
                                {"ok",true}}.toVariantMap());
            return request;
        };
        publish("dawn",10,true,true);
        QTRY_VERIFY(tile.property("canAct").toBool());
        start();
        QCOMPARE(requests.size(), 1);
        const auto original = sent();
        QCOMPARE(original["data"].toObject(), QJsonObject({{"mode","dawn"},{"level",8},{"active",false}}));
        QCOMPARE(original["templates"].toObject(), QJsonObject({{"other",source}}));

        publish("day",10);
        start();
        QVERIFY(tile.property("reviewing").toBool());
        QVERIFY(tile.property("staged").property("mode").isUndefined());
        QCOMPARE(tile.property("staged").property("level").toInt(), 8);
        QVERIFY(!tile.property("valid").toBool());
        draft("mode","dawn");
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        draft("mode","day");
        QVERIFY(tile.property("valid").toBool());
        publish("dawn",5);
        QVERIFY(!tile.property("reviewing").toBool());
        scene.call("submit");
        QVERIFY(requests.isEmpty());

        start();
        QVERIFY(tile.property("reviewing").toBool());
        QVERIFY(tile.property("staged").property("level").isUndefined());
        QCOMPARE(tile.property("staged").property("mode").toString(), "dawn");
        draft("level",8);
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        draft("level",0);
        scene.call("submit");
        QCOMPARE(requests.size(), 1);
        const auto corrected = sent();
        QCOMPARE(corrected["data"].toObject(), QJsonObject({{"mode","dawn"},{"level",0},{"active",false}}));
        QCOMPARE(corrected["templates"].toObject(), QJsonObject({{"other",source}}));
        start();
        QVERIFY(tile.property("reviewing").toBool());
        publish("day",5,false);
        QVERIFY(!tile.property("canAct").toBool());
        QVERIFY(!tile.property("reviewing").toBool());
        start();
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void namedScriptInvalidLiveInputOpensReview_data()
    {
        QTest::addColumn<bool>("slider");
        QTest::addColumn<bool>("required");
        QTest::newRow("slider-changed-to-choice") << true << true;
        QTest::newRow("slider-changed-to-optional-choice") << true << false;
        QTest::newRow("invalid-date") << false << true;
        QTest::newRow("invalid-optional-date") << false << false;
    }

    void namedScriptInvalidLiveInputOpensReview()
    {
        QFETCH(bool, slider);
        QFETCH(bool, required);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home","route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QVariantMap binding{{"installationId","home"},{"entityId","script.scene"},{"service","script.scene"},
                                  {"variant","mode"},{"field","mode"}};
        const QVariantMap definition{{"kind",slider ? "HaSlider" : "HaDate"},{"control",true},
                                     {"filter",slider ? "slider" : "date"},
                                     {"body",slider ? "controls/SliderTile.qml" : "controls/InputTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        QVERIFY(!subscription.isEmpty());
        const auto tile = scene.engine.newQObject(scene.object.get());
        auto publish = [&](QJsonObject field, bool initial) {
            field["name"] = "mode";
            field["required"] = required;
            const QJsonObject action{{"id","script.scene"},{"fields",QJsonArray{field}}};
            const QJsonObject row{{"entity_id","script.scene"},{"domain","script"},{"state","off"},
                                  {"available",true},{"actions",QJsonArray{action}}};
            home.receiveMessage("home","route",
                QJsonObject{{"type",initial ? "desktop_result" : "desktop_states"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        publish({{"type",slider ? "number" : "date"}},true);
        QTRY_VERIFY(tile.property("canAct").toBool());
        if (slider) {
            QCOMPARE(tile.property("bodyPath").toString(), "controls/SliderTile.qml");
            publish({{"type","select"},{"options",QJsonArray{"low","high"}}},false);
            QCOMPARE(tile.property("bodyPath").toString(), "controls/ButtonTile.qml");
            QVERIFY(tile.property("primaryField").property("name").isUndefined());
            // A pending slider commit can still carry the old numeric value.
            scene.call("run", {tile.property("descriptor"),scene.engine.toScriptValue(QVariantMap{{"mode",7}})});
        } else {
            auto *form = visualChild(scene.window.contentItem(),"desktopNamedInputFields");
            auto *apply = visualChild(scene.window.contentItem(),"desktopNamedInputApply");
            QVERIFY(form && apply);
            auto input = scene.engine.newQObject(form);
            input.property("changed").callWithInstance(input, {"mode","2025-02-29"});
            QVERIFY(apply->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        }
        QVERIFY(tile.property("reviewing").toBool());
        QVERIFY(!tile.property("valid").toBool());
        QVERIFY(!tile.property("actionStatus").toString().isEmpty());
        scene.call("submit");
        QVERIFY(requests.isEmpty());
        auto *form = visualChild(scene.window.contentItem(), "desktopActionReviewFields");
        QVERIFY(form && form->isVisible());
        auto review = scene.engine.newQObject(form);
        QCOMPARE(review.property("fields").property(0).property("name").toString(), "mode");
        if (!slider) {
            review.property("changed").callWithInstance(review, {"mode","2025-W53-1"});
            QVERIFY(!tile.property("valid").toBool());
            review.property("changed").callWithInstance(review, {"mode","2026-W53-1"});
            QVERIFY(tile.property("valid").toBool());
        }
        const QString corrected = slider ? "high" : "2025-02-28";
        review.property("changed").callWithInstance(review, {"mode",corrected});
        QVERIFY(tile.property("valid").toBool());
        scene.call("submit");
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.first()[2].toJsonObject()["data"].toObject(), QJsonObject({{"mode",corrected}}));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void namedDateTimeReviewKeepsDraft()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString entity = "input_datetime.example", service = "input_datetime.set_datetime";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity},{"service",service},{"field","date"}};
        const QVariantMap definition{{"kind","HaDate"},{"control",true},{"body","controls/InputTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition", definition}, {"board", QVariantMap{{"editing",false}}}, {"activeOnBoard",true},
                     {"widgetSettings", QVariantMap{{"display",binding},{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const QJsonArray fields{QJsonObject{{"name","date"},{"type","date"},{"required",true}},
                                QJsonObject{{"name","time"},{"type","time"},{"required",true}}};
        const QJsonObject descriptor{{"id",service},{"fields",fields}};
        const QJsonObject row{{"entity_id",entity},{"domain","input_datetime"},{"state","2026-01-01 09:30:00"},
                              {"available",true},{"actions",QJsonArray{descriptor}}};
        home.receiveMessage("home", "route", QJsonObject{{"type","desktop_result"},{"id",subscription},
                            {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        auto item = [&](const QString &name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(item("desktopNamedInputFields"));
        auto form = scene.engine.newQObject(item("desktopNamedInputFields"));
        form.property("changed").callWithInstance(form, {"date","2026-05-06"});
        for (int attempt = 0; attempt < 3; ++attempt) {
            QCOMPARE(form.property("values").property("date").toString(), "2026-05-06");
            auto *apply = item("desktopNamedInputApply");
            QVERIFY(apply && apply->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
            QVERIFY(scene.object->property("reviewing").toBool());
            QVERIFY(requests.isEmpty());
            if (!attempt) {
                scene.call("resetInput");
                continue;
            }
            QTRY_VERIFY(item("desktopActionReviewFields"));
            auto review = scene.engine.newQObject(item("desktopActionReviewFields"));
            review.property("changed").callWithInstance(review, {"time","10:20:00"});
            scene.call("submit");
            QCOMPARE(requests.size(), 1);
            const auto action = requests.takeFirst()[2].toJsonObject();
            QCOMPARE(action["data"].toObject(), QJsonObject({{"date","2026-05-06"},{"time","10:20:00"}}));
            home.receiveMessage("home", "route", QJsonObject{{"type","desktop_result"},{"id",action["id"]},
                                {"ok",attempt == 2}}.toVariantMap());
        }
        QVERIFY(item("desktopNamedInputApply") && !item("desktopNamedInputApply")->isEnabled());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void textGrantChangesRetireEdits_data()
    {
        QTest::addColumn<bool>("automatic");
        QTest::addColumn<QString>("transition");
        for (bool automatic : {false, true})
            for (const auto *change : {"revoked", "password", "read-only", "temporary", "late-reply"})
                QTest::newRow(qPrintable(QString(automatic ? "automatic-" : "named-") + change))
                    << automatic << QString::fromLatin1(change);
    }

    void textGrantChangesRetireEdits()
    {
        QFETCH(bool, automatic);
        QFETCH(QString, transition);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const QString entity = "input_text.example", service = "input_text.set_value";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity},{"registryId","stable"},
                                  {"service",service},{"field","value"}};
        const QJsonObject field{{"name","value"},{"type","text"},{"required",true}};
        const QJsonObject descriptor{{"id",service},{"fields",QJsonArray{field}}};
        const QVariantMap definition{{"kind",automatic ? "HaEntity" : "HaText"},
                                     {"control",true},{"body","controls/InputTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition",definition},{"board",QVariantMap{{"editing",false}}},{"activeOnBoard",true},
                     {"widgetSettings",QVariantMap{{"display",binding},{"action",binding}}}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto publish = [&](const QJsonObject &state, bool initial = false) {
            home.receiveMessage("home","route",QJsonObject{{"type",initial ? "desktop_result" : "desktop_states"},
                {"id",subscription},{"ok",true},{"rows",QJsonArray{state}}}.toVariantMap());
        };
        QJsonObject row{{"entity_id",entity},{"registry_id","stable"},{"domain","input_text"},
                        {"available",true},{"state","shared"},{"attributes",QJsonObject{{"mode","text"}}},
                        {"actions",QJsonArray{descriptor}}};
        publish(row,true);
        const auto fields = [&] { return visualChild(scene.window.contentItem(),
            automatic ? "desktopEntityInputFields" : "desktopNamedInputFields"); };
        const auto apply = [&] { return visualChild(scene.window.contentItem(),
            automatic ? "desktopApply-" + service : QStringLiteral("desktopNamedInputApply")); };
        QTRY_VERIFY(fields() && apply());
        auto form = scene.engine.newQObject(fields());
        form.property("changed").callWithInstance(form, {"value","old draft"});
        QVERIFY(apply()->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply(),"clicked"));
        QCOMPARE(requests.size(),1);
        const auto action = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(action["data"].toObject()["value"].toString(),QString("old draft"));
        const auto reject = [&] {
            home.receiveMessage("home","route",QJsonObject{{"type","desktop_result"},{"id",action["id"]},
                {"ok",false},{"message","Private failure"}}.toVariantMap());
        };
        if (transition != "late-reply") reject();
        // HA still identifies the same registry entry when control is revoked.
        // Only a temporary outage keeps the original write grant.
        auto hidden = row;
        hidden["available"] = false;
        hidden["state"] = "unavailable";
        if (transition != "temporary") {
            hidden["actions"] = QJsonArray{};
            hidden["attributes"] = QJsonObject{};
            if (transition == "read-only") {
                hidden["available"] = true;
                hidden["state"] = "public";
                hidden["capabilities"] = QJsonArray{descriptor};
            } else if (transition != "password") {
                hidden.remove("domain");
            }
        }
        publish(hidden);
        QVERIFY(!scene.object->property("canAct").toBool());
        row["state"] = "fresh";
        publish(row);
        if (transition == "late-reply") reject();
        QTRY_VERIFY(fields() && apply());
        const auto restored = scene.engine.newQObject(fields());
        const bool temporary = transition == "temporary";
        QCOMPARE(restored.property("values").property("value").toString(),
                 temporary ? QString("old draft") : QString("fresh"));
        QCOMPARE(apply()->isEnabled(),temporary);
        QCOMPARE(scene.object->property("actionFeedback").toString(),
                 temporary ? QString("Private failure") : QString());
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void namedInputShowsLiveStateAfterApply_data()
    {
        QTest::addColumn<QString>("domain");
        QTest::addColumn<bool>("automatic");
        QTest::newRow("number") << QStringLiteral("number") << false;
        QTest::newRow("empty-text") << QStringLiteral("input_text") << false;
        QTest::newRow("automatic-text") << QStringLiteral("input_text") << true;
        QTest::newRow("automatic-box") << QStringLiteral("number") << true;
    }

    void namedInputShowsLiveStateAfterApply()
    {
        QFETCH(QString, domain);
        QFETCH(bool, automatic);
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true}}});
        home.setRoute("home", "route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        const bool number = domain == "number";
        const auto entity = domain + ".example";
        const auto service = domain + ".set_value";
        const QVariantMap binding{{"installationId","home"},{"entityId",entity},{"service",service},{"field","value"}};
        const QJsonObject field{{"name","value"},{"type",number ? "number" : "text"},{"required",true}};
        const QJsonObject descriptor{{"id",service},{"fields",QJsonArray{field}}};
        const QVariantMap definition{{"kind",automatic ? "HaEntity" : number ? "HaNumber" : "HaText"},
                                     {"control",true},{"body","controls/InputTile.qml"}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition", definition}, {"board", QVariantMap{{"editing",false}}}, {"activeOnBoard",true},
                     {"widgetSettings", QVariantMap{{"display",binding},{"action",binding}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 1);
        auto subscription = requests.takeFirst()[2].toJsonObject()["id"].toString();
        const auto reading = [&](const QString &type, const QString &value) {
            const QJsonObject row{{"entity_id",entity},{"domain",domain},{"state",value},{"available",true},
                                  {"attributes", QJsonObject{{"mode", number ? "box" : "text"}}},
                                  {"actions",QJsonArray{descriptor}}};
            home.receiveMessage("home", "route", QJsonObject{{"type", type},{"id",subscription},
                                {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        };
        reading("desktop_result", "8");
        QQuickItem *form = nullptr;
        QTRY_VERIFY((form = visualChild(scene.window.contentItem(), automatic ? "desktopEntityInputFields" : "desktopNamedInputFields")));
        auto *apply = visualChild(scene.window.contentItem(), automatic ? "desktopApply-" + service : QStringLiteral("desktopNamedInputApply"));
        QVERIFY(apply);
        auto jsForm = scene.engine.newQObject(form);
        auto values = [&] { return jsForm.property("values").property("value").toString(); };
        QCOMPARE(values(), "8");
        jsForm.property("changed").callWithInstance(jsForm, {"value", number ? QJSValue(5) : QJSValue()});
        QVERIFY(apply->isEnabled());
        reading("desktop_states", "9");
        QCOMPARE(values(), number ? "5" : "");
        if (automatic) {
            // Pan, collapse and minimise all suspend this subscription and destroy its editor.
            scene.object->setProperty("activeOnBoard", false);
            QTRY_VERIFY(!visualChild(scene.window.contentItem(), "desktopEntityInputFields"));
            auto saved = scene.engine.newQObject(scene.object.get()).property("sessionState");
            QVERIFY(saved.isObject());
            scene.object->setProperty("activeOnBoard", true);
            QTRY_VERIFY(!requests.isEmpty() && !requests.last()[2].toJsonObject()["bindings"].toArray().isEmpty());
            for (const auto &request : requests)
                QCOMPARE(request[2].toJsonObject()["op"].toString(), QString("subscribe"));
            subscription = requests.last()[2].toJsonObject()["id"].toString();
            requests.clear();
            reading("desktop_result", "10");
            QTRY_VERIFY((form = visualChild(scene.window.contentItem(), "desktopEntityInputFields")));
            apply = visualChild(scene.window.contentItem(), "desktopApply-" + service);
            QVERIFY(apply && apply->isEnabled());
            jsForm = scene.engine.newQObject(form);
            QCOMPARE(values(), number ? "5" : "");
        }
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QCOMPARE(requests.size(), 1);
        const auto rejected = requests.takeFirst()[2].toJsonObject();
        home.receiveMessage("home", "route", QJsonObject{{"type","desktop_result"},{"id",rejected["id"]},
                            {"ok",false},{"message","Request failed"}}.toVariantMap());
        QCOMPARE(values(), number ? "5" : "");
        QVERIFY(apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply, "clicked"));
        QCOMPARE(requests.size(), 1);
        const auto action = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(action["data"].toObject()["value"], number ? QJsonValue(5) : QJsonValue(""));
        home.receiveMessage("home", "route", QJsonObject{{"type","desktop_result"},{"id",action["id"]},
                            {"ok",true}}.toVariantMap());
        reading("desktop_states", "7");
        QCOMPARE(values(), "7");
        QVERIFY(!apply->isEnabled());
        if (automatic) {
            jsForm.property("changed").callWithInstance(jsForm, {"value", number ? QJSValue(4) : QJSValue("draft")});
            QVERIFY(apply->isEnabled());
            const auto tile = scene.engine.newQObject(scene.object.get());
            auto saved = tile.property("sessionState");
            QVERIFY(saved.isObject());
            auto other = binding;
            other["installationId"] = "another-home";
            scene.object->setProperty("widgetSettings", QVariantMap{{"display", other}});
            scene.call("restoreSessionState", {saved});
            QVERIFY(tile.property("inputDrafts").toVariant().toMap().isEmpty());
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void entityBrowserRetriesOnlyCurrentBusySearch()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"name","Home"},{"enabled",true}}});
        home.setRoute("home","route");
        QList<QJsonObject> searches;
        connect(&home, &DesktopHomeAssistant::request, &home,
                [&](const QString &,const QString &,const QJsonObject &request) {
            if (request["op"] == "search") searches.append(request);
        });
        Scene scene(backend, "widgets/homeassistant/EntityPicker.qml",
                    {{"bridge",QVariant::fromValue(&home)},{"width",530},{"height",510},{"liveResults",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *query = scene.object->findChild<QQuickItem *>("desktopEntitySearch");
        QVERIFY(query);
        auto reply = [&](const QString &code, int index = 0) {
            const QVariantList rows{QVariantMap{{"entity_id",QString("sensor.sample_%1").arg(index)},
                                                {"name","Sample"},{"domain","sensor"},{"available",true}}};
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",searches.last()["id"].toString()},
                {"ok",code.isEmpty()},{"code",code},{"message","Busy"},{"rows",rows},{"total",2},{"shared_total",2}});
        };
        QTRY_COMPARE(searches.size(),1);
        reply("");
        QTRY_COMPARE(searches.size(),2);
        QCOMPARE(searches.last()["offset"].toInt(),1);
        reply("busy");
        QCOMPARE(scene.object->property("loaded").toInt(),1);
        QVERIFY(scene.object->property("busy").toBool());
        QTRY_COMPARE(searches.size(),3);
        QCOMPARE(searches.last()["offset"].toInt(),1);
        QVERIFY(searches.last()["id"] != searches.at(1)["id"]);
        reply("",1);
        QTRY_COMPARE(scene.object->property("loaded").toInt(),2);
        query->setProperty("text","test");
        QTRY_COMPARE(searches.size(),4);
        // Retries are bounded. Keep the final failure available to manual Retry.
        for (int n = 0; n < 3; ++n) {
            reply("busy");
            QTRY_COMPARE_WITH_TIMEOUT(searches.size(),5+n,3000);
            QCOMPARE(searches.last()["offset"].toInt(),0);
            QCOMPARE(searches.last()["query"].toString(),"test");
        }
        reply("busy");
        QVERIFY(!scene.object->property("busy").toBool());
        QCOMPARE(scene.object->property("errorMessage").toString(),"Busy");
        query->setProperty("text","replacement");
        QTRY_COMPARE(searches.size(),8);
        reply("busy");
        query->setProperty("text","another");
        QTRY_COMPARE(searches.size(),9);
        QCOMPARE(searches.last()["query"].toString(),"another");
        reply("unsupported");
        QVERIFY(!scene.object->property("busy").toBool());
        QTest::qWait(350);
        QCOMPARE(searches.size(),9);
        query->setProperty("text","closed");
        QTRY_COMPARE(searches.size(),10);
        reply("busy");
        scene.object->setProperty("visible",false);
        QTest::qWait(350);
        QCOMPARE(searches.size(),10);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void entityBrowserBoundsItsVisibleWork()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        home.setInstallations({QVariantMap{{"id","home"},{"name","Home"},{"enabled",true}}});
        home.setRoute("home","route");
        QList<QJsonObject> searches;
        connect(&home, &DesktopHomeAssistant::request, &home,
                [&](const QString &,const QString &,const QJsonObject &request) {
            if (request["op"] == "search") searches.append(request);
        });
        Scene scene(backend, "widgets/homeassistant/EntityPicker.qml",
                    {{"bridge",QVariant::fromValue(&home)},{"width",530},{"height",510},{"liveResults",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *view = scene.object->findChild<QQuickItem *>("desktopEntityResults");
        QVERIFY(view);
        auto *content = view->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        const int total = qEnvironmentVariableIsSet("WHAT_TEST_LARGE_PICKER") ? 8192 : 513;
        QTRY_COMPARE(searches.size(),1);
        QElapsedTimer clock;
        clock.start();
        int maxDelegates = 0, maxWatches = 0, requests = 0;
        for (int start = 0; start < total; start += 25) {
            if (start) {
                QVERIFY(QMetaObject::invokeMethod(view,"positionViewAtEnd"));
                QTRY_VERIFY_WITH_TIMEOUT(!searches.isEmpty(),2500);
            }
            QCOMPARE(searches.size(),1);
            const auto query = searches.takeFirst();
            QCOMPARE(query["offset"].toInt(),start);
            QVERIFY(query["continuous"].toBool());
            const auto y = view->property("contentY").toReal();
            QVariantList batch;
            const int end = qMin(start+25,total);
            for (int i = start; i < end; ++i) {
                const auto id = QString("sensor.sample_%1").arg(i);
                batch.append(QVariantMap{{"entity_id",id},{"name",QString("Sample %1").arg(i)},
                    {"state",QString::number(i)},{"available",true},{"domain","sensor"},{"unit","W"}});
            }
            home.receiveMessage("home","route",{{"type","desktop_result"},{"id",query["id"].toString()},
                    {"ok",true},{"rows",batch},{"total",total},{"shared_total",total}});
            ++requests;
            QTRY_COMPARE(view->property("count").toInt(),end);
            QCoreApplication::processEvents();
            if (start) QCOMPARE(view->property("contentY").toReal(),y);
            int delegates = 0;
            for (auto *item : content->childItems())
                if (item->property("slot").isValid()) ++delegates;
            maxDelegates = qMax(maxDelegates,delegates);
            maxWatches = qMax(maxWatches,int(home.watches_.size()));
        }
        QVERIFY(QMetaObject::invokeMethod(view,"positionViewAtEnd"));
        QTest::qWait(50);
        const int visible = qCeil(view->height()/48.);
        qInfo("Picker test %d rows in %d batches, %d visible rows, peak %d delegates and %d watches, %lld ms",
              total, requests, visible, maxDelegates, maxWatches, qlonglong(clock.elapsed()));
        QVERIFY(maxDelegates > 0 && maxDelegates <= 2 * (visible + 10));
        QVERIFY(maxWatches > 0 && maxWatches <= visible + 2);
        QVERIFY(searches.isEmpty());
        QSignalSpy chosen(scene.object.get(), SIGNAL(chosen(QVariant,QVariant)));
        view->setProperty("currentIndex",total-1);
        scene.call("chooseCurrent");
        QCOMPARE(chosen.size(),1);
        QCOMPARE(chosen.last()[1].toMap()["entity_id"].toString(),QString("sensor.sample_%1").arg(total-1));
        scene.object->setProperty("visible",false);
        QTRY_VERIFY(home.watches_.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void homeAssistantEntitySearchAndContinuousScroll()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        const QVariantList sites{QVariantMap{{"id","away"},{"name","Away"},{"enabled",true}},
                                 QVariantMap{{"id","home"},{"name","Home"},{"enabled",true},{"connected",true}}};
        home.setInstallations(sites);
        home.setRoute("home", "route");
        QList<QJsonObject> searches;
        connect(&home, &DesktopHomeAssistant::request, &home,
                [&](const QString &, const QString &, const QJsonObject &request) {
            if (request["op"] == "search")
                searches.append(request);
        });
        Scene scene(backend, "widgets/homeassistant/EntityPicker.qml",
                    {{"bridge", QVariant::fromValue(&home)}, {"width", 320}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *query = scene.object->findChild<QQuickItem *>("desktopEntitySearch");
        auto *status = scene.object->findChild<QObject *>("desktopEntitySearchStatus");
        auto *results = scene.object->findChild<QQuickItem *>("desktopEntityResults");
        auto *area = scene.object->findChild<QQuickItem *>("desktopEntityArea");
        auto *domain = scene.object->findChild<QQuickItem *>("desktopEntityDomain");
        QVERIFY(!scene.object->findChild<QObject *>("desktopEntityNext"));
        QVERIFY(!scene.object->findChild<QObject *>("desktopEntityPrevious"));
        auto *clear = scene.object->findChild<QObject *>("desktopEntityClearSearch");
        auto *house = scene.object->findChild<QObject *>("desktopEntityInstallation");
        QVERIFY(query && status && results && area && domain && clear && house);
        // Opening a picker never redirects a widget to a different, online home.
        QCOMPARE(scene.object->property("installationId").toString(), "away");
        QVERIFY(status->property("text").toString().contains("Away is offline"));
        QVERIFY(searches.isEmpty());
        home.setInstallations(sites, "home");
        QCOMPARE(scene.object->property("installationId").toString(), "home");
        const auto reply = [&](int count, int total, int shared, bool facets = true, const QString &mode = "selected") {
            QJsonArray rows;
            for (int i = 0; i < count; ++i)
                rows.append(QJsonObject{{"name","Desk lamp"},{"entity_id",QString("light.desk_%1").arg(searches.last()["offset"].toInt() + i)},{"domain","light"},
                                        {"device","Lamp"},{"area","Office"},{"state","on"}});
            QVariantMap response{{"type","desktop_result"},{"id",searches.last()["id"].toString()},
                                 {"ok",true},{"rows",rows.toVariantList()},{"total",total},{"shared_total",shared}};
            if (facets && shared) {
                response.insert("areas", QVariantList{QVariantMap{{"name","Office"},{"id","office"}}});
                response.insert("domains", QStringList{"light", "sensor"});
            }
            if (facets)
                response.insert("view_mode", mode);
            home.receiveMessage("home","route",response);
        };
        QTRY_COMPARE(searches.size(), 1);
        reply(3, 6, 6);
        QVERIFY(domain->isVisible());
        QVERIFY(QMetaObject::invokeMethod(domain, "activated", Q_ARG(int, 1)));
        QTRY_COMPARE(searches.last()["domain"].toString(), "light");
        reply(3, 6, 6);
        QTRY_COMPARE(searches.last()["offset"].toInt(), 3);
        QCOMPARE(searches.last()["domain"].toString(), "light");
        QVERIFY(results->isEnabled());
        reply(2, 6, 6);
        QTRY_COMPARE(searches.last()["offset"].toInt(), 5);
        QCOMPARE(results->property("count").toInt(), 5);
        reply(1, 6, 6);
        QTRY_COMPARE(results->property("count").toInt(), 6);
        QCOMPARE(results->property("currentIndex").toInt(), 0);
        QVERIFY(area->isVisible());
        QVERIFY(QMetaObject::invokeMethod(area, "activated", Q_ARG(int, 1)));
        QTRY_COMPARE(searches.last()["area"].toString(), "office");
        QCOMPARE(searches.last()["offset"].toInt(), 0);
        reply(1, 1, 6);
        QCOMPARE(area->property("displayText").toString(), "Office");
        QVERIFY(QMetaObject::invokeMethod(area, "activated", Q_ARG(int, 0)));
        QTRY_VERIFY(searches.last()["area"].toString().isEmpty());
        reply(25, 1000, 1000);
        QTRY_COMPARE(results->property("count").toInt(), 25);
        const auto beforeScroll = searches.size();
        QTest::qWait(50);
        QCOMPARE(searches.size(), beforeScroll);
        QMetaObject::invokeMethod(results, "positionViewAtEnd");
        QTRY_COMPARE(searches.size(), beforeScroll + 1);
        QCOMPARE(searches.last()["offset"].toInt(), 25);
        const auto position = results->property("contentY").toReal();
        QVERIFY(position > 0);
        reply(25, 1000, 1000);
        QTRY_COMPARE(results->property("count").toInt(), 50);
        QCOMPARE(results->property("contentY").toReal(), position);
        QCOMPARE(searches.size(), beforeScroll + 1);
        QMetaObject::invokeMethod(results, "positionViewAtEnd");
        QTRY_COMPARE(searches.last()["offset"].toInt(), 50);
        const auto cancelled = searches.last()["id"].toString();
        QVERIFY(QMetaObject::invokeMethod(domain, "activated", Q_ARG(int, 0)));
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",cancelled},{"ok",true},{"total",0}});
        QCOMPARE(results->property("count").toInt(), 50);
        QTRY_VERIFY(searches.last()["domain"].toString().isEmpty());
        reply(3, 6, 6, false); // Older integrations supply no area choices.
        QVERIFY(!area->isVisible());
        QVERIFY(!domain->isVisible());

        query->forceActiveFocus();
        QTest::keyClick(&scene.window, Qt::Key_X);
        QTRY_COMPARE(searches.last()["query"].toString(), "x");
        QCOMPARE(results->property("count").toInt(), 3);
        QVERIFY(!results->isEnabled());
        reply(0, 0, 6);
        QVERIFY(status->property("text").toString().contains("match"));
        QVERIFY(!status->property("text").toString().contains("Configure"));
        QVERIFY(QMetaObject::invokeMethod(clear, "clicked"));
        QTRY_COMPARE(searches.last()["query"].toString(), "");
        reply(0, 0, 0);
        QVERIFY(status->property("text").toString().contains("Shared entities"));

        scene.object->setProperty("kind", "button");
        scene.object->setProperty("actionTargets", true);
        QTRY_COMPARE(searches.last()["kind"].toString(), "button");
        reply(0, 0, 6);
        QVERIFY(status->property("text").toString().contains("widget"));
        QVERIFY(status->property("text").toString().contains("supported action"));
        scene.object->setProperty("actionTargets", false);
        scene.object->setProperty("kind", "all");
        QTRY_COMPARE(searches.last()["kind"].toString(), "all");
        reply(1, 1, 6);
        QSignalSpy chosen(scene.object.get(), SIGNAL(chosen(QVariant,QVariant)));
        query->forceActiveFocus();
        QTest::keyClick(&scene.window, Qt::Key_Down);
        QTest::keyClick(&scene.window, Qt::Key_Return);
        QCOMPARE(chosen.size(), 1);
        QCOMPARE(chosen.first().first().toMap()["id"].toString(), "home");

        QVERIFY(QMetaObject::invokeMethod(area, "activated", Q_ARG(int, 1)));
        QTRY_COMPARE(searches.last()["area"].toString(), "office");
        QVERIFY(QMetaObject::invokeMethod(house, "activated", Q_ARG(int, 0)));
        QVERIFY(scene.object->property("areaId").toString().isEmpty());
        QVERIFY(!area->isVisible());
        QVERIFY(!query->isEnabled());
        QCOMPARE(results->property("count").toInt(), 0);
        QVERIFY(status->property("text").toString().contains("Away is offline"));
        home.setInstallations(sites, "away");
        home.setInstallations(sites, "home");
        QCOMPARE(scene.object->property("installationId").toString(), "away");
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
        Scene saved(backend, "widgets/homeassistant/EntityPicker.qml",
                    {{"bridge", QVariant::fromValue(&home)}, {"initialInstallation", "away"}});
        QVERIFY2(saved.object, qPrintable(saved.errors));
        QCOMPARE(saved.object->property("installationId").toString(), "away");
        Scene page(backend, "widgets/homeassistant/PageInspector.qml");
        QVERIFY2(page.object, qPrintable(page.errors));
        auto *pageHome = page.object->findChild<QObject *>("desktopPageInstallation");
        QVERIFY(pageHome);
        QCOMPARE(pageHome->property("currentIndex").toInt(), 1);
        const QVariantMap savedAction{{"installationId", "away"}, {"service", "dashboard"}};
        page.object->setProperty("widget", QVariantMap{{"settings", QVariantMap{{"action", savedAction}}}});
        QCOMPARE(pageHome->property("currentIndex").toInt(), 0);
        const QVariantMap importedAction{{"reviewRequired", true}, {"service", "dashboard"}};
        page.object->setProperty("widget", QVariantMap{{"settings", QVariantMap{{"action", importedAction}}}});
        QCOMPARE(pageHome->property("currentIndex").toInt(), -1);
        QVERIFY2(page.warnings.isEmpty(), qPrintable(page.warnings.join('\n')));
    }

    void homeAssistantPickersBindAndSaveBothWays()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVERIFY(backend.saveSetting("ui.menuAnimations", false));
        home.setInstallations({QVariantMap{{"id","home"},{"name","Home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home", "route");
        const QJsonObject descriptor{{"id","button.press"},{"label","Press"},{"fields",QJsonArray{}}};
        const QJsonObject row{{"entity_id","button.desk"},{"registry_id","1234"},{"name","Desk"},
                              {"domain","button"},{"state","unknown"},{"available",true},
                              {"actions",QJsonArray{descriptor}}};
        const QJsonObject light{{"entity_id","light.desk"},{"registry_id","light-123"},{"name","Desk lamp"},
                                {"domain","light"},{"state","off"},{"available",true},{"actions",QJsonArray{}}};
        const QVariantMap studio{{"id","studio"},{"name","Studio"},{"enabled",true},{"connected",true}};
        QString requestedKind;
        connect(&home, &DesktopHomeAssistant::request, &home,
                [&](const QString &id, const QString &route, const QJsonObject &request) {
            if (request["op"] != "search" && request["op"] != "subscribe") return;
            if (request["op"] == "search") requestedKind = request["kind"].toString();
            const QJsonObject response{{"type","desktop_result"},{"id",request["id"]},{"ok",true},
                                       {"rows",QJsonArray{id == "studio" ? light : row}},{"total",1},
                                       {"domains",QJsonArray{"button","light"}}};
            QTimer::singleShot(0, &home, [&, id, route, response] { home.receiveMessage(id,route,response.toVariantMap()); });
        });
        Scene scene(backend,"Main.qml",{{"visibility",QWindow::Windowed},{"width",1200},{"height",800}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *win = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(win);
        auto *board = visualChild(win->contentItem(),"widgetBoard");
        auto *add = visualChild(win->contentItem(),"addWidgetButton");
        QVERIFY(board && add);
        auto *picker = board->findChild<QObject *>("widgetPicker");
        QVERIFY(picker);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,add->mapToScene({20,18}).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        auto *browse = visualChild(win->contentItem(), "browseDesktopEntities");
        QVERIFY(browse);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,browse->mapToScene(browse->boundingRect().center()).toPoint());
        QTRY_COMPARE(requestedKind, "all");
        auto selectCustomWidget = [&] {
            auto *option = visualChild(win->contentItem(), "desktopChooseWidgetType");
            QVERIFY(option && option->isVisible());
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, option->mapToScene(option->boundingRect().center()).toPoint());
            QVERIFY(picker->property("chooseWidgetType").toBool());
        };
        selectCustomWidget();
        auto choose = [&](QObject *object) {
            auto js = scene.engine.newQObject(object);
            auto rows = js.property("rows");
            if (rows.property("length").toInt() != 1) return false;
            js.property("chosen").callWithInstance(js,{js.property("installation"),rows.property(0)});
            return true;
        };
        auto *browser = visualChild(win->contentItem(),"desktopEntityPicker");
        QVERIFY(browser);
        QTRY_VERIFY(browser->width() > 600);
        auto *results = visualChild(browser, "desktopEntityResults");
        QVERIFY(results);
        QTRY_VERIFY(results->height() >= 300);
        QTRY_COMPARE(scene.engine.newQObject(browser).property("rows").property("length").toInt(),1);
        QVERIFY(choose(browser));
        auto jsPicker = scene.engine.newQObject(picker);
        const auto previousEntity = jsPicker.property("selectedEntity");
        auto checkNumericSuggestion = [&](const QString &unit, const QString &stateClass, bool expected) {
            const QVariantMap unavailable{{"domain","sensor"},{"state","unavailable"},{"available",false},
                                         {"unit",unit},{"attributes",QVariantMap{{"state_class",stateClass}}}};
            jsPicker.setProperty("selectedEntity",scene.engine.toScriptValue(unavailable));
            const auto entries = jsPicker.property("filteredWidgets").toVariant().toList();
            QStringList kinds;
            for (const auto &entry : entries) kinds.append(entry.toMap()["kind"].toString());
            QCOMPARE(kinds.contains("HaGraph"),expected);
            QCOMPARE(kinds.contains("HaGauge"),expected);
        };
        checkNumericSuggestion(QString::fromUtf8("°C"),"",true);
        checkNumericSuggestion("","measurement",true);
        checkNumericSuggestion("","",false);
        jsPicker.setProperty("selectedEntity",previousEntity);
        const auto suggestions = jsPicker.property("filteredWidgets");
        int index = -1;
        for (int i = 0; i < suggestions.property("length").toInt(); ++i)
            if (suggestions.property(i).property("kind").toString() == "HaButton") index = i;
        QVERIFY(index >= 0);
        jsPicker.property("activateEntry").callWithInstance(jsPicker,{suggestions.property(index)});
        QTRY_VERIFY(!picker->property("visible").toBool());
        auto jsBoard = scene.engine.newQObject(board);
        auto selected = [&] { return jsBoard.property("selectedWidget").property("settings").toVariant().toMap(); };
        QCOMPARE(selected()["display"].toMap()["registryId"].toString(), "1234");
        QCOMPARE(selected()["action"].toMap()["service"].toString(), "button.press");

        jsBoard.property("addWidget").callWithInstance(jsBoard,{"HaButton"});
        QTRY_VERIFY(visualChild(win->contentItem(),"desktopEntityInspector"));
        auto *editor = visualChild(win->contentItem(),"desktopEntityInspector");
        editor->setProperty("picking","action");
        QTRY_COMPARE(requestedKind, "button");
        QTRY_VERIFY(visualChild(win->contentItem(),"desktopEntityPicker"));
        browser = visualChild(win->contentItem(),"desktopEntityPicker");
        QVERIFY(browser->width() > editor->width());
        auto *dialog = editor->findChild<QObject *>("desktopEntityBrowserDialog");
        auto *grid = visualChild(board, "boardGrid");
        auto *house = visualChild(browser, "desktopEntityInstallation");
        QVERIFY(dialog && grid && house);
        auto *dropdown = house->property("popup").value<QObject *>();
        auto glowRect = [board](QObject *popup) {
            auto *surface = popup->property("background").value<QQuickItem *>();
            const QRectF rect = surface->mapRectToItem(board, surface->boundingRect());
            return QVector4D(rect.x(), rect.y(), rect.width(), rect.height());
        };
        QVERIFY(dialog->property("background").value<QQuickItem *>());
        QTRY_COMPARE(grid->property("u_promptGlow").value<QVector2D>().x(), 1.0f);
        QCOMPARE(grid->property("u_promptRect").value<QVector4D>(), glowRect(dialog));
        const auto beforeResize = glowRect(dialog);
        win->resize(win->width() + 80, win->height() + 40);
        QTRY_VERIFY(glowRect(dialog) != beforeResize);
        QTRY_COMPARE(grid->property("u_promptRect").value<QVector4D>(), glowRect(dialog));
        QVERIFY(dropdown && QMetaObject::invokeMethod(dropdown, "open"));
        QTRY_COMPARE(grid->property("u_dropdownGlow").value<QVector2D>().x(), 1.0f);
        QVERIFY(dropdown->property("background").value<QQuickItem *>());
        QCOMPARE(grid->property("u_dropdownRect").value<QVector4D>(), glowRect(dropdown));
        QCOMPARE(grid->property("u_promptGlow").value<QVector2D>().x(), 1.0f);
        QVERIFY(QMetaObject::invokeMethod(dropdown, "close"));
        QTRY_COMPARE(grid->property("u_dropdownGlow").value<QVector2D>().x(), 0.0f);
        QCOMPARE(grid->property("u_promptGlow").value<QVector2D>().x(), 1.0f);
        results = visualChild(browser, "desktopEntityResults");
        QVERIFY(results);
        QTRY_VERIFY(results->height() >= 300);
        QTRY_COMPARE(scene.engine.newQObject(browser).property("rows").property("length").toInt(),1);
        QVERIFY(choose(browser));
        QCOMPARE(selected()["action"].toMap()["installationId"].toString(),"home");
        QTRY_COMPARE(grid->property("u_promptGlow").value<QVector2D>().x(), 0.0f);
        QCOMPARE(selected()["action"].toMap()["service"].toString(),"button.press");
        QVERIFY(jsBoard.property("flushAutoSave").callWithInstance(jsBoard).toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto saved = backend.loadProfile("default")["widgets"].toList();
        QVERIFY(saved.size() >= 2);
        QCOMPARE(saved.constLast().toMap()["settings"].toMap()["action"].toMap()["registryId"].toString(),"1234");
        // Light setup follows the selected home, including for lights with read-only access.
        home.setInstallations({QVariantMap{{"id","home"},{"name","Home"},{"enabled",true},{"connected",true}},studio}, "studio");
        home.setRoute("studio", "studio-route");
        jsBoard.property("addWidget").callWithInstance(jsBoard,{"HaLight"});
        QTRY_COMPARE(requestedKind,"light");
        auto *lightInspector = visualChild(win->contentItem(),"desktopLightInspector");
        QVERIFY(lightInspector);
        browser = visualChild(win->contentItem(),"desktopEntityPicker");
        QVERIFY(browser);
        QCOMPARE(browser->property("installationId").toString(), "studio");
        QVERIFY(!browser->property("actionTargets").toBool());
        QTRY_COMPARE(scene.engine.newQObject(browser).property("rows").property("length").toInt(), 1);
        auto *domainFilter = visualChild(browser, "desktopEntityDomain");
        QVERIFY(domainFilter && !domainFilter->isVisible());
        QVERIFY(choose(browser));
        auto verifyLight = [&] {
            const auto settings = selected();
            QCOMPARE(settings.value("display").toMap().value("installationId").toString(), "studio");
            QCOMPARE(settings.value("display").toMap().value("entityId").toString(), "light.desk");
            QCOMPARE(settings.value("display").toMap().value("registryId").toString(), "light-123");
            QVERIFY(settings.value("action").toMap().isEmpty());
            QCOMPARE(jsBoard.property("selectedWidget").property("title").toString(), "Desk lamp");
        };
        verifyLight();
        QVERIFY(!lightInspector->property("legacy").toBool());
        QVERIFY(!lightInspector->property("picking").toBool());

        // A saved explicit action remains intact until the user chooses a replacement light.
        const auto oldTarget = QVariantMap{{"installationId","home"},{"entityId","switch.relay"},{"service","switch.toggle"}};
        jsBoard.property("patchWidgetSettings").callWithInstance(jsBoard,{jsBoard.property("selectedWidgetId"),
            scene.engine.toScriptValue(QVariantMap{{"action",oldTarget}})});
        QTRY_VERIFY(lightInspector->property("legacy").toBool());
        QCOMPARE(selected().value("action").toMap(), oldTarget);
        auto *chooseLight = visualChild(lightInspector, "chooseDesktopLight");
        QVERIFY(chooseLight);
        QVERIFY(QMetaObject::invokeMethod(chooseLight, "clicked"));
        QTRY_VERIFY(visualChild(win->contentItem(),"desktopEntityPicker"));
        browser = visualChild(win->contentItem(),"desktopEntityPicker");
        QTRY_COMPARE(scene.engine.newQObject(browser).property("rows").property("length").toInt(), 1);
        QVERIFY(choose(browser));
        verifyLight();
        QVERIFY(!lightInspector->property("legacy").toBool());

        // Entity-first setup offers the same widget without requiring a control grant.
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,add->mapToScene({20,18}).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        browse = visualChild(win->contentItem(),"browseDesktopEntities");
        QVERIFY(browse);
        QTest::mouseClick(win,Qt::LeftButton,Qt::NoModifier,browse->mapToScene(browse->boundingRect().center()).toPoint());
        QTRY_COMPARE(requestedKind, "all");
        selectCustomWidget();
        browser = visualChild(win->contentItem(),"desktopEntityPicker");
        QVERIFY(browser);
        QTRY_COMPARE(scene.engine.newQObject(browser).property("rows").property("length").toInt(), 1);
        QVERIFY(choose(browser));
        const auto readOnlySuggestions = jsPicker.property("filteredWidgets").toVariant().toList();
        QStringList kinds;
        for (const auto &entry : readOnlySuggestions) kinds.append(entry.toMap().value("kind").toString());
        QVERIFY(kinds.contains("HaLight"));
        QVERIFY(!kinds.contains("HaButton"));
        jsPicker.property("activateEntry").callWithInstance(jsPicker,
            {scene.engine.toScriptValue(readOnlySuggestions.at(kinds.indexOf("HaLight")))});
        QTRY_VERIFY(!picker->property("visible").toBool());
        verifyLight();
        QVERIFY(jsBoard.property("flushAutoSave").callWithInstance(jsBoard).toBool());
        QVERIFY(backend.flushPendingWrites());
        const auto lightWidgets = backend.loadProfile("default").value("widgets").toList();
        QCOMPARE(lightWidgets.constLast().toMap().value("settings").toMap(), selected());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void automaticEntityPickerSavesSelectedHomeAndReviewsRebinding()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVERIFY(backend.saveSetting("ui.menuAnimations", false));
        home.setInstallations({QVariantMap{{"id","home"},{"name","Home"},{"enabled",true}},
                               QVariantMap{{"id","studio"},{"name","Studio"},{"enabled",true}}}, "studio");
        home.setRoute("home", "home-route");
        home.setRoute("studio", "studio-route");
        connect(&home, &DesktopHomeAssistant::request, &home,
                [&](const QString &id, const QString &route, const QJsonObject &request) {
            if (request["op"] != "search" && request["op"] != "subscribe") return;
            const QJsonObject row{{"entity_id","custom_domain.desk"}, {"registry_id",id + "-desk"},
                                  {"name",id + " desk"}, {"domain","custom_domain"}, {"state","idle"},
                                  {"icon",id == "home" ? "mdi:lamp" : ""},
                                  {"available",true}, {"actions",QJsonArray{}}};
            const QJsonObject response{{"type","desktop_result"}, {"id",request["id"]}, {"ok",true},
                                       {"rows",QJsonArray{row}}, {"total",1}};
            QTimer::singleShot(0, &home, [&, id, route, response] { home.receiveMessage(id,route,response.toVariantMap()); });
        });
        Scene scene(backend, "Main.qml", {{"visibility",QWindow::Windowed}, {"width",1100}, {"height",750}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *window = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(window);
        auto child = [&](const char *name) { return visualChild(window->contentItem(), name); };
        auto *board = child("widgetBoard");
        auto *add = child("addWidgetButton");
        QVERIFY(board && add);
        auto *menu = board->findChild<QObject *>("widgetPicker");
        QVERIFY(menu);
        const auto openMenu = [&] {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(add->boundingRect().center()).toPoint());
            QTRY_VERIFY(menu->property("opened").toBool());
        };
        const auto pick = [&](const QString &installation) {
            QTRY_VERIFY(child("desktopEntityPicker"));
            auto *browser = child("desktopEntityPicker");
            browser->setProperty("selectedInstallationId", installation);
            QTRY_VERIFY(!browser->property("busy").toBool() && browser->property("total").toInt() == 1);
            QCOMPARE(browser->property("kind").toString(), "all");
            QVERIFY(QMetaObject::invokeMethod(browser, "chooseCurrent"));
        };
        const int before = board->property("widgetCount").toInt();
        openMenu();
        auto *primary = child("browseDesktopEntities");
        QVERIFY(primary && primary->property("primary").toBool());
        QVERIFY(QMetaObject::invokeMethod(primary, "clicked"));
        QTRY_VERIFY(child("desktopEntityPicker"));
        QCOMPARE(child("desktopEntityPicker")->property("installationId").toString(), "studio");
        pick("studio");
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(board->property("widgetCount").toInt(), before + 1);
        auto js = scene.engine.newQObject(board);
        const auto selected = [&] { return js.property("selectedWidget").toVariant().toMap(); };
        auto settings = [&] { return selected().value("settings").toMap(); };
        auto display = [&] { return settings().value("display").toMap(); };
        QCOMPARE(selected().value("kind").toString(), "HaEntity");
        QCOMPARE(display().value("installationId").toString(), "studio");
        QCOMPARE(display().value("registryId").toString(), "studio-desk");
        QCOMPARE(display().value("icon").toString(), "mdi:shape-outline");
        QCOMPARE(selected().value("title").toString(), "studio desk");
        QVERIFY(!settings().contains("action"));

        auto imported = display();
        imported["reviewRequired"] = true;
        js.property("patchWidgetSettings").callWithInstance(js,{js.property("selectedWidgetId"),
            scene.engine.toScriptValue(QVariantMap{{"display", imported}, {"icon","mdi:star"}})});
        js.property("updateWidgetTitle").callWithInstance(js,{js.property("selectedWidgetId"),"My desk"});
        auto *change = child("chooseDesktopEntity");
        QVERIFY(change);
        QVERIFY(QMetaObject::invokeMethod(change, "clicked"));
        pick("home");
        QCOMPARE(display().value("installationId").toString(), "home");
        QCOMPARE(display().value("registryId").toString(), "home-desk");
        QCOMPARE(display().value("icon").toString(), "mdi:lamp");
        QVERIFY(!display().contains("reviewRequired"));
        QCOMPARE(settings().value("icon").toString(), "mdi:star");
        QCOMPARE(selected().value("title").toString(), "My desk");
        QVERIFY(js.property("flushAutoSave").callWithInstance(js).toBool());
        QVERIFY(backend.flushPendingWrites());
        QCOMPARE(backend.loadProfile("default").value("widgets").toList().constLast().toMap().value("settings").toMap(), settings());

        // Searching for the automatic widget offers the same picker; cancelling leaves the layout intact.
        openMenu();
        auto *search = child("widgetPickerSearch");
        QVERIFY(search);
        search->setProperty("text", "Home Assistant entity");
        auto *entry = child("pickerItem-HaEntity");
        QTRY_VERIFY((entry = child("pickerItem-HaEntity")));
        QVERIFY(QMetaObject::invokeMethod(entry, "clicked"));
        QTRY_VERIFY(menu->property("browsing").toBool());
        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
        QTRY_VERIFY(!menu->property("visible").toBool());
        QCOMPARE(board->property("widgetCount").toInt(), before + 1);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void homeAssistantActionsRespectInstallationEditModeAndImportReview()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        DesktopBackend backend(nullptr, dir.path(), &home);
        QVariantList installations;
        for (const auto &id : {QString("home"), QString("studio")})
            installations.append(QVariantMap{{"id", id}, {"name", id}, {"enabled", true}, {"connected", true}});
        home.setInstallations(installations);
        home.setRoute("home", "home-route");
        home.setRoute("studio", "studio-route");
        QSignalSpy requests(&home, &DesktopHomeAssistant::request);
        QVariantMap display{{"installationId","home"},{"entityId","switch.desk"}};
        QVariantMap action{{"installationId","studio"},{"entityId","switch.desk"},{"service","switch.toggle"}};
        const QVariantMap definition{{"kind","HaButton"},{"control",true},{"filter","button"},{"body","controls/ButtonTile.qml"}};
        QVariantMap settings{{"display",display},{"action",action}};
        Scene scene(backend, "widgets/homeassistant/EntityWidget.qml",
                    {{"definition", definition}, {"board", QVariantMap{{"editing",false}}},
                     {"widgetSettings", settings}, {"activeOnBoard",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(), 2);
        const QJsonObject descriptor{{"id","switch.toggle"},{"label","Toggle"},{"fields",QJsonArray{}},{"confirm",false}};
        for (const auto &args : std::as_const(requests)) {
            const auto site = args[0].toString();
            const QJsonObject row{{"entity_id","switch.desk"},{"name","Desk"},{"available",true},
                {"state",site == "home" ? "off" : "on"},{"actions",QJsonArray{descriptor}}};
            const auto request = args[2].toJsonObject();
            home.receiveMessage(site, args[1].toString(), QJsonObject{{"id",request["id"]},{"type","desktop_result"},
                                {"ok",true},{"rows",QJsonArray{row}}}.toVariantMap());
        }
        QCOMPARE(scene.object->property("valueText").toString(), "off");
        QVERIFY(scene.object->property("canAct").toBool());
        auto *target = visualChild(scene.window.contentItem(), "desktopControlTarget");
        QVERIFY(target && target->isVisible());
        QCOMPARE(target->property("text").toString(), "Controls studio · Desk");
        auto run = [&] { scene.call("run", {scene.engine.toScriptValue(descriptor.toVariantMap()), scene.engine.newObject()}); };
        scene.object->setProperty("board", QVariantMap{{"editing",true}});
        run();
        QCOMPARE(requests.size(), 2);
        scene.object->setProperty("board", QVariantMap{{"editing",false}});
        action["reviewRequired"] = true;
        settings["action"] = action;
        scene.object->setProperty("widgetSettings",settings);
        run();
        QCOMPARE(requests.size(), 2);
        action["reviewRequired"] = false;
        settings["action"] = action;
        scene.object->setProperty("widgetSettings",settings);
        run();
        QCOMPARE(requests.size(), 3);
        QCOMPARE(requests.constLast()[0].toString(), "studio");
        QCOMPARE(requests.constLast()[2].toJsonObject()["op"].toString(), "action");
        run();
        QCOMPARE(requests.size(), 3); // A pending action cannot be sent twice.
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void dashboardDocumentDropPlaysGifAndKeepsSource()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto doc = profile("default", "house");
        auto widget = doc["widgets"].toList().first().toMap();
        const QString yaml = "views: [{title: Home, cards: [{type: markdown, content: Welcome}]}]";
        widget["kind"] = "HaLovelace";
        widget["settings"] = QVariantMap{{"dashboard",true},{"lovelaceYaml",yaml}};
        doc["widgets"] = QVariantList{widget};
        QVERIFY(backend.saveProfile("default", doc));

        QFile gif(dir.filePath("Loop.GIF"));
        QVERIFY(gif.open(QIODevice::WriteOnly));
        gif.write(QByteArray::fromHex("47494638396101000100800000000000ffffff"
                                     "21ff0b4e45545343415045322e300301000000"
                                     "21f904000a0000002c0000000001000100000202440100"
                                     "21f904000a0000002c00000000010001000002024c01003b"));
        gif.close();
        const auto still = dir.filePath("Image.png");
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(still));
        for (const auto &ext : {"pdf","doc","docx","pptx","png","webp","jpg","jpeg","bmp"})
            QVERIFY(backend.acceptsDocument(QUrl::fromLocalFile(dir.filePath(QString("file.") + ext))));
        {
            Scene scene(backend);
            QVERIFY2(scene.object, qPrintable(scene.errors));
            QTRY_VERIFY(scene.object->property("isDashboard").toBool());
            QMimeData data;
            data.setUrls({QUrl::fromLocalFile(gif.fileName()),QUrl::fromLocalFile(still)});
            const QPoint pt(1180,100);
            const auto actions = Qt::MoveAction | Qt::CopyAction;
            QDragEnterEvent enter(pt,actions,&data,Qt::LeftButton,Qt::ShiftModifier);
            QCoreApplication::sendEvent(&scene.window,&enter);
            QVERIFY(enter.isAccepted());
            QDragMoveEvent move(pt,actions,&data,Qt::LeftButton,Qt::ShiftModifier);
            QCoreApplication::sendEvent(&scene.window,&move);
            QVERIFY(move.isAccepted());
            QDropEvent drop(pt,actions,&data,Qt::LeftButton,Qt::ShiftModifier);
            QCoreApplication::sendEvent(&scene.window,&drop);
            QVERIFY(drop.isAccepted());
            QCOMPARE(drop.dropAction(),Qt::CopyAction);
            auto animation = [&] { return visualChild(scene.window.contentItem(),"documentAnimation"); };
            QTRY_VERIFY(animation());
            QTRY_COMPARE(animation()->property("frameCount").toInt(),2);
            QSignalSpy frames(animation(),SIGNAL(frameChanged()));
            QTRY_VERIFY(frames.count() >= 3);
            const auto visibleViewers = [&] {
                const auto rows = scene.call("getWidgetsSnapshot",{true}).toVariant().toList();
                if (rows.size() != 2) return false;
                const qreal zoom = scene.object->property("zoom").toDouble();
                const QPointF offset(scene.object->property("offsetX").toDouble(), scene.object->property("offsetY").toDouble());
                const QRectF screen(QPointF(), scene.window.size());
                QRectF previous;
                for (const auto &row : rows) {
                    const auto item = row.toMap();
                    const QPointF origin(item["posX"].toDouble(), item["posY"].toDouble());
                    const QSizeF size(item["w"].toDouble(), item["h"].toDouble());
                    const QRectF rect(origin * zoom - offset, size * zoom);
                    if (!screen.contains(rect) || previous.intersects(rect)) return false;
                    previous = rect;
                }
                return true;
            };
            QVERIFY(visibleViewers());
            QCOMPARE(scene.object->property("zoom").toReal(), 1.);
            const auto viewers = scene.call("getWidgetsSnapshot",{true}).toVariant().toList();
            for (const auto &viewer : viewers) {
                QCOMPARE(viewer.toMap()["posX"].toInt() % scene.object->property("gridSize").toInt(), 0);
                QCOMPARE(viewer.toMap()["posY"].toInt() % scene.object->property("gridSize").toInt(), 0);
            }
            // Recreate beta.29's off-screen placement and recover it with Ctrl+0.
            scene.call("_persistCardMoved", {viewers.last().toMap()["idKey"].toString(),1660,100});
            QVERIFY(!visibleViewers());
            scene.call("fitToWidgets");
            QTRY_VERIFY(visibleViewers());
            QVERIFY(scene.call("flushAutoSave").toBool());
            QVERIFY(backend.flushPendingWrites());
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        DesktopBackend restored(nullptr, dir.path());
        Scene again(restored);
        QTRY_VERIFY(again.object && again.object->property("isDashboard").toBool());
        const auto rows = again.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows[0].toMap()["settings"].toMap()["lovelaceYaml"].toString(),yaml);
        QCOMPARE(rows[1].toMap()["kind"].toString(), "Document");
        QCOMPARE(rows[2].toMap()["kind"].toString(), "Document");
    }

    void documentPathsMustNameOrdinaryFiles()
    {
        for (const auto *path : {"C:/notes/NUL.txt", "C:/notes/aux.hidden.doc", "C:/notes/COM1 .pdf",
                                 "D:/folder/LpT3.yml", "C:/bad|name.xlsx", "C:/notes/line\nbreak.txt"}) {
            const auto url = QUrl::fromLocalFile(QString::fromLatin1(path));
            QVERIFY2(!DesktopDocuments::supports(url), path);
            QVERIFY(DesktopDocuments::link(url).isEmpty());
        }
        for (const auto *path : {"C:/notes/auxiliary.pdf", "Y:/docs/notes #1.txt", "C:/notes/com12.json",
                                 "D:/slides/Meeting 03.12.PPTX", "Y:/docs/family.gif"})
            QVERIFY2(DesktopDocuments::supports(QUrl::fromLocalFile(QString::fromLatin1(path))), path);
    }

    void documentReplacementKeepsItsOriginalTarget()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        auto linked = [&](const char *name) {
            return scene.engine.toScriptValue(backend.linkDocument(QUrl::fromLocalFile(dir.filePath(name))));
        };
        const auto file = linked("Original.txt");
        const auto replacement = linked("Replacement.txt");
        const auto other = scene.call("addWidget", {"Performance", 50, 70, QJSValue(), false});
        QVERIFY(other.isString() && !other.toString().isEmpty());
        QVERIFY(!scene.call("attachDocument", {other, file}).toBool());
        const auto id = scene.call("addWidget", {"Document", 500, 70, QJSValue(), false});
        QVERIFY(id.isString() && !id.toString().isEmpty());
        QVERIFY(scene.call("attachDocument", {id, file}).toBool());
        const auto current = scene.call("documentTarget", {id});
        QVERIFY(current.isObject());
        QVERIFY(scene.call("attachDocument", {id, replacement, current}).toBool());
        // A delayed dialog must not overwrite a newer replacement.
        QVERIFY(!scene.call("attachDocument", {id, file, current}).toBool());
        const auto target = scene.call("documentTarget", {id});
        auto same = profile("default");
        same["widgets"] = scene.call("getWidgetsSnapshot").toVariant().toList();
        QVERIFY(scene.call("applyProfileData", {scene.engine.toScriptValue(same), "default"}).toBool());
        QVERIFY(!scene.call("attachDocument", {id, file, target}).toBool());
        const auto rows = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(rows.size(), 2);
        QVERIFY(!rows.first().toMap().value("settings").toMap().contains("documentRef"));
        QCOMPARE(rows.last().toMap().value("title").toString(), QString("Replacement.txt"));
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void documentDropPersistsAndExportsWithoutFileAccess()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("Board notes.yaml");
        const auto url = QUrl::fromLocalFile(path);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("visible: yes\nliteral: <b>plain</b>");
        file.close();
        DesktopBackend backend(nullptr, dir.path());
        QVERIFY(backend.acceptsDocument(url));
        QVERIFY(!backend.acceptsDocument(QUrl("https://example.com/remote.pdf")));
        QVERIFY(!backend.acceptsDocument(QUrl("file://server/docs/example.pdf")));
        QVERIFY(!backend.acceptsDocument(QUrl::fromLocalFile(dir.filePath("setup.exe"))));
        QVERIFY(!backend.acceptsDocument(QUrl::fromLocalFile(path + ":extra.txt")));
        QString reference;
        {
            Scene scene(backend);
            QVERIFY2(scene.object,qPrintable(scene.errors));
            QTRY_VERIFY(scene.object->property("profileReady").toBool());
            scene.object->setProperty("snapToGrid",false);
            scene.object->setProperty("zoom",1.25);
            scene.object->setProperty("offsetX",75.);
            scene.object->setProperty("offsetY",-25.);
            const QPoint pt(160,125);
            QMimeData data;
            data.setUrls({url});
            QDragEnterEvent enter(pt,Qt::CopyAction|Qt::MoveAction,&data,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&scene.window,&enter);
            QVERIFY(enter.isAccepted());
            QDropEvent drop(pt,Qt::CopyAction|Qt::MoveAction,&data,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&scene.window,&drop);
            QVERIFY(drop.isAccepted());
            QCOMPARE(drop.dropAction(), Qt::CopyAction);
            QTRY_COMPARE(scene.object->property("widgetCount").toInt(), 1);
            const auto row = scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
            QCOMPARE(row["kind"].toString(), "Document");
            QCOMPARE(row["posX"].toDouble(), 188.);
            QCOMPARE(row["posY"].toDouble(), 80.);
            reference = row["settings"].toMap()["documentRef"].toString();
            QVERIFY(!reference.isEmpty() && !reference.contains(path));
            auto viewer = [&] { return visualChild(scene.window.contentItem(),"documentText"); };
            QTRY_VERIFY(viewer());
            QTRY_COMPARE(viewer()->property("text").toString(),QString::fromUtf8(bytes(path)));
            QVERIFY(scene.call("flushAutoSave").toBool());
            QVERIFY(backend.flushPendingWrites());
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        DesktopBackend restored(nullptr,dir.path());
        Scene again(restored);
        QVERIFY2(again.object,qPrintable(again.errors));
        QTRY_COMPARE(again.object->property("widgetCount").toInt(), 1);
        auto text = [&]{ return visualChild(again.window.contentItem(), "documentText"); };
        QTRY_VERIFY(text());
        QTRY_COMPARE(text()->property("text").toString(), QString::fromUtf8(bytes(path)));
        const auto layout = QJsonObject::fromVariantMap(restored.loadProfile("default"));
        const auto portable = dir.filePath("share.whatdesktop");
        const auto issue = DesktopArchive::writeProfile(portable,layout);
        QVERIFY2(issue.isEmpty(), qPrintable(issue));
        QVERIFY(!bytes(portable).contains("Board notes"));
        QVERIFY(!bytes(portable).contains(reference.toUtf8()));
        QVERIFY(!bytes(portable).contains("literal:"));
        // A profile from an older build might carry a local document link.
        const auto legacy = dir.filePath("old.whatdesktop");
        QVERIFY(DesktopLayoutYaml::write(legacy, {{"format","WHAT Desktop profile"},{"version",2},
            {"profile",DesktopLayoutYaml::profileDocument(layout)}}).isEmpty());
        QString readError;
        const auto imported = DesktopArchive::readProfile(legacy, readError);
        QVERIFY2(readError.isEmpty(), qPrintable(readError));
        const auto row = imported["widgets"].toArray().at(0).toObject();
        QCOMPARE(row["title"].toString(), QString("Document"));
        QVERIFY(!row["settings"].toObject().contains("documentRef"));
        QVERIFY2(again.warnings.isEmpty(),qPrintable(again.warnings.join('\n')));
    }

    void documentControlsFitNarrowViewer()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const auto file = QUrl::fromLocalFile(QFINDTESTDATA("fixtures/documents/example.pptx"));
        const auto ref = backend.linkDocument(file)["reference"];
        Scene scene(backend, "widgets/DocumentWidget.qml",
                    {{"widgetSettings", QVariantMap{{"documentRef", ref}}}, {"activeOnBoard", true},
                     {"width", 208}, {"height", 218}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *viewer = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(viewer);
        scene.window.setColor(QColor("#101820"));
        auto child = [&](const char *name) { return visualChild(scene.window.contentItem(), name); };
        QTRY_VERIFY(child("documentNext") && child("documentNext")->isVisible());
        QTRY_VERIFY(child("documentImage") && child("documentImage")->isVisible() &&
                    child("documentImage")->property("status").toInt() == 1 && child("documentImage")->height() > 30);
        for (const int width : {208, 416}) {
            viewer->setWidth(width);
            QTRY_VERIFY(child("documentScroll")->height() >= 30);
            QTest::qWait(45);
            const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            if (!folder.isEmpty()) {
                const auto frame = scene.window.grabWindow();
                const auto scale = scene.window.devicePixelRatio();
                QVERIFY(frame.copy(0, 0, qRound(width * scale), qRound(viewer->height() * scale))
                            .save(folder + QString("/document-%1.png").arg(width)));
            }
            QList<QRectF> used;
            for (const auto *name : {"documentPrevious", "documentNext", "documentTextMode", "documentZoomOut",
                                     "documentZoomIn", "documentReload", "documentPageCount"}) {
                auto *control = child(name);
                QVERIFY2(control && control->isVisible(), name);
                // A Text boundingRect is the ink, not the label's layout allocation.
                const auto rect = control->mapRectToItem(viewer, QRectF(QPointF(), control->size()));
                const bool label = control->objectName() == "documentPageCount";
                QVERIFY2(rect.width() >= (label ? 1 : 24) && rect.height() >= (label ? 1 : 24), name);
                QVERIFY2(viewer->boundingRect().adjusted(-1,-1,1,1).contains(rect), name);
                for (const auto &other : used)
                    QVERIFY2(!other.intersects(rect), name);
                used.append(rect);
            }
            QVERIFY(!child("documentPageCount")->property("truncated").toBool());
        }
        auto *next = child("documentNext");
        next->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(next->hasActiveFocus());
        QTest::keyClick(&scene.window, Qt::Key_Space);
        QTRY_COMPARE(viewer->property("page").toInt(), 1);
        QTRY_VERIFY(viewer->property("pending").toString().isEmpty());
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void documentWorksheetKeepsRenderedColumnsAtEveryZoom()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        const QString sheet = "Item description\tPlan\tActual\t\nDesk\t\t42\t\n";
        QFont font("Consolas");
        font.setPixelSize(13);
        const auto grid = DesktopDocuments::worksheetGrid(sheet, font);
        // A whole-row annotation must not change the tab stops of the sheet.
        const auto withNote = DesktopDocuments::worksheetGrid(sheet + QString(100, 'M'), font);
        QCOMPARE(withNote["step"], grid["step"]);
        QVERIFY(withNote["width"].toDouble() > grid["width"].toDouble());
        Scene scene(backend, "widgets/DocumentWidget.qml", {{"width",300},{"height",320},
            {"result",QVariantMap{{"mode","Worksheet"},{"text",sheet},{"grid",grid}}}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *body = visualChild(scene.window.contentItem(), "documentText");
        auto *scroll = visualChild(scene.window.contentItem(), "documentScroll");
        QVERIFY(body && scroll);
        QTRY_COMPARE(body->property("text").toString(), sheet);
        auto position = [&](const QString &value) {
            QRectF rect;
            const int index = int(sheet.indexOf(value));
            if (!QMetaObject::invokeMethod(body, "positionToRectangle", Q_RETURN_ARG(QRectF,rect),
                                           Q_ARG(int,index))) return QRectF{};
            return body->mapRectToItem(scroll, rect);
        };
        for (int step = -2; step <= 5; ++step) {
            scene.object->setProperty("scaleStep",step);
            QTRY_VERIFY(position("Actual").x() > position("Plan").x());
            QCOMPARE(position("42").x(), position("Actual").x());
            QCOMPARE(position("42").y(), position("Desk").y());
            QVERIFY(scroll->property("contentWidth").toDouble() > position("Actual").x());
        }
        QVERIFY(scroll->property("contentWidth").toDouble() > scroll->width());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void documentReloadAfterMissingFileKeepsPage()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr,dir.path());
        const auto path = dir.filePath("slides.pptx");
        const auto ref = backend.linkDocument(QUrl::fromLocalFile(path))["reference"].toString();
        Scene scene(backend, "widgets/DocumentWidget.qml", {{"width",520},{"height",440},
            {"widgetSettings",QVariantMap{{"documentRef",ref},{"documentPage",1}}},{"activeOnBoard",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto child = [&](const QString &name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(child("documentText") && child("documentText")->property("text").toString().contains("missing"));
        QCOMPARE(scene.object->property("page").toInt(),1);
        QVERIFY(QMetaObject::invokeMethod(child("documentZoomIn"),"clicked"));
        QVERIFY(QFile::copy(QFINDTESTDATA("fixtures/documents/example.pptx"),path));
        QVERIFY(QMetaObject::invokeMethod(child("documentReload"),"clicked"));
        QTRY_COMPARE(child("documentText")->property("text").toString().trimmed(),QString("Second slide"));
        QCOMPARE(scene.object->property("page").toInt(),1);
        QCOMPARE(scene.object->property("scaleStep").toInt(),1);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void documentFilenameIsLiteralAndConversionUnlinks()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        home.receiveMessage("home","route",{{"type","desktop_ready"},{"widget_templates",true}});
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        Scene scene(backend);
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_VERIFY(scene.object->property("profileReady").toBool());
        const QString name = "Budget {{{1}} {% note %} {# private #}.txt";
        const auto url = QUrl::fromLocalFile(dir.filePath(name));
        QCOMPARE(backend.linkDocument(url)["name"].toString(),name);
        QCOMPARE(scene.call("dropDocuments",{scene.engine.toScriptValue(QVariantList{url}),50,50}).toInt(),1);
        const auto row = scene.call("getWidgetsSnapshot").toVariant().toList().first().toMap();
        const auto id = row["idKey"].toString();
        auto card = [&] { return visualChild(scene.window.contentItem(),"card-" + id); };
        QTRY_VERIFY(card() && visualChild(card(),"documentText"));
        QCOMPARE(card()->property("title").toString(),name);
        QVERIFY(home.houses_["home"].readings.isEmpty());
        QVERIFY(requests.isEmpty());
        scene.call("selectWidget",{id});
        const auto original = scene.call("selectedWidgetYaml").toString();
        auto converted = original;
        converted.replace("subtype: \"Document\"","subtype: \"Performance\"");
        QCOMPARE(scene.call("applyWidgetYaml",{"default",id,original,converted}).toString(),QString{});
        const auto after = scene.call("selectedWidgetYaml").toString();
        QVERIFY(after.contains("Performance") && !after.contains("Budget") && !after.contains("documentRef"));
        QVERIFY(!after.contains("documentPage") && !after.contains("documentTitleTemplate"));
        QVERIFY(home.houses_["home"].readings.isEmpty());

        // A converted widget saved by an older build can still have the filename.
        auto stale = row;
        stale["kind"] = "Performance";
        auto legacy = profile("default");
        legacy["widgets"] = QVariantList{stale};
        const auto portable = dir.filePath("converted.whatdesktop");
        QVERIFY(DesktopArchive::writeProfile(portable,QJsonObject::fromVariantMap(legacy)).isEmpty());
        QVERIFY(!bytes(portable).contains("Budget") && !bytes(portable).contains("documentRef"));
        QTemporaryDir old;
        DesktopBackend previous(nullptr,old.path());
        QVERIFY(previous.saveProfile("default",legacy));
        QVERIFY(previous.flushPendingWrites());
        QString error;
        const auto bundle = DesktopArchive::capture(old.path(),error);
        QVERIFY2(!bundle.isEmpty() && error.isEmpty(),qPrintable(error));
        const auto data = QJsonDocument(bundle).toJson();
        QVERIFY(!data.contains("Budget") && !data.contains("documentRef"));
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void officePreviewUsesDocumentOrder()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy done(&backend,&DesktopBackend::documentReady);
        const auto check = [&](const QString &path, int page, int count, const QString &expected) {
            QVERIFY(!path.isEmpty());
            const auto ref = backend.linkDocument(QUrl::fromLocalFile(path))["reference"].toString();
            const auto id = backend.requestDocument(ref, page);
            QTRY_COMPARE_WITH_TIMEOUT(done.size(),1,10000);
            QCOMPARE(done.first()[0].toString(),id);
            const auto result = done.takeFirst()[1].toMap();
            QVERIFY2(!result.contains("error"),qPrintable(result["error"].toString()));
            QCOMPARE(result["count"].toInt(),count);
            QCOMPARE(result["text"].toString().trimmed(),expected);
            if (expected == "First slide" || expected == "Board notes") {
                const auto uri = result["image"].toString();
                QVERIFY(uri.startsWith("data:image/png;base64,"));
                const auto image = QImage::fromData(QByteArray::fromBase64(uri.sliced(22).toLatin1()),"PNG");
                QVERIFY(!image.isNull());
                if (expected == "First slide") {
                    QCOMPARE(image.size(),QSize(1440,810));
                    QCOMPARE(image.pixelColor(220,240),QColor("#183763"));
                    QCOMPARE(image.pixelColor(180,510),QColor("#009ab4"));
                    QCOMPARE(image.pixelColor(900,510),QColor(Qt::white)); // External relationship is ignored.
                }
            }
            if (expected == "Second slide") QVERIFY(!result.contains("image"));
        };
        check(QFINDTESTDATA("fixtures/documents/example.docx"),0,1,"Board notes");
        check(QFINDTESTDATA("fixtures/documents/example.pptx"),0,2,"First slide");
        check(QFINDTESTDATA("fixtures/documents/example.pptx"),1,2,"Second slide");
        check(QFINDTESTDATA("fixtures/documents/example.xlsx"),0,1,"Sensor\t22");
        check(QFINDTESTDATA("fixtures/documents/inline-sparse.xlsx"),0,1,"Usage\t\t42");
        check(QFINDTESTDATA("fixtures/documents/numeric.xlsx"),0,1,"64");
        check(QFINDTESTDATA("fixtures/documents/tabs-and-breaks.docx"),0,1,"First\nWHAT\nHome\tOffice");
        check(QFINDTESTDATA("fixtures/documents/rows-and-text.xlsx"),0,1,
              "Printer\t\n\n\n\tHome Assistant\t\n[899995 blank rows]\n48");
    }

    void documentViewSurvivesProfileReload()
    {
        QTemporaryDir dir;
        const auto file = QUrl::fromLocalFile(QFINDTESTDATA("fixtures/documents/example.pptx"));
        {
            DesktopBackend backend(nullptr, dir.path());
            Scene scene(backend);
            QVERIFY2(scene.object,qPrintable(scene.errors));
            QTRY_VERIFY(scene.object->property("profileReady").toBool());
            QCOMPARE(scene.call("dropDocuments",{scene.engine.toScriptValue(QVariantList{file}),100,80}).toInt(),1);
            auto child = [&](const char *name) { return visualChild(scene.window.contentItem(),name); };
            QTRY_VERIFY(child("documentTextMode") && child("documentTextMode")->isVisible());
            for (const auto *button : {"documentZoomIn","documentTextMode","documentNext"}) {
                auto *item = child(button);
                QVERIFY2(item && item->isVisible() && item->isEnabled(),button);
                QVERIFY(QMetaObject::invokeMethod(item,"clicked"));
            }
            QTRY_COMPARE(child("documentText")->property("text").toString().trimmed(),QString("Second slide"));
            QVERIFY(scene.call("flushAutoSave").toBool());
            QVERIFY(backend.flushPendingWrites());
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        DesktopBackend restored(nullptr,dir.path());
        Scene again(restored);
        auto child = [&](const char *name) { return visualChild(again.window.contentItem(),name); };
        QTRY_VERIFY(child("desktopDocumentViewer") && child("documentText"));
        QTRY_COMPARE(child("documentText")->property("text").toString().trimmed(),QString("Second slide"));
        QCOMPARE(child("desktopDocumentViewer")->property("scaleStep").toInt(),1);
        QVERIFY(child("desktopDocumentViewer")->property("textOnly").toBool());
        QVERIFY(QMetaObject::invokeMethod(child("documentPrevious"),"clicked"));
        QTRY_COMPARE(child("documentText")->property("text").toString().trimmed(),QString("First slide"));
        QVERIFY(!child("documentImage")->isVisible());
        const auto id = child("desktopDocumentViewer")->property("widgetIdKey").toString();
        // Keep the reference unchanged and edit the view settings through YAML.
        again.call("selectWidget",{id});
        const auto original = again.call("selectedWidgetYaml").toString();
        const auto parsed = restored.parseWidgetYaml(original);
        QVERIFY2(parsed["error"].toString().isEmpty(),qPrintable(parsed["error"].toString()));
        auto edited = parsed["widget"].toMap();
        auto view = edited["settings"].toMap();
        view.insert("documentPage",1);
        view.insert("documentScale",3);
        view.insert("documentText",false);
        edited.insert("settings",view);
        const auto editError = again.call("applyWidgetYaml",{"default",id,original,restored.widgetYaml(edited)}).toString();
        QVERIFY2(editError.isEmpty(),qPrintable(editError));
        QTRY_COMPARE(child("desktopDocumentViewer")->property("scaleStep").toInt(),3);
        QVERIFY(!child("desktopDocumentViewer")->property("textOnly").toBool());
        QTRY_COMPARE(child("documentText")->property("text").toString().trimmed(),QString("Second slide"));
        const auto replacement = QUrl::fromLocalFile(QFINDTESTDATA("fixtures/documents/example.docx"));
        QVERIFY(again.call("attachDocument",{id,again.engine.toScriptValue(restored.linkDocument(replacement))}).toBool());
        QTRY_COMPARE(child("desktopDocumentViewer")->property("scaleStep").toInt(),0);
        QVERIFY(!child("desktopDocumentViewer")->property("textOnly").toBool());
        QTRY_VERIFY(child("documentImage")->isVisible());
        QVERIFY2(again.warnings.isEmpty(),qPrintable(again.warnings.join('\n')));
    }

    void documentUnavailableDriveKeepsLink()
    {
        // Use an unassigned letter. Never disconnect a user's mapped drive.
        QSet<QString> mounted;
        for (const auto &drive : QDir::drives())
            mounted.insert(drive.filePath().left(2).toUpper());
        QString letter;
        for (int c = 'Z'; c >= 'D'; --c) {
            const auto candidate = QString(QChar(c)) + ":";
            if (!mounted.contains(candidate)) { letter = candidate; break; }
        }
        if (letter.isEmpty()) QSKIP("All drive letters in use");
        const auto url = QUrl::fromLocalFile(letter + "/what-reader-test/slides.pptx");
        const auto ref = DesktopDocuments::link(url).value("reference").toString();
        QVERIFY(!ref.isEmpty());
        for (int i = 0; i < 2; ++i) {
            const auto result = DesktopDocuments::read(ref, 1, [] { return false; });
            const auto message = result.value("error").toString();
            QVERIFY2(message.contains(letter) && message.contains("reload"), qPrintable(message));
            QVERIFY(!message.contains("slides.pptx"));
            QVERIFY(!result.contains("text"));
            QVERIFY(!result.contains("page"));
        }
    }

    void documentInterruptedReader()
    {
        // The test executable emulates an unresponsive reader only for this
        // child process. A cancel after launch must not wait for it to finish.
        const auto ref = DesktopDocuments::link(QUrl::fromLocalFile(
            QFINDTESTDATA("fixtures/documents/example.docx")))["reference"].toString();
        QVERIFY(!ref.isEmpty());
        QElapsedTimer elapsed;
        elapsed.start();
        int polls = 0;
        qputenv("WHAT_TEST_READER_DELAY","1");
        const auto result = DesktopDocuments::read(ref,0,[&polls] { return ++polls >= 3; });
        qunsetenv("WHAT_TEST_READER_DELAY");
        QVERIFY(result.isEmpty());
        QCOMPARE(polls,3);
        QVERIFY(elapsed.elapsed() < 4000);
    }

    void documentCancellationAndZoom()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy done(&backend,&DesktopBackend::documentReady);
        const auto ref = backend.linkDocument(QUrl::fromLocalFile(
            QFINDTESTDATA("fixtures/documents/example.pptx")))["reference"].toString();
        QVERIFY(!ref.isEmpty());
        for (int n = 0; n < 12; ++n)
            backend.cancelDocument(backend.requestDocument(ref,0));
        Scene scene(backend,"widgets/DocumentWidget.qml",{{"width",520},{"height",440},
            {"widgetSettings",QVariantMap{{"documentRef",ref}}},{"activeOnBoard",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty(),15000);
        QCOMPARE(done.size(),1);
        auto *image = visualChild(scene.window.contentItem(),"documentImage");
        auto *out = visualChild(scene.window.contentItem(),"documentZoomOut");
        auto *in = visualChild(scene.window.contentItem(),"documentZoomIn");
        QVERIFY(image && out && in);
        QTRY_VERIFY(image->isVisible() && image->height() > 50);
        const auto width = image->width();
        QVERIFY(QMetaObject::invokeMethod(out,"clicked"));
        QTRY_VERIFY(image->width() < width && image->x() > 0);
        QVERIFY(QMetaObject::invokeMethod(in,"clicked"));
        QTRY_COMPARE(image->width(),width);
        scene.object->setProperty("activeOnBoard",false);
        QTRY_VERIFY(!image->isVisible());
        QCOMPARE(done.size(),1);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void documentTextPreviewHonoursUnicodeLimit_data()
    {
        QTest::addColumn<QString>("format");
        for (const auto *id : {"utf8", "utf32", "exact", "surrogate", "overflow"})
            QTest::newRow(id) << QString::fromLatin1(id);
    }

    void documentTextPreviewHonoursUnicodeLimit()
    {
        QFETCH(QString, format);
        constexpr int limit = 256 * 1024;
        const QString wide(190000, QChar(0x754c));
        const QString prefix(limit - 1, QLatin1Char('x'));
        const bool truncated = format == "surrogate" || format == "overflow";
        const QString expected = format == "surrogate" ? prefix :
                                 (format == "overflow" || format == "exact") ? QString(limit, QChar(0x754c)) :
                                 wide + "end";
        QByteArray bytes;
        if (format == "utf32") {
            bytes = QByteArray::fromHex("fffe0000") + QByteArray::fromHex("4c750000").repeated(wide.size())
                    + QByteArray::fromHex("650000006e00000064000000");
        } else if (format == "surrogate") {
            bytes = prefix.toUtf8() + QByteArray::fromHex("f09f9a80") + "end";
        } else {
            bytes = expected.toUtf8();
            if (truncated) bytes += "end";
        }
        QTemporaryDir dir;
        QFile file(dir.filePath("notes.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        const auto ref = DesktopDocuments::link(QUrl::fromLocalFile(file.fileName()))["reference"].toString();
        QVERIFY(!ref.isEmpty());
        const auto result = DesktopDocuments::read(ref, 0, [] { return false; });
        QVERIFY2(!result.contains("error"), qPrintable(result["error"].toString()));
        const auto text = result["text"].toString();
        const auto content = text.section("\n\n", 0, 0);
        QCOMPARE(content.size(), expected.size());
        QVERIFY(content == expected);
        QCOMPARE(text.contains("Preview limited"), truncated);
    }

    void documentReaderHandlesPdfAndRejectsFakeReferences()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        QSignalSpy done(&backend,&DesktopBackend::documentReady);
        const auto path = dir.filePath("pages.pdf");
        {
            QPdfWriter pdf(path);
            QPainter painter(&pdf);
            painter.drawText(100,200,"First");
            QVERIFY(pdf.newPage());
            painter.drawText(100,200,"Second");
        }
        const auto ref = backend.linkDocument(QUrl::fromLocalFile(path))["reference"].toString();
        const auto id = backend.requestDocument(ref,1);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(),1,15000);
        QCOMPARE(done.first()[0].toString(),id);
        const auto response = done.takeFirst()[1].toMap();
        QVERIFY2(!response.contains("error"),qPrintable(response["error"].toString()));
        QCOMPARE(response["page"].toInt(),1);
        QCOMPARE(response["count"].toInt(),2);
        const auto image = response["image"].toString().section(',',1);
        QVERIFY(!QImage::fromData(QByteArray::fromBase64(image.toLatin1())).isNull());
        backend.requestDocument(path,0);
        QTRY_COMPARE(done.size(),1);
        QVERIFY(done.takeFirst()[1].toMap().contains("error"));
        const auto missing = backend.linkDocument(QUrl::fromLocalFile(dir.filePath("lost.txt")));
        backend.requestDocument(missing["reference"].toString(),0);
        QTRY_COMPARE(done.size(),1);
        QVERIFY(done.takeFirst()[1].toMap().contains("error"));
    }

    void fullscreenWidgetKeyboardNavigation_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("compact") << QSize(780, 520);
        QTest::newRow("wide") << QSize(1160, 730);
    }

    void fullscreenWidgetKeyboardNavigation()
    {
        QFETCH(QSize, size);
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "Main.qml",
                    {{"visibility", QWindow::Windowed}, {"width", size.width()}, {"height", size.height()}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(), 7000);
        auto *win = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(win);
        auto find = [&](const char *name) { return visualChild(win->contentItem(), name); };
        auto capture = [&](const char *name) {
            const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            const bool software = win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
            if (folder.isEmpty() && !software) return;
            QTest::qWait(120);
            const auto image = win->grabWindow();
            QVERIFY(!image.isNull());
            if (!folder.isEmpty())
                QVERIFY(image.save(folder + "/" + QString(name) + "-" + QString::number(size.width()) + ".png"));
            if (!software) return;
            // The last eight logical pixels are empty studio padding. Scrolled-out
            // pluses and combo arrows must never paint here, including after navigation.
            const auto base = image.pixel(0, image.height() - 1);
            const qreal scale = qreal(image.width()) / win->width();
            const auto start = image.height() - qRound(scale * 8);
            for (int y = start; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    QVERIFY2(image.pixel(x, y) == base, name);
            if (auto *gallery = find("widgetGallery"); gallery && gallery->isVisible()) {
                // The first tile has a top edge followed by empty padding. A
                // misaligned software layer scrolls the edge offscreen at high DPI.
                auto *first = gallery->property("currentItem").value<QQuickItem *>();
                QVERIFY(first);
                const auto top = first->mapToScene({first->width() / 2, 0}) * scale;
                const int x = qRound(top.x());
                const int y = qRound(top.y());
                QVERIFY(image.valid(x, y) && image.valid(x, y + qRound(6 * scale)));
                const auto padding = image.pixel(x, y + qRound(6 * scale));
                bool edge = false;
                for (int dy = 0; dy <= qCeil(2 * scale); ++dy)
                    edge |= image.pixel(x, y + dy) != padding;
                QVERIFY2(edge, "First widget tile was clipped at its top edge");
            }
        };
        auto *button = find("addWidgetFullscreen");
        auto *board = find("widgetBoard");
        QVERIFY(button && board);
        button->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(button->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Space);
        QTRY_VERIFY(find("fullscreenWidgetSearch") && find("fullscreenWidgetSearch")->hasActiveFocus());
        auto *search = find("fullscreenWidgetSearch");
        auto *grid = find("widgetGallery");
        QVERIFY(grid);
        capture("browse");
        QTest::keyClick(win, Qt::Key_Down);
        QTRY_VERIFY(grid->hasActiveFocus());
        QCOMPARE(grid->property("currentIndex").toInt(), 0);
        QTest::keyClick(win, Qt::Key_Right);
        QTRY_COMPARE_WITH_TIMEOUT(grid->property("currentIndex").toInt(), 1, 800);
        QTest::keyClick(win, Qt::Key_Up);
        QTRY_VERIFY(search->hasActiveFocus());
        search->setProperty("text", "Document viewer");
        QTRY_COMPARE(grid->property("count").toInt(), 1);
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_VERIFY(find("fullscreenWidgetProperties"));
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        capture("configure");
        auto *properties = find("fullscreenWidgetProperties");
        QTRY_VERIFY_WITH_TIMEOUT(win->activeFocusItem() &&
                                 (properties->isAncestorOf(win->activeFocusItem()) ||
                                  win->activeFocusItem() == find("studioDone") ||
                                  win->activeFocusItem() == find("studioBack")), 800);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!find("fullscreenWidgetProperties"));
        QTRY_VERIFY_WITH_TIMEOUT(button->hasActiveFocus(), 800);
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void fullscreenWidgetStudioAddsAndEditsWithoutReplacingDrawer()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        Scene scene(backend, "Main.qml", {{"visibility", QWindow::Windowed},{"width",1080},{"height",680}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_VERIFY_WITH_TIMEOUT(!scene.object->property("introRunning").toBool(),7000);
        auto *win = qobject_cast<QQuickWindow *>(scene.object.get());
        QVERIFY(win);
        auto find = [&](const QString &name) { return visualChild(win->contentItem(), name); };
        auto *board = find("widgetBoard");
        auto *button = find("addWidgetFullscreen");
        QVERIFY(board && button && button->isVisible());
        auto click = [&](QQuickItem *item) {
            QTest::mouseClick(win,Qt::LeftButton, Qt::NoModifier, item->mapToScene(item->boundingRect().center()).toPoint());
        };
        const auto capture = [win](const QString &name) {
            const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS");
            if (folder.isEmpty()) return;
            QTest::qWait(250);
            QVERIFY(win->grabWindow().save(folder + "/" + name + ".png"));
        };
        click(button);
        QTRY_VERIFY(find("fullscreenWidgetSearch"));
        capture("gallery");
        auto *grid = find("widgetGallery");
        auto *category = find("galleryCategory1");
        QVERIFY(grid && category && category->isVisible());
        const int fullCount = grid->property("count").toInt();
        click(category);
        QTRY_VERIFY(grid->property("count").toInt() < fullCount);
        find("fullscreenWidgetSearch")->setProperty("text", "no-match-12345");
        QTRY_COMPARE(grid->property("count").toInt(), 0);
        QTRY_VERIFY(find("galleryResetFilters")->isVisible());
        click(find("galleryResetFilters"));
        QTRY_COMPARE(grid->property("count").toInt(), fullCount);
        QCOMPARE(find("galleryCategories")->property("currentIndex").toInt(),0);
        QVERIFY(find("galleryBrowseEntities")->isVisible());
        click(find("galleryBrowseEntities"));
        QTRY_VERIFY(find("studioBack")->isVisible());
        click(find("studioBack"));
        QTRY_VERIFY(find("fullscreenWidgetSearch"));
        find("fullscreenWidgetSearch")->setProperty("text", "Performance");
        QTRY_VERIFY(find("gallery-Performance"));
        click(find("gallery-Performance"));
        QTRY_VERIFY(find("fullscreenWidgetProperties"));
        capture("studio");
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY(!board->property("inspectorOpen").toBool());
        auto *title = find("inspectorTitle");
        QVERIFY(title);
        title->forceActiveFocus();
        title->setProperty("text", "Studio test");
        QVERIFY(QMetaObject::invokeMethod(title, "editingFinished"));
        auto api = scene.engine.newQObject(board);
        QTRY_COMPARE(api.property("selectedWidget").property("title").toString(), "Studio test");
        auto *preset = find("widgetWidthPreset");
        QVERIFY(preset);
        const auto nominal = api.property("selectedWidget").property("width").toInt();
        const auto height = api.property("selectedWidget").property("height").toInt();
        const auto resize = api.property("sizeSelected");
        QVERIFY(resize.isCallable());
        resize.callWithInstance(api, {448, height});
        QTRY_COMPARE(preset->property("currentIndex").toInt(), -1);
        QTRY_VERIFY(preset->property("displayText").toString().contains("448"));
        for (int index : {1, 0}) {
            QVERIFY(QMetaObject::invokeMethod(preset, "activated", Q_ARG(int, index)));
            QTRY_COMPARE(api.property("selectedWidget").property("width").toInt(), index ? 480 : 320);
            QTRY_COMPARE(preset->property("currentIndex").toInt(), index);
        }
        resize.callWithInstance(api, {nominal, height});
        QTRY_VERIFY(preset->property("displayText").toString().contains(QString::number(nominal)));
        click(find("studioBack"));
        QTRY_VERIFY(find("fullscreenWidgetSearch"));
        QTRY_COMPARE(find("fullscreenWidgetSearch")->property("text").toString(), "Performance");
        click(find("galleryCategory1"));
        find("fullscreenWidgetSearch")->setProperty("text", "Monitor");
        QTRY_VERIFY(find("studioEditSelected")->isVisible());
        click(find("studioEditSelected"));
        QTRY_VERIFY(find("fullscreenWidgetProperties"));
        click(find("studioBack"));
        QTRY_VERIFY(find("fullscreenWidgetSearch"));
        QTRY_COMPARE(find("fullscreenWidgetSearch")->property("text").toString(), "Monitor");
        QTRY_VERIFY(find("galleryCategory1")->property("chosen").toBool());
        click(find("studioDone"));
        QTRY_VERIFY(!find("fullscreenWidgetProperties"));
        // A clipped drawer must not leave translated glyphs over the
        // navigation rail. This part of the rail has no picker state.
        const auto *navigation = find("sidebarNavigationGroup");
        QVERIFY(navigation && navigation->isVisible());
        const auto railImage = [&] {
            const auto frame = win->grabWindow();
            const auto scale = double(frame.width()) / win->width();
            const auto area = navigation->mapRectToScene(navigation->boundingRect());
            return frame.copy(QRectF(area.topLeft() * scale, area.size() * scale).toAlignedRect());
        };
        const auto beforeDrawer = railImage();
        QVERIFY(!beforeDrawer.isNull());
        click(find("addWidgetButton"));
        QTRY_VERIFY(board->property("widgetPickerOpen").toBool());
        auto *drawer = board->findChild<QObject *>("widgetPicker");
        QVERIFY(drawer);
        QTRY_COMPARE(drawer->property("reveal").toDouble(), 1.0);
        capture("drawer");
        QVERIFY2(railImage() == beforeDrawer, "Widget picker painted outside the drawer");
        QCOMPARE(board->property("widgetCount").toInt(), 1);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void widgetPickerSupportsCategoriesSearchKeyboardAndBothEntryPoints()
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
        auto *list = picker->findChild<QQuickItem *>("widgetPickerList");
        QVERIFY(search && list);
        auto api = scene.engine.newQObject(board);
        auto snapshot = [&]() { return api.property("getWidgetsSnapshot").callWithInstance(api).toVariant().toList(); };
        auto entry = [&](const QString &name) { return visualChild(list, name); };
        auto click = [&](QQuickItem *item) {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              item->mapToScene(QPointF(item->width()/2, item->height()/2)).toPoint());
        };
        QHash<QString, int> categorySizes;
        for (const auto &value : backend.widgetCatalogue()) {
            const auto row = value.toMap();
            if (row.value("page").toString().isEmpty() && row.value("kind").toString() != "HaEntity")
                ++categorySizes[row.value("pickerCategory").toString()];
        }
        const auto categoryCount = int(categorySizes.size());
        QVERIFY(categorySizes.value("Desktop") > 0 && categorySizes.value("Navigation") > 0);
        click(add);
        QTRY_VERIFY(picker->property("opened").toBool());
        QTRY_COMPARE(list->property("count").toInt(), categoryCount);
        QTRY_VERIFY(entry("pickerCategory-Desktop"));
        QTRY_VERIFY(entry("pickerCount-Desktop"));
        const auto countX = entry("pickerCount-Desktop")->mapToScene(QPointF()).x();
        click(entry("pickerCategory-Desktop"));
        QTRY_COMPARE(list->property("count").toInt(), categoryCount + categorySizes.value("Desktop"));
        QTRY_VERIFY(entry("pickerItem-Performance"));

        QTRY_VERIFY(entry("pickerCount-Desktop"));
        QTRY_COMPARE(entry("pickerCount-Desktop")->mapToScene(QPointF()).x(), countX);

        // Searching also reveals matches in categories the user left closed.
        search->setProperty("text", "LiNk JUMP");
        QTRY_COMPARE(list->property("count").toInt(), 2); // One header and one result.
        QTRY_VERIFY(entry("pickerItem-JumpLink"));
        QTRY_VERIFY(entry("pickerCategory-Navigation"));
        click(entry("pickerCategory-Navigation"));
        QTRY_COMPARE(list->property("count").toInt(), 1);
        search->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(picker->property("opened").toBool());
        QVERIFY(snapshot().isEmpty());
        search->setProperty("text", "navigation");
        QTRY_COMPARE(list->property("count").toInt(), 1 + categorySizes.value("Navigation"));
        search->setProperty("text", "");
        QTRY_COMPARE(list->property("count").toInt(), categoryCount + categorySizes.value("Desktop"));
        QTRY_VERIFY(entry("pickerItem-Performance"));
        QVERIFY(!entry("pickerItem-JumpLink"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        const QStringList kinds = {"Performance", "HomeMarker", "JumpLink", "Profiles"};
        QStringList icons;
        int count = 0;
        for (const auto &kind : kinds) {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
            QTRY_VERIFY(picker->property("opened").toBool());
            QVERIFY(!picker->property("placeAtPointer").toBool());
            QCOMPARE(list->property("count").toInt(), categoryCount + categorySizes.value("Desktop"));
            QVERIFY(picker->property("x").toDouble() >= 0);
            QVERIFY(picker->property("y").toDouble() >= 0);
            QVERIFY(picker->property("x").toDouble() + picker->property("width").toDouble() <= window->width());
            QVERIFY(picker->property("y").toDouble() + picker->property("height").toDouble() <= window->height());
            search->setProperty("text", kind);
            QTRY_VERIFY(entry("pickerItem-" + kind));
            auto *item = entry("pickerItem-" + kind);
            QVERIFY(!item->property("glyphName").toString().isEmpty());
            icons.append(item->property("glyphName").toString());
            QVERIFY(item->isVisible() && item->width() > 0 && item->height() > 0);
            click(item);
            QTRY_VERIFY(!picker->property("visible").toBool());
            QCOMPARE(snapshot().size(), ++count);
            QCOMPARE(snapshot().last().toMap()["kind"].toString(), kind);
        }
        icons.removeDuplicates();
        QCOMPARE(icons.size(), 4);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        search->setProperty("text", "no-such-widget");
        QTRY_COMPARE(list->property("count").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(snapshot().size(), count);
        QVERIFY(picker->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, add->mapToScene(QPointF(20, 18)).toPoint());
        QTRY_VERIFY(picker->property("opened").toBool());
        search->setProperty("text", "Jump link");
        QTRY_COMPARE(list->property("count").toInt(), 2);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Left);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(list->property("count").toInt(), 2);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QCOMPARE(snapshot().size(), ++count);
        QCOMPARE(snapshot().last().toMap()["kind"].toString(), "JumpLink");
        click(add);
        QTRY_VERIFY(picker->property("opened").toBool());
        search->setProperty("text", "HomeMarker");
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
        QTRY_COMPARE(list->property("count").toInt(), 2);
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
        QVERIFY(picker);
        auto *search = picker->findChild<QQuickItem *>("widgetPickerSearch");
        auto *motion = picker->findChild<QObject *>("menuMotion");
        QVERIFY(search && motion);
        // The catalogue can be taller than the space below the pointer. The
        // spawn point stays at the click while the menu fits above the bottom margin.
        const auto anchoredY = [&](double clickY) {
            return qMax(8.0, qMin(clickY, scene.window.height() - picker->property("height").toDouble() - 8.0));
        };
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
            QTRY_COMPARE(picker->property("y").toDouble(), anchoredY(point.y()));
            QVERIFY(!motion->property("active").toBool());
        }
        search->setProperty("text", "jump");
        QTest::qWait(40);
        search->setProperty("text", "");
        QTest::qWait(40);
        QTRY_COMPARE(picker->property("y").toDouble(), anchoredY(180.0));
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
        QCOMPARE(picker->property("y").toDouble(), anchoredY(150.0));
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
        for (const auto &title : {QString("Widget"), QString("Title"), QString("Widget #7"),
                                  QString("Widget temperatures"), QString("Widgets upstairs"), QString("Widget-maker")}) {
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

    void documentDropUsesVisibleGap_data()
    {
        QTest::addColumn<QSize>("viewport");
        QTest::addColumn<QList<QPoint>>("occupied");
        QTest::addColumn<QSize>("obstacleSize");
        QTest::addColumn<QPoint>("point");
        QTest::addColumn<QList<QPoint>>("expected");
        QTest::newRow("diagonal") << QSize(1280, 800) << QList<QPoint>{{80, 480}, {700, 100}}
                                  << QSize(320, 196) << QPoint(360, 240) << QList<QPoint>{{420, 320}};
        QTest::newRow("large-diagonal") << QSize(1280, 920) << QList<QPoint>{{80, 460}, {700, 100}}
                                        << QSize(352, 386) << QPoint(410, 330) << QList<QPoint>{{460, 520}};
        QTest::newRow("wrap-batch") << QSize(1280, 900) << QList<QPoint>{{160, 340}}
                                    << QSize(352, 386) << QPoint(640, 100) << QList<QPoint>{{640, 100}, {640, 500}};
        QTest::newRow("partial-last-row") << QSize(1080, 850) << QList<QPoint>{{600, 500}}
                                          << QSize(320, 196) << QPoint(40, 40)
                                          << QList<QPoint>{{40, 40}, {520, 40}, {40, 440}};
        // Both axes must move to put the existing widget in the empty fourth cell.
        QTest::newRow("blocked-partial-row") << QSize(1080, 850) << QList<QPoint>{{540, 420}}
                                             << QSize(320, 196) << QPoint(120, 40)
                                             << QList<QPoint>{{60, 20}, {540, 20}, {60, 420}};
        // Six columns hit the first obstacle, four columns hit the second.
        QTest::newRow("intermediate-width") << QSize(2912, 850) << QList<QPoint>{{2440, 60}, {1000, 440}}
                                            << QSize(320, 196) << QPoint(40, 40)
                                            << QList<QPoint>{{40, 40}, {520, 40}, {1000, 40}, {1480, 40}, {1960, 40},
                                                             {40, 440}, {520, 440}};
    }

    void documentDropUsesVisibleGap()
    {
        QFETCH(QSize, viewport);
        QFETCH(QList<QPoint>, occupied);
        QFETCH(QSize, obstacleSize);
        QFETCH(QPoint, point);
        QFETCH(QList<QPoint>, expected);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = scene.object.get();
        QTRY_VERIFY(board->property("profileReady").toBool());
        scene.window.resize(viewport);
        scene.window.contentItem()->setSize(viewport);
        board->setProperty("snapToGrid", true);
        board->setProperty("gridSize", 20);
        scene.call("setViewZoom", {1.0});
        scene.call("centerOnWorldPoint", {viewport.width() / 2, viewport.height() / 2});
        // Use fixed rectangles so an unrelated change to the default widget size
        // cannot eliminate the diagonal opening this fixture is meant to exercise.
        QVariantList obstacles;
        for (const auto pos : occupied)
            obstacles.append(QVariantMap{{"idKey", QString::number(obstacles.size() + 1)}, {"kind", "Performance"},
                {"posX", pos.x()}, {"posY", pos.y()}, {"w", obstacleSize.width()}, {"h", obstacleSize.height()}});
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(obstacles), false});
        const auto initial = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(initial.size(), occupied.size());
        for (int i = 0; i < initial.size(); ++i) {
            const auto item = initial.at(i).toMap();
            QCOMPARE(QPoint(item["posX"].toInt(), item["posY"].toInt()), occupied.at(i));
            QCOMPARE(QSize(item["w"].toInt(), item["h"].toInt()), obstacleSize);
        }
        QList<QUrl> urls;
        for (int i = 0; i < expected.size(); ++i) {
            QFile text(directory.filePath(QStringLiteral("sample%1.txt").arg(i)));
            QVERIFY(text.open(QIODevice::WriteOnly));
            text.write("Document");
            urls.append(QUrl::fromLocalFile(text.fileName()));
        }
        QMimeData data;
        data.setUrls(urls);
        QDragEnterEvent enter(point, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&scene.window, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(point, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&scene.window, &drop);
        QVERIFY(drop.isAccepted());
        QCOMPARE(board->property("offsetX").toDouble(), 0.);
        QCOMPARE(board->property("offsetY").toDouble(), 0.);
        QCOMPARE(board->property("zoom").toDouble(), 1.);
        const auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), occupied.size() + expected.size());
        for (int i = 0; i < expected.size(); ++i) {
            const auto document = widgets.at(occupied.size() + i).toMap();
            QCOMPARE(document["kind"].toString(), QString("Document"));
            QCOMPARE(document["posX"].toDouble(), double(expected.at(i).x()));
            QCOMPARE(document["posY"].toDouble(), double(expected.at(i).y()));
            QVERIFY(!document["settings"].toMap()["documentRef"].toString().isEmpty());
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void documentDropAtCoordinateLimit_data()
    {
        QTest::addColumn<int>("direction");
        QTest::newRow("positive") << 1;
        QTest::newRow("negative") << -1;
    }

    void documentDropAtCoordinateLimit()
    {
        QFETCH(int, direction);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = scene.object.get();
        QTRY_VERIFY(board->property("profileReady").toBool());
        const QSize viewport(1280, 850);
        scene.window.resize(viewport);
        scene.window.contentItem()->setSize(viewport);
        constexpr int limit = 10000000, grid = 24;
        const int edge = direction * (limit / grid * grid);
        board->setProperty("snapToGrid", true);
        board->setProperty("gridSize", grid);
        scene.call("setViewZoom", {1.0});
        // Pan past the last legal grid point. The closest valid batch origin
        // would put a viewer directly over this widget.
        scene.call("centerOnWorldPoint", {direction * (limit + 640), direction * (limit + 425)});
        const QVariantList obstacles{QVariantMap{{"idKey", "edge"}, {"kind", "Performance"},
            {"posX", edge}, {"posY", edge}, {"w", 320}, {"h", 196}}};
        scene.call("applyWidgetsSnapshot", {scene.engine.toScriptValue(obstacles), false});
        QVariantList urls;
        for (int i = 0; i < 4; ++i) {
            QFile text(directory.filePath(QStringLiteral("sample%1.txt").arg(i)));
            QVERIFY(text.open(QIODevice::WriteOnly));
            text.write("Document");
            urls.append(QUrl::fromLocalFile(text.fileName()));
        }
        QCOMPARE(scene.call("dropDocuments", {scene.engine.toScriptValue(urls), 640, 425}).toInt(), 4);
        const auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), 5);
        const QPointF offset(board->property("offsetX").toDouble(), board->property("offsetY").toDouble());
        const QRectF screen(QPointF(), viewport);
        QCOMPARE(board->property("zoom").toDouble(), 1.);
        QList<QRectF> occupied{QRectF(edge, edge, 320, 196)};
        for (int i = 1; i < widgets.size(); ++i) {
            const auto item = widgets.at(i).toMap();
            const int x = item["posX"].toInt(), y = item["posY"].toInt();
            QVERIFY(x >= -limit && x <= limit && y >= -limit && y <= limit);
            QCOMPARE(x % grid, 0);
            QCOMPARE(y % grid, 0);
            const QRectF rect(x, y, item["w"].toDouble(), item["h"].toDouble());
            QVERIFY(screen.contains(rect.translated(-offset)));
            for (const auto &other : occupied)
                QVERIFY(!rect.adjusted(-16, -16, 16, 16).intersects(other));
            occupied.append(rect);
        }
        QVERIFY(scene.call("flushAutoSave").toBool());
        QVERIFY(backend.flushPendingWrites());
        DesktopBackend reopened(nullptr, directory.path());
        const auto saved = reopened.loadProfile("default")["widgets"].toList();
        QCOMPARE(saved.size(), widgets.size());
        for (int i = 1; i < saved.size(); ++i) {
            const auto item = saved.at(i).toMap();
            QCOMPARE(QPointF(item["posX"].toDouble(), item["posY"].toDouble()), occupied.at(i).topLeft());
            QVERIFY(!item["settings"].toMap()["documentRef"].toString().isEmpty());
        }
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
    }

    void pickerKeepsWidgetsVisibleAtEdges()
    {
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        Scene scene(backend);
        QVERIFY2(scene.object, qPrintable(scene.errors));
        auto *board = scene.object.get();
        QTRY_VERIFY(board->property("profileReady").toBool());
        auto *picker = board->findChild<QObject *>("widgetPicker");
        QVERIFY(picker);
        auto *search = picker->findChild<QQuickItem *>("widgetPickerSearch");
        QVERIFY(search);
        const auto add = [&](QPoint point, const QString &query) {
            QTest::mouseClick(&scene.window, Qt::RightButton, Qt::NoModifier, point);
            QTRY_VERIFY(picker->property("opened").toBool());
            search->setProperty("text", query);
            QTRY_VERIFY(visualChild(scene.window.contentItem(), "pickerItem-" + query));
            search->forceActiveFocus();
            QTest::keyClick(&scene.window, Qt::Key_Return);
            QTRY_VERIFY(!picker->property("visible").toBool());
        };
        const auto onScreen = [&](const QVariantMap &widget) {
            const auto zoom = board->property("zoom").toDouble();
            return QRectF(widget["posX"].toDouble() * zoom - board->property("offsetX").toDouble(),
                          widget["posY"].toDouble() * zoom - board->property("offsetY").toDouble(),
                          widget["w"].toDouble() * zoom, widget["h"].toDouble() * zoom);
        };
        board->setProperty("snapToGrid", false);
        scene.call("setViewZoom", {1.0});
        scene.call("centerOnWorldPoint", {640, 400});
        add({1190, 125}, "Performance");
        add({1182, 116}, "Performance");
        auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), 2);
        const auto first = onScreen(widgets.first().toMap());
        const auto second = onScreen(widgets.last().toMap());
        const QRectF screen(0, 0, 1280, 800);
        QVERIFY(screen.contains(first) && screen.contains(second));
        QVERIFY(!first.intersects(second));
        QCOMPARE(first.y(), 125.);
        QCOMPARE(board->property("offsetX").toDouble(), 0.);
        QCOMPARE(board->property("offsetY").toDouble(), 0.);

        // Reserve space for the inspector that opens after choosing Document.
        board->setProperty("inspectorGlowRect", QRectF(1280, 0, 344, 800));
        board->setProperty("snapToGrid", true);
        scene.call("setViewZoom", {1.5});
        scene.call("centerOnWorldPoint", {-1200, 1700});
        add({1270, 790}, "Document");
        widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), 3);
        const auto last = widgets.last().toMap();
        QVERIFY(board->property("inspectorOpen").toBool());
        QVERIFY(QRectF(0, 0, 936, 800).contains(onScreen(last)));
        const int grid = board->property("gridSize").toInt();
        QCOMPARE(last["posX"].toInt() % grid, 0);
        QCOMPARE(last["posY"].toInt() % grid, 0);
        QCOMPARE(board->property("zoom").toDouble(), 1.5);
        QVERIFY2(scene.warnings.isEmpty(), qPrintable(scene.warnings.join('\n')));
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
        auto *search = picker->findChild<QQuickItem *>("widgetPickerSearch");
        QVERIFY(search);
        search->setProperty("text", "Jump link");
        QTRY_VERIFY(visualChild(scene.window.contentItem(), "pickerItem-JumpLink"));
        search->forceActiveFocus();
        QTest::keyClick(&scene.window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        const auto widgets = scene.call("getWidgetsSnapshot").toVariant().toList();
        QCOMPARE(widgets.size(), 1);
        const auto widget = widgets.first().toMap();
        QCOMPARE(widget["kind"].toString(), "JumpLink");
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

QTEST_MAIN_WRAPPER(ChuffHudTests,
    if (argc == 3 && QByteArray(argv[1]) == "--what-document-reader" && qEnvironmentVariableIsSet("WHAT_TEST_READER_DELAY"))
        QThread::msleep(10000);
    if (const int result = DesktopDocuments::runHelper(argc, argv); result >= 0) return result;
    QTEST_MAIN_SETUP()
)
#include "desktop_tests.moc"
