#include "modules/flux/FluxControls.h"

#include <QtTest>
#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <windows.h>

namespace {
constexpr UINT settingsMessage = WM_USER + 100;
struct Received {
    HWND window = nullptr;
    UINT message = 0;
    WPARAM id = 0;
    LPARAM key = 0;
    int count = 0;
};
Received received;

LRESULT CALLBACK fixtureWindow(HWND window, UINT message, WPARAM id, LPARAM key) {
    if (message == WM_HOTKEY || message == settingsMessage) {
        received = {window, message, id, key, received.count + 1};
        return 0;
    }
    return DefWindowProcW(window, message, id, key);
}
}

class FluxControlsTests : public QObject {
    Q_OBJECT
    HWND main = nullptr;
    HWND note = nullptr;

private slots:
    void initTestCase() {
        WNDCLASSW definition{};
        definition.lpszClassName = L"ytWindow";
        definition.hInstance = GetModuleHandleW(nullptr);
        definition.lpfnWndProc = fixtureWindow;
        QVERIFY(RegisterClassW(&definition));
        main = CreateWindowW(L"ytWindow", L"f.lux: test schedule", WS_POPUP, 0, 0, 1, 1,
                             nullptr, nullptr, definition.hInstance, nullptr);
        QVERIFY(main);
        // Even with an identical title, an owned popup is never the command target.
        note = CreateWindowW(L"ytWindow", L"f.lux: test schedule", WS_POPUP, 0, 0, 1, 1,
                             main, nullptr, definition.hInstance, nullptr);
        QVERIFY(note);
    }
    void cleanupTestCase() {
        if (note) DestroyWindow(note);
        if (main) DestroyWindow(main);
        UnregisterClassW(L"ytWindow", GetModuleHandleW(nullptr));
    }
    void commands_data() {
        QTest::addColumn<QString>("operation");
        QTest::addColumn<int>("message");
        QTest::addColumn<int>("id");
        QTest::addColumn<int>("key");
        QTest::addColumn<int>("modifiers");
        QTest::newRow("brighter") << QString("brighter") << WM_HOTKEY << 1 << VK_PRIOR << MOD_ALT;
        QTest::newRow("dimmer") << QString("dimmer") << WM_HOTKEY << 2 << VK_NEXT << MOD_ALT;
        QTest::newRow("cooler") << QString("cooler") << WM_HOTKEY << 3 << VK_PRIOR << (MOD_ALT | MOD_SHIFT);
        QTest::newRow("warmer") << QString("warmer") << WM_HOTKEY << 4 << VK_NEXT << (MOD_ALT | MOD_SHIFT);
        QTest::newRow("disable") << QString("toggle_disable") << WM_HOTKEY << 5 << VK_END << MOD_ALT;
        QTest::newRow("darkroom") << QString("toggle_darkroom") << WM_HOTKEY << 6 << VK_END << (MOD_ALT | MOD_SHIFT);
        QTest::newRow("grayscale") << QString("toggle_grayscale") << WM_HOTKEY << 7 << VK_END << MOD_WIN;
        QTest::newRow("settings") << QString("open_settings") << int(settingsMessage) << 0 << 0 << 0;
    }
    void commands() {
        QFETCH(QString, operation);
        QFETCH(int, message);
        QFETCH(int, id);
        QFETCH(int, key);
        QFETCH(int, modifiers);
        received = {};
        const auto result = FluxControls::dispatchToFixture(operation);
        QVERIFY2(result.isEmpty(), qPrintable(result));
        QTRY_COMPARE(received.count, 1);
        QCOMPARE(received.window, main);
        QCOMPARE(received.message, UINT(message));
        QCOMPARE(received.id, WPARAM(id));
        QCOMPARE(received.key, MAKELPARAM(modifiers, key));
    }
    void refusesUnknownAndCancelled() {
        received = {};
        QVERIFY(!FluxControls::dispatchToFixture("anything").isEmpty());
        QVERIFY(!FluxControls::dispatchToFixture("warmer", [] { return true; }).isEmpty());
        int authorizationChecks = 0;
        QVERIFY(!FluxControls::dispatchToFixture("open_settings", [&] { return ++authorizationChecks > 1; }).isEmpty());
        QCOMPARE(authorizationChecks, 2);
        QCoreApplication::processEvents();
        QCOMPARE(received.count, 0);
    }
    void retriesTransientIdentityRead() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("test-image.dll");
        // Every check uses this test process's same PID and creation time.
        QVERIFY(FluxControls::fixtureFileVersion(path).isEmpty());
        const auto library = GetModuleHandleW(L"kernel32.dll");
        QVERIFY(library);
        wchar_t dll[MAX_PATH]{};
        const auto length = GetModuleFileNameW(library, dll, MAX_PATH);
        QVERIFY(length && length < MAX_PATH);
        QVERIFY(QFile::copy(QString::fromWCharArray(dll, int(length)), path));
        const auto version = FluxControls::fixtureFileVersion(path);
        QVERIFY(!version.isEmpty());
        // A completed version mismatch stays cached for the lifetime of the process.
        QVERIFY(QFile::remove(path));
        QCOMPARE(FluxControls::fixtureFileVersion(path), version);
    }
    void refusesAmbiguousAndMissingWindow() {
        received = {};
        const auto second = CreateWindowW(L"ytWindow", L"f.lux: another main", WS_POPUP, 0, 0, 1, 1,
                                          nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        QVERIFY(second);
        {
            const auto cleanup = qScopeGuard([second] { DestroyWindow(second); });
            QVERIFY(FluxControls::dispatchToFixture("cooler").contains("Multiple"));
        }
        QVERIFY(SetWindowTextW(main, L"f.lux note"));
        const auto restore = qScopeGuard([this] { SetWindowTextW(main, L"f.lux: test schedule"); });
        QVERIFY(!FluxControls::dispatchToFixture("cooler").isEmpty());
        QCoreApplication::processEvents();
        QCOMPARE(received.count, 0);
    }
};

QTEST_GUILESS_MAIN(FluxControlsTests)
#include "flux_controls_tests.moc"
