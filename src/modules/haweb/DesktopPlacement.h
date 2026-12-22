#pragma once
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QEvent>
#include <QHash>
#include <QPointer>
#include <QScopedValueRollback>
#include <QTimer>
#include <QWindow>
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>

// Keep a normal top-level window immediately above Explorer's desktop. This
// avoids cross-process SetParent, which can reset the app's DPI awareness.
// Only WHAT's window is changed; Explorer and wallpaper settings stay intact.
class DesktopPlacement final : public QObject, public QAbstractNativeEventFilter {
public:
    explicit DesktopPlacement(QObject *parent, bool supportsOverlay = false)
        : QObject(parent), supportsOverlay(supportsOverlay) {
        pending.setSingleShot(true);
        connect(&pending, &QTimer::timeout, this, [this] { place(); });
    }

    ~DesktopPlacement() override {
        detach();
    }

    static HWND foregroundWindow() {
        // A private desktop may have an active window but no system foreground.
        const auto foreground = GetForegroundWindow();
        return GetAncestor(foreground ? foreground : GetActiveWindow(), GA_ROOT);
    }

    bool raised() const {
        if (!overlay) return false;
        const auto current = foregroundWindow();
        return !current || belongsToCanvas(current);
    }

    void bringToFront(HWND current) {
        if (!window || !supportsOverlay)
            return;
        rememberPrevious(current);
        overlay = true;
        window->requestActivate();
        window->raise();
        repairOverlayOrder();
        pending.start(0);
    }

    void dismiss() {
        if (!overlay) return;
        const auto target = previous;
        const bool restore = belongsToCanvas(foregroundWindow()) && previousThread &&
            GetWindowThreadProcessId(target, nullptr) == previousThread &&
            IsWindowVisible(target) && !IsIconic(target) && IsWindowEnabled(target);
        clearOverlay();
        place();
        if (restore && belongsToCanvas(foregroundWindow())) {
            if (GetWindowThreadProcessId(target, nullptr) == GetCurrentThreadId())
                SetActiveWindow(target);
            else
                SetForegroundWindow(target);
        }
    }

    void attach(QWindow *target) {
        if (window == target)
            return;
        detach();
        window = target;
        if (!window)
            return;
        // Create the HWND before installing the native filter. Calling winId()
        // from that filter can recursively create a window during WM_CREATE.
        bindHandle();
        window->installEventFilter(this);
        QCoreApplication::instance()->installNativeEventFilter(this);
        for (const auto range : {qMakePair(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND),
                                 qMakePair(EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER)}) {
            const auto hook =
                SetWinEventHook(range.first, range.second, nullptr, changed, 0, 0, WINEVENT_OUTOFCONTEXT);
            if (hook)
                hooks.insert(hook, this);
        }
        place();
    }

    void detach() {
        pending.stop();
        clearOverlay();
        if (own && supportsOverlay)
            RemoveWindowSubclass(own, canvasProcedure, reinterpret_cast<UINT_PTR>(this));
        for (auto it = hooks.begin(); it != hooks.end();) {
            if (it.value() == this) {
                UnhookWinEvent(it.key());
                it = hooks.erase(it);
            } else
                ++it;
        }
        if (window)
            window->removeEventFilter(this);
        QCoreApplication::instance()->removeNativeEventFilter(this);
        window = nullptr;
        own = nullptr;
    }

private:
    inline static QHash<HWINEVENTHOOK, DesktopPlacement *> hooks;
    QPointer<QWindow> window;
    QTimer pending;
    HWND shell = nullptr;
    HWND own = nullptr;
    HWND previous = nullptr;
    DWORD previousThread = 0;
    bool overlay = false;
    bool placing = false;
    bool showingDesktop = false;
    const bool supportsOverlay;

    void clearOverlay() {
        overlay = false;
        previous = nullptr;
        previousThread = 0;
    }

    bool belongsToCanvas(HWND hwnd) const {
        return hwnd && (hwnd == own || GetAncestor(hwnd, GA_ROOTOWNER) == own);
    }

    void rememberPrevious(HWND current) {
        if (belongsToCanvas(current)) return;
        previous = current;
        previousThread = current ? GetWindowThreadProcessId(current, nullptr) : 0;
    }

    // A successful HWND_TOP request can leave the keyboard-focused canvas
    // below the previous app. Repair only an activation that we actually won.
    bool overlayObscured() const {
        if (!overlay || !own || foregroundWindow() != own || GetFocus() != own ||
            !previousThread || GetWindowThreadProcessId(previous, nullptr) != previousThread ||
            !IsWindowVisible(previous) || IsIconic(previous) ||
            (GetWindowLongPtrW(previous, GWL_EXSTYLE) & WS_EX_TOPMOST))
            return false;

        // Stop at the first of the two windows. Avoid following a chain of
        // changing HWNDs indefinitely while other applications rearrange.
        struct Order { HWND canvas, app; bool appFirst; } order{own, previous, false};
        EnumWindows([](HWND hwnd, LPARAM data) -> BOOL {
            auto &state = *reinterpret_cast<Order *>(data);
            if (hwnd == state.app) state.appFirst = true;
            return !state.appFirst && hwnd != state.canvas;
        }, reinterpret_cast<LPARAM>(&order));
        return order.appFirst;
    }

    void repairOverlayOrder() {
        if (!overlayObscured()) return;
        // Insert just ahead of that window. Never promote the canvas into
        // the topmost band or change another app's position.
        const auto anchor = GetWindow(previous, GW_HWNDPREV);
        if (anchor && anchor != own && !(GetWindowLongPtrW(anchor, GWL_EXSTYLE) & WS_EX_TOPMOST))
            SetWindowPos(own, anchor, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        // There may be no safe anchor. Don't trap input behind the app.
        if (overlayObscured()) dismiss();
    }

    void bindHandle() {
        const auto hwnd = reinterpret_cast<HWND>(window->winId());
        if (own == hwnd) return;
        if (own && supportsOverlay)
            RemoveWindowSubclass(own, canvasProcedure, reinterpret_cast<UINT_PTR>(this));
        own = hwnd;
        if (!own) return;
        const BOOL exclude = TRUE;
        DwmSetWindowAttribute(own, DWMWA_EXCLUDED_FROM_PEEK, &exclude, sizeof(exclude));
        if (supportsOverlay)
            SetWindowSubclass(own, canvasProcedure, reinterpret_cast<UINT_PTR>(this),
                              reinterpret_cast<DWORD_PTR>(this));
    }

    // Qt's application-wide filter doesn't see all synchronous Win32 messages.
    // Keep keyboard activation independent of z-order even on a direct mouse click.
    static LRESULT CALLBACK canvasProcedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                            UINT_PTR id, DWORD_PTR data) {
        auto *self = reinterpret_cast<DesktopPlacement *>(data);
        if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd, canvasProcedure, id);
            self->own = nullptr;
        } else if (msg == WM_WINDOWPOSCHANGING && !self->placing && !self->overlay) {
            reinterpret_cast<WINDOWPOS *>(lp)->flags |= SWP_NOZORDER;
        } else if (msg == WM_ACTIVATE || (msg == WM_WINDOWPOSCHANGED && !self->placing &&
                   !self->overlay && !(reinterpret_cast<WINDOWPOS *>(lp)->flags & SWP_NOZORDER))) {
            // A click on the pinned canvas may have taken keyboard focus
            // before the shortcut. Keep the app it came from for Escape.
            if (msg == WM_ACTIVATE && !self->overlay && LOWORD(wp) != WA_INACTIVE)
                self->rememberPrevious(reinterpret_cast<HWND>(lp));
            self->pending.start(0);
        } else if (msg == WM_SYSCOMMAND && (wp & 0xfff0) == SC_MINIMIZE) {
            return 0;
        }
        return DefSubclassProc(hwnd, msg, wp, lp);
    }

    static void CALLBACK changed(HWINEVENTHOOK hook, DWORD event, HWND hwnd, LONG object, LONG, DWORD,
                                 DWORD) {
        const auto owner = hooks.value(hook);
        if (!owner || !owner->window)
            return;
        // Foreground changes cover Show Desktop and Explorer restarts. Object
        // notifications only matter when Explorer changes the desktop's order.
        if (event == EVENT_SYSTEM_FOREGROUND || (hwnd == owner->shell && object == OBJID_WINDOW))
            owner->pending.start(0);
    }

    void place() {
        if (!window || !window->handle() || placing)
            return;
        bindHandle();
        const auto foreground = supportsOverlay ? foregroundWindow() : GetAncestor(GetForegroundWindow(), GA_ROOT);
        if (overlay) {
            if (!foreground || belongsToCanvas(foreground)) return;
            // The user switched apps. Never activate the previous app here.
            clearOverlay();
        }
        // A private desktop or a restarting Explorer may have no local shell.
        // Only use an Explorer handle found on this window's own desktop.
        struct ShellSearch {
            HWND candidate = GetShellWindow();
            HWND local = nullptr;
        } search;
        EnumWindows(
            [](HWND hwnd, LPARAM result) -> BOOL {
                auto &search = *reinterpret_cast<ShellSearch *>(result);
                if (FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr)) {
                    search.local = hwnd;
                    return FALSE;
                }
                if (hwnd == search.candidate)
                    search.local = hwnd;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));
        shell = search.local;
        if (!IsWindow(shell)) {
            showingDesktop = false;
            const QScopedValueRollback lower(placing, true);
            SetWindowPos(own, HWND_BOTTOM, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            return;
        }
        if (foreground && (foreground == shell || foreground == search.candidate))
            showingDesktop = true;
        else if (supportsOverlay)
            showingDesktop = false;
        else if (foreground && foreground != own && foreground != FindWindowW(L"Shell_TrayWnd", nullptr))
            showingDesktop = false;
        placing = true;
        if ((!supportsOverlay || window->isVisible()) && (IsIconic(own) || !IsWindowVisible(own)))
            ShowWindow(own, SW_SHOWNOACTIVATE);
        // Explorer raises its desktop for Win+D. Follow that desktop without
        // activating WHAT or putting it above any of the remaining app windows.
        auto above = GetWindow(shell, GW_HWNDPREV);
        // Hidden shell utility windows can retain a topmost style at the bottom
        // of the order. Inserting behind one would promote our desktop to topmost.
        while (above && (!IsWindowVisible(above) || IsIconic(above)))
            above = GetWindow(above, GW_HWNDPREV);
        // For the widget canvas, only follow Win+D up to the topmost band
        // when no ordinary app is still visible above Explorer.
        const bool followShell = showingDesktop && (!supportsOverlay || !above ||
            (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST));
        if (followShell || above != own) {
            if (!above || (GetWindowLongPtrW(above, GWL_EXSTYLE) & WS_EX_TOPMOST))
                above = HWND_TOP;
            if (followShell) {
                // HWND_TOP requires foreground activation permission. Instead
                // insert just below the topmost band, keeping the taskbar above
                // us without activating WHAT or making the desktop topmost.
                above = HWND_TOP;
                for (auto candidate = GetTopWindow(nullptr); candidate;
                     candidate = GetWindow(candidate, GW_HWNDNEXT)) {
                    if (!(GetWindowLongPtrW(candidate, GWL_EXSTYLE) & WS_EX_TOPMOST))
                        break;
                    above = candidate;
                }
            }
            SetWindowPos(own, above, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
        placing = false;
    }

    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
            event->type() == QEvent::WindowStateChange ||
            event->type() == QEvent::PlatformSurface)
            pending.start(0);
        return false;
    }

    bool nativeEventFilter(const QByteArray &, void *raw, qintptr *result) override {
        const auto message = static_cast<MSG *>(raw);
        if (!window || !own || message->hwnd != own)
            return false;
        if (message->message == WM_WINDOWPOSCHANGING && !placing && !overlay)
            reinterpret_cast<WINDOWPOS *>(message->lParam)->flags |= SWP_NOZORDER;
        if (message->message == WM_SYSCOMMAND && (message->wParam & 0xfff0) == SC_MINIMIZE) {
            if (result)
                *result = 0;
            return true;
        }
        return false;
    }
};
