#include "modules/desktop/WhatDesktop.h"
#include "modules/desktop/DesktopBackend.h"
#include "modules/desktop/DesktopWindowPlacement.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJSValue>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QFont>
#include <QFontDatabase>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

class DesktopModuleTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
#ifdef Q_OS_WIN
        // Offscreen/isolated desktop runs do not always enumerate system fonts.
        const auto fonts = qEnvironmentVariable("SystemRoot") + "/Fonts/";
        for (const auto *name : {"segoeui.ttf", "seguisb.ttf", "segoeuib.ttf"})
            QFontDatabase::addApplicationFont(fonts + name);
#endif
    }
    void optInAndProfileIsolation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        QVERIFY(!module.enabled());
        QVERIFY(!module.openOnStart());
        QVERIFY(!module.running());
        QVERIFY(!module.open());
        QVERIFY(!QDir(module.profileDirectory()).exists());
        module.setEnabled(true);
        module.setOpenOnStart(true);
        module.setWindowed(true);
        QVERIFY2(module.running(), qPrintable(module.lastError()));
        QVERIFY(module.window()->isVisible());
        module.shutdown();
        settings.sync();
        WhatDesktop restored(settings, dir.path(), true);
        QVERIFY(restored.enabled());
        QVERIFY(restored.openOnStart());
        QVERIFY(restored.windowed());
        QCOMPARE(restored.profileDirectory(), dir.filePath("desktop"));
    }


    void taskbarActionsRestoreExistingCanvas() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.performIconAction("front");
        QVERIFY(!module.running());
        module.setEnabled(true);
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QObject *>();
        QVERIFY(board);
        const auto bounds = window->geometry();
        module.performIconAction("toggle");
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        module.performIconAction("toggle");
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        QCOMPARE(module.window(), window);
        QCOMPARE(window->geometry(), bounds);
        module.performIconAction("edit");
        QVERIFY(board->property("editMode").toBool());
        module.performIconAction("minimise");
        QTRY_COMPARE(window->visibility(), QWindow::Minimized);
        module.performIconAction("front");
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        module.performIconAction("invalid");
        QCOMPARE(module.window(), window);
        module.performIconAction("close");
        QTRY_VERIFY(!module.running());
        QVERIFY(module.enabled());
        module.performIconAction("edit");
        QVERIFY(module.running());
        QTRY_VERIFY_WITH_TIMEOUT(!module.window()->property("introRunning").toBool(), 8000);
        QVERIFY(module.window()->property("workspaceBoard").value<QObject *>()->property("editMode").toBool());
        module.setEnabled(false);
        module.performIconAction("edit");
        QVERIFY(!module.running());
    }

    void layoutModeButtonAndTemporaryControl() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        auto *window = module.window();
        QVERIFY(window);
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QObject *>();
        QVERIFY(board);
        QVERIFY(!board->property("editing").toBool());
        auto *button = window->findChild<QObject *>("desktopEditButton");
        QVERIFY(button);
        QCOMPARE(button->property("text").toString(), QString("Edit"));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(board->property("editing").toBool());
        QCOMPARE(button->property("text").toString(), QString("Done"));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(!board->property("editing").toBool());
        QTest::keyPress(window, Qt::Key_Control);
        QVERIFY(board->property("editing").toBool());
        QTest::keyRelease(window, Qt::Key_Control);
        QVERIFY(!board->property("editing").toBool());
        QTest::keyPress(window, Qt::Key_Control);
        QEvent deactivate(QEvent::WindowDeactivate);
        QCoreApplication::sendEvent(window, &deactivate);
        QVERIFY(!board->property("editing").toBool());
    }

    void mainWhatWindowLightsItsDesktopFootprint() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        auto *desktop = module.window();
        QVERIFY(desktop);
        QTRY_VERIFY_WITH_TIMEOUT(!desktop->property("introRunning").toBool(), 8000);
        QQuickWindow main;
        module.setMainWindow(&main);
        main.setGeometry(80, 100, 520, 400);
        main.show();
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == "windows")
            SetWindowPos(reinterpret_cast<HWND>(main.winId()), HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
        QTRY_COMPARE(desktop->property("mainWindowGlow").toRectF().size(), QSizeF(520, 400));
        main.setPosition(150, 170);
        QTRY_COMPARE(desktop->property("mainWindowGlow").toRectF().topLeft(), QPointF(desktop->mapFromGlobal(main.position())));
        main.hide();
        QTRY_VERIFY(desktop->property("mainWindowGlow").toRectF().isEmpty());
        module.setMainWindow(nullptr);
    }

    void canvasCloseKeepsWhatAliveAndPreservesProfiles() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        QSignalSpy quitting(qApp, &QCoreApplication::aboutToQuit);
        QVERIFY2(module.open(true), qPrintable(module.lastError()));
        auto *window = module.window();
        QVERIFY(window);
        QCOMPARE(window->title(), QString("WHAT Desktop"));
        QTRY_VERIFY(window->findChild<QObject *>("desktopStartupTitle"));
        auto *title = window->findChild<QObject *>("desktopStartupTitle");
        QCOMPARE(title->property("font").value<QFont>().family(), QString("Segoe UI"));
        QVERIFY(window->findChild<QObject *>("desktopStartupLogo"));
        if (qEnvironmentVariableIsSet("WHAT_DESKTOP_PREVIEW")) {
            QTest::qWait(150);
            QVERIFY(window->grabWindow().save(qEnvironmentVariable("WHAT_DESKTOP_PREVIEW") + ".startup.png"));
        }
        QTRY_VERIFY_WITH_TIMEOUT(!window->property("introRunning").toBool(), 8000);
        auto *board = window->property("workspaceBoard").value<QQuickItem *>();
        QVERIFY(board);
        QTRY_VERIFY(board->property("_loadedAfterSplash").toBool());
        auto *engine = qmlEngine(window);
        auto *backend = qobject_cast<DesktopBackend *>(engine->rootContext()->contextProperty("backendManager").value<QObject *>());
        QVERIFY(backend);
        QVERIFY(backend->saveSetting("ui.accent", "#aabbcc"));
        auto boardScript = engine->newQObject(board);
        boardScript.property("addWidget").callWithInstance(boardScript, {"Performance", 300, 260});
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        // Content timers must stop when the native desktop window is minimised.
        QObject *performance = nullptr;
        const auto findPerformance = [&](const auto &self, QQuickItem *item) -> QObject * {
            if (item->metaObject()->indexOfProperty("fpsRendered") >= 0) return item;
            for (auto *child : item->childItems())
                if (auto *found = self(self, child)) return found;
            return nullptr;
        };
        QTRY_VERIFY(performance = findPerformance(findPerformance, window->contentItem()));
        QTRY_VERIFY(performance->property("sampling").toBool());
        module.minimise();
        QTRY_VERIFY(!performance->property("sampling").toBool());
        QVERIFY(module.open(true));
        QTRY_VERIFY(performance->property("sampling").toBool());
        if (qEnvironmentVariableIsSet("WHAT_DESKTOP_PREVIEW")) {
            QTest::qWait(400);
            QVERIFY(window->grabWindow().save(qEnvironmentVariable("WHAT_DESKTOP_PREVIEW")));
        }
        QVERIFY(module.flush());
        auto *sameWindow = module.window();
        QVERIFY(module.open(false));
        QCOMPARE(module.window(), sameWindow);
        module.close();
        QTRY_VERIFY_WITH_TIMEOUT(!module.running(), 8000);
        QCOMPARE(quitting.size(), 0);
        QVERIFY(module.enabled());
        QVERIFY(QFile::exists(dir.filePath("desktop/global.yaml")));
        QVERIFY2(module.open(true), qPrintable(module.lastError()));
        QTRY_VERIFY_WITH_TIMEOUT(!module.window()->property("introRunning").toBool(), 8000);
        engine = qmlEngine(module.window());
        backend = qobject_cast<DesktopBackend *>(engine->rootContext()->contextProperty("backendManager").value<QObject *>());
        QCOMPARE(backend->loadSetting("ui.accent").toString(), QString("#aabbcc"));
        board = module.window()->property("workspaceBoard").value<QQuickItem *>();
        QTRY_COMPARE(board->property("widgetCount").toInt(), 1);
        module.setEnabled(false);
        QVERIFY(!module.running());
        QVERIFY(!module.enabled());
        QVERIFY(QFile::exists(dir.filePath("desktop/global.yaml")));
        QCOMPARE(quitting.size(), 0);
    }

    void failedProfileDirectoryReportsIssue() {
        QTemporaryDir dir;
        QFile obstruction(dir.filePath("desktop"));
        QVERIFY(obstruction.open(QIODevice::WriteOnly));
        obstruction.write("preserve me");
        obstruction.close();
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        WhatDesktop module(settings, dir.path(), true);
        module.setEnabled(true);
        QVERIFY(!module.open());
        QVERIFY(!module.lastError().isEmpty());
        QVERIFY(!module.running());
        QVERIFY(obstruction.open(QIODevice::ReadOnly));
        QCOMPARE(obstruction.readAll(), QByteArray("preserve me"));
    }

    void nativeDesktopRetainsTaskbarWindow() {
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() != "windows") QSKIP("Requires the native Windows platform");
        QQuickWindow window;
        DesktopWindowPlacement placement;
        placement.setMainWindow(&window);
        placement.stickyFullscreen();
        QTRY_VERIFY(window.isVisible());
        const auto hwnd = reinterpret_cast<HWND>(window.winId());
        QVERIFY(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_APPWINDOW);
        QVERIFY(!(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_TOPMOST)));
        QVERIFY(!GetParent(hwnd));
        QVERIFY(!GetWindow(hwnd, GW_OWNER));
        QCOMPARE(window.geometry(), window.screen()->availableGeometry());
        placement.minimize();
        QTRY_COMPARE(window.visibility(), QWindow::Minimized);
        placement.showNormal();
        QTRY_COMPARE(window.visibility(), QWindow::Windowed);
        QVERIFY(!(window.flags() & Qt::FramelessWindowHint));
        placement.stickyFullscreen();
        QVERIFY(window.flags() & Qt::FramelessWindowHint);
        QVERIFY(!(GetWindowLongPtrW(reinterpret_cast<HWND>(window.winId()), GWL_EXSTYLE) & WS_EX_TOPMOST));
#else
        QSKIP("Windows desktop placement");
#endif
    }
};
QTEST_MAIN(DesktopModuleTests)
#include "desktop_module_tests.moc"
