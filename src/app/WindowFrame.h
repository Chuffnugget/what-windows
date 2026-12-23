#pragma once
#include <windows.h>
#include <dwmapi.h>
#include "WindowActivation.h"
#include <functional>
#include <optional>
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

// Retain Windows sizing/snap styles while WHAT paints the entire client frame.
// No ToolWindow flag: the ordinary taskbar button and Alt+Tab entry are retained.
class WindowFrame final : public QAbstractNativeEventFilter {
    HWND handle;
    std::optional<bool> appliedAnimations;

public:
    std::function<void()> openRequested;
    std::function<void()> alreadyRunningRequested;
    std::function<bool()> prepareForExit;
    std::function<void(const QString &)> transitionRequested;

    explicit WindowFrame(HWND window) : handle(window) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        SetPropW(handle, L"WHAT.MainWindow", reinterpret_cast<HANDLE>(1));
        SetPropW(handle, L"WHAT.InstallerQuit", reinterpret_cast<HANDLE>(1));
        SetWindowLongPtrW(handle, GWL_STYLE,
                          GetWindowLongPtrW(handle, GWL_STYLE) | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU |
                              WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
        SetWindowPos(handle, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    void setAnimationsEnabled(bool enabled) {
        // UI refreshes include every sensor update. Only cross into the
        // desktop compositor when this window's preference actually changes.
        if (appliedAnimations == enabled)
            return;
        const BOOL disabled = !enabled;
        if (SUCCEEDED(DwmSetWindowAttribute(handle, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled))))
            appliedAnimations = enabled;
    }

    ~WindowFrame() override {
        RemovePropW(handle, L"WHAT.InstallerQuit");
        RemovePropW(handle, L"WHAT.MainWindow");
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray &, void *message, qintptr *result) override {
        auto *msg = static_cast<MSG *>(message);
        if (msg->hwnd != handle)
            return false;
        if (msg->message == WM_DWMCOMPOSITIONCHANGED)
            appliedAnimations.reset();
        if (msg->message == whatInstallerQuitMessage()) {
            // Finish this native callback before exiting the event loop. Normal
            // stack destruction still saves settings and disposes the workers.
            QTimer::singleShot(0, QCoreApplication::instance(), [prepare = prepareForExit] {
                if (!prepare || prepare()) QCoreApplication::exit(0);
            });
            if (result)
                *result = 0;
            return true;
        }
        if (msg->message == whatOpenWindowMessage() && openRequested) {
            openRequested();
            if (msg->wParam == 1 && alreadyRunningRequested)
                alreadyRunningRequested();
            if (result)
                *result = 0;
            return true;
        }
        if (msg->message == WM_SYSCOMMAND && transitionRequested) {
            const auto command = msg->wParam & 0xfff0;
            if (command == SC_MINIMIZE || command == SC_MAXIMIZE || command == SC_RESTORE) {
                if (command == SC_RESTORE && IsIconic(handle) && openRequested)
                    openRequested();
                else
                    transitionRequested(command == SC_MINIMIZE   ? "minimise"
                                        : command == SC_MAXIMIZE ? "maximise"
                                                                 : "restore");
                if (result)
                    *result = 0;
                return true;
            }
        }
        if (msg->message == WM_NCCALCSIZE) {
            if (IsZoomed(handle)) {
                MONITORINFO monitor{sizeof(MONITORINFO)};
                if (GetMonitorInfoW(MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST), &monitor))
                    *reinterpret_cast<RECT *>(msg->lParam) = monitor.rcWork;
            }
            *result = 0;
            return true;
        }
        // The QML edge handles and startSystemMove own hit testing. Do not let
        // the invisible Windows caption intercept WHAT's custom window buttons.
        if (msg->message == WM_NCHITTEST) {
            *result = HTCLIENT;
            return true;
        }
        return false;
    }
};
