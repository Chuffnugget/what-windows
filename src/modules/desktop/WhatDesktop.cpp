#include "WhatDesktop.h"
#include "DesktopBackend.h"
#include "DesktopWindowPlacement.h"
#include "../haweb/WebOptions.h"
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QScreen>
#include <QSurfaceFormat>
#include <QTimer>
#include <QKeyEvent>
#include <QQuickItem>
#ifdef Q_OS_WIN
#include "../haweb/DesktopPlacement.h"
#include "../haweb/GlobalHotkey.h"
#include <windows.h>
#include <QtGui/qscreen_platform.h>
#endif

WhatDesktop::WhatDesktop(QSettings &settings, const QString &directory, bool testing, QObject *parent)
    : QObject(parent), settings_(settings), homeAssistant_(new DesktopHomeAssistant(this)),
      directory_(QDir(directory).filePath("desktop")), testing_(testing) {
    qApp->installEventFilter(this);
    qApp->installNativeEventFilter(this);
    registerHotkey(hotkey());
    connect(qApp, &QCoreApplication::aboutToQuit, this, &WhatDesktop::shutdown);
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        for (auto *screen : app->screens())
            watchScreen(screen);
        connect(app, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
            watchScreen(screen);
            refreshMonitors();
        });
        connect(app, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
            monitorIds_.remove(screen);
            if (window_ && window_->screen() == screen) placeOnMonitor();
            refreshMonitors();
        });
        connect(app, &QGuiApplication::primaryScreenChanged, this, &WhatDesktop::refreshMonitors);
    }
    if (!testing_)
        QTimer::singleShot(0, this, [this, generation = canvasGeneration_] {
            if (generation == canvasGeneration_ && !window_ && enabled() && openOnStart() && !shuttingDown_)
                showCanvas(windowed(), false);
        });
}

WhatDesktop::~WhatDesktop() {
    releaseHotkey();
    qApp->removeNativeEventFilter(this);
    shutdown();
}
bool WhatDesktop::enabled() const { return settings_.value("modules/desktop/enabled", false).toBool(); }
bool WhatDesktop::openOnStart() const { return settings_.value("modules/desktop/open_on_start", false).toBool(); }
bool WhatDesktop::windowed() const { return settings_.value("modules/desktop/windowed", false).toBool(); }
bool WhatDesktop::running() const { return !window_.isNull(); }
QQuickWindow *WhatDesktop::window() const { return window_.data(); }

QString WhatDesktop::hotkey() const {
    return settings_.value("modules/desktop/hotkey", "Ctrl+Alt+D").toString();
}

void WhatDesktop::releaseHotkey() {
    ++hotkeyGeneration_;
#ifdef Q_OS_WIN
    if (hotkeyId_) UnregisterHotKey(nullptr, hotkeyId_);
#endif
    hotkeyId_ = 0;
}

bool WhatDesktop::registerHotkey(const QString &text) {
    hotkeyError_.clear();
    if (!WebOptions::validHotkey(text)) {
        hotkeyError_ = tr("Use Ctrl, Alt or Meta with a letter, number, function key or Space.");
        return false;
    }
    if (!enabled() || text.isEmpty() || testing_) {
        releaseHotkey();
        return true;
    }
#ifdef Q_OS_WIN
    if (hotkeyId_ && text == hotkey()) return true;
    // Claim a new combination before releasing the last working shortcut.
    const auto next = hotkeyId_ == GlobalHotkey::desktop ? GlobalHotkey::desktopAlternate : GlobalHotkey::desktop;
    UINT modifiers = 0, key = 0;
    if (!GlobalHotkey::parts(text, modifiers, key) || !RegisterHotKey(nullptr, next, modifiers, key)) {
        hotkeyError_ = tr("%1 is unavailable or already in use. Choose a different shortcut.").arg(text);
        return false;
    }
    releaseHotkey();
    hotkeyId_ = next;
#endif
    return true;
}

bool WhatDesktop::setHotkey(const QString &text) {
    const auto trimmed = text.trimmed();
    const auto shortcut = WebOptions::validHotkey(trimmed)
        ? QKeySequence(trimmed, QKeySequence::PortableText).toString(QKeySequence::PortableText) : trimmed;
    const bool saved = registerHotkey(shortcut);
    if (saved) settings_.setValue("modules/desktop/hotkey", shortcut);
    emit configurationChanged();
    return saved;
}

void WhatDesktop::dismissOverlay() {
    if (!placement_ || !placement_->raised()) return;
    placement_->dismiss();
    // If the previous app closed, don't keep typing into an obscured editor.
    if (window_ && window_->isActive()) {
        if (auto *board = window_->property("workspaceBoard").value<QQuickItem *>())
            board->forceActiveFocus();
    }
}

void WhatDesktop::toggleDesktop() {
    if (!enabled() || shuttingDown_) return;
    if (placement_ && placement_->raised()) {
        dismissOverlay();
    } else if (window_ && windowed_ && window_->isActive() && window_->visibility() != QWindow::Minimized) {
        minimise();
    } else {
        bringToFront();
    }
}

void WhatDesktop::watchScreen(QScreen *screen) {
    connect(screen, &QScreen::availableGeometryChanged, this, &WhatDesktop::refreshMonitors);
    connect(screen, &QScreen::geometryChanged, this, &WhatDesktop::refreshMonitors);
}

QString WhatDesktop::monitorId(QScreen *screen) const {
    const auto cached = monitorIds_.constFind(screen);
    if (cached != monitorIds_.cend()) return cached.value();
    QString id = "screen:" + screen->name();
#ifdef Q_OS_WIN
    // DISPLAY numbers and Qt's suffixes for identical models can change when a screen is unplugged.
    if (auto *native = screen->nativeInterface<QNativeInterface::QWindowsScreen>()) {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        DISPLAY_DEVICEW device{};
        device.cb = sizeof(device);
        if (GetMonitorInfoW(native->handle(), &info)
            && EnumDisplayDevicesW(info.szDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME)
            && device.DeviceID[0])
            id = QString::fromWCharArray(device.DeviceID).toCaseFolded();
    }
#endif
    monitorIds_.insert(screen, id);
    return id;
}

QScreen *WhatDesktop::screenForId(const QString &id) const {
    if (!id.isEmpty()) {
        for (auto *screen : QGuiApplication::screens())
            if (monitorId(screen) == id) return screen;
    }
    return nullptr;
}

QString WhatDesktop::monitor() const { return settings_.value("modules/desktop/monitor").toString(); }

QVariantList WhatDesktop::monitors() const {
    QVariantList result{QVariantMap{{"id", ""}, {"label", tr("Follow primary monitor")}}};
    const auto saved = monitor();
    bool connected = saved.isEmpty();
    for (auto *screen : QGuiApplication::screens()) {
        const auto id = monitorId(screen);
        connected |= id == saved;
        auto name = screen->name();
        if (name.isEmpty()) name = tr("Monitor");
        if (screen == QGuiApplication::primaryScreen()) name = tr("%1 (primary)").arg(name);
        result.append(QVariantMap{{"id", id}, {"label", name}});
    }
    if (!connected)
        result.append(QVariantMap{{"id", saved}, {"label", tr("%1 (disconnected)").arg(
            settings_.value("modules/desktop/monitor_name", tr("Monitor")).toString())}});
    return result;
}

void WhatDesktop::setMonitor(const QString &id) {
    if (id == monitor()) return;
    auto *screen = screenForId(id);
    if (!id.isEmpty() && !screen) return;
    settings_.setValue("modules/desktop/monitor", id);
    if (screen) settings_.setValue("modules/desktop/monitor_name", screen->name());
    else settings_.remove("modules/desktop/monitor_name");
    placeOnMonitor(true);
    emit monitorsChanged();
}

void WhatDesktop::refreshMonitors() {
    emit monitorsChanged();
    // Qt also relocates windows during screen removal. Apply the preference after that move.
    QTimer::singleShot(0, this, [this] { placeOnMonitor(); });
}

void WhatDesktop::saveWindowGeometry() {
    const auto bounds = window_->visibility() == QWindow::Windowed ? window_->geometry() : normalBounds_;
    if (!bounds.isValid()) return;
    settings_.setValue("modules/desktop/window_geometry",
                       QVariantList{bounds.x(), bounds.y(), bounds.width(), bounds.height()});
}

QRect WhatDesktop::savedWindowGeometry() const {
    const auto value = settings_.value("modules/desktop/window_geometry");
    const auto parts = value.toList();
    const auto bounds = parts.size() == 4
        ? QRect(parts[0].toInt(), parts[1].toInt(), parts[2].toInt(), parts[3].toInt())
        : value.toRect();
    return bounds.isValid() ? bounds : QRect(0, 0, 1280, 800);
}

void WhatDesktop::placeOnMonitor(bool force, QRect bounds) {
    if (!window_) return;
    auto *screen = screenForId(monitor());
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen || !screen->availableGeometry().isValid()) return;
    const auto area = screen->availableGeometry();
    if (!force && placedScreen_ == screen && placedArea_ == area) return;
    if (window_->visibility() == QWindow::Minimized) {
        placedScreen_.clear(); // Apply when restored, without opening a minimised canvas.
        return;
    }
    placedScreen_ = screen;
    placedArea_ = area;
    if (!bounds.isValid() && windowed_) bounds = window_->geometry();
    const bool visible = window_->isVisible();
    window_->setScreen(screen);
    if (visible && !window_->isVisible()) window_->show();
    const QRect usable = windowed_ ? area.marginsRemoved(window_->frameMargins()) : area;
    if (!usable.isValid()) return;
    const QSize minimum = QSize(780, 520).boundedTo(usable.size());
    window_->setMinimumSize(minimum);
    if (!windowed_) {
        window_->setGeometry(usable);
        return;
    }
    if (!bounds.isValid()) bounds.setSize(QSize(1280, 800));
    bounds.setSize(bounds.size().expandedTo(minimum).boundedTo(usable.size()));
    if (!usable.intersects(bounds)) bounds.moveCenter(usable.center());
    bounds.moveLeft(qBound(usable.left(), bounds.left(), usable.right() - bounds.width() + 1));
    bounds.moveTop(qBound(usable.top(), bounds.top(), usable.bottom() - bounds.height() + 1));
    window_->setGeometry(bounds);
}

DesktopIconLibrary *WhatDesktop::iconLibrary() {
    if (!iconLibrary_) iconLibrary_ = new DesktopIconLibrary(this);
    return iconLibrary_;
}

bool WhatDesktop::addEntityWidget(const QString &installationId, const QVariantMap &entity) {
    if (!enabled() || entity.value("entity_id").toString().isEmpty()) return false;
    for (const auto &entry : homeAssistant_->installations()) {
        const auto installation = entry.toMap();
        if (installation.value("id") != installationId) continue;
        if (!installation.value("enabled").toBool() || !installation.value("supported").toBool()) return false;
        if (!showCanvas(window_ ? windowed_ : windowed(), false)) return false;
        auto *board = window_->property("workspaceBoard").value<QObject *>();
        QVariant widgetId;
        // Sensor Browser adds to the current dashboard view when one is active.
        const QVariant inspect = false;
        const QVariant standalone = false;
        return board && QMetaObject::invokeMethod(board, "addEntityWidget", Q_RETURN_ARG(QVariant, widgetId),
            Q_ARG(QVariant, entry), Q_ARG(QVariant, QVariant(entity)), Q_ARG(QVariant, QVariant()),
            Q_ARG(QVariant, inspect), Q_ARG(QVariant, standalone)) && !widgetId.toString().isEmpty();
    }
    return false;
}

void WhatDesktop::setEnabled(bool value) { configureEnabled(value, true); }

void WhatDesktop::setEnabledFromWizard(bool value) { configureEnabled(value, false); }

void WhatDesktop::configureEnabled(bool value, bool openNow) {
    if (value == enabled()) return;
    if (!value) {
        if (!flush()) return;
        shutdown();
    }
    settings_.setValue("modules/desktop/enabled", value);
    registerHotkey(hotkey());
    emit configurationChanged();
    if (value && openNow) showCanvas(windowed(), false);
}
void WhatDesktop::setOpenOnStart(bool value) {
    if (value == openOnStart()) return;
    settings_.setValue("modules/desktop/open_on_start", value);
    emit configurationChanged();
}
void WhatDesktop::setWindowed(bool value) {
    if (value == windowed()) return;
    settings_.setValue("modules/desktop/windowed", value);
    emit configurationChanged();
}
void WhatDesktop::reportError(const QString &message) {
    if (message == error_) return;
    error_ = message;
    emit stateChanged();
    if (!message.isEmpty()) emit diagnostic("WHAT Desktop: " + message);
}

bool WhatDesktop::open() { return open(window_ ? windowed_ : windowed()); }

bool WhatDesktop::open(bool asWindow) {
    // Opening the pinned canvas must never imply a temporary overlay.
    if (!showCanvas(asWindow, asWindow)) return false;
    if (!asWindow) placement_->restorePinned();
    return true;
}

bool WhatDesktop::bringToFront() {
    return showCanvas(window_ ? windowed_ : windowed(), true);
}

bool WhatDesktop::showCanvas(bool asWindow, bool activate) {
    if (!enabled()) return false;
    if (window_) {
        if (window_->property("quitting").toBool()) return false;
        if (asWindow == windowed_) {
            if (activate) placement_->bringToFront();
            return true;
        }
    }
    if (!engine_) {
        if (!QDir().mkpath(directory_)) {
            reportError("Cannot create profile directory: " + directory_);
            return false;
        }
        backend_ = std::make_unique<DesktopBackend>(nullptr, directory_, homeAssistant_);
        connect(backend_.get(), &DesktopBackend::persistenceError, this, &WhatDesktop::reportError);
        connect(backend_.get(), &DesktopBackend::monitorCommand, this, &WhatDesktop::monitorCommand);
        emit monitorStateRequested();
        engine_ = std::make_unique<QQmlApplicationEngine>();
        engine_->rootContext()->setContextProperty("backendManager", backend_.get());
        engine_->load(QUrl("qrc:/qt/qml/WHAT/Desktop/Main.qml"));
        if (!engine_->rootObjects().isEmpty())
            window_ = qobject_cast<QQuickWindow *>(engine_->rootObjects().first());
        if (!window_) {
            shutdown();
            reportError("The desktop canvas could not be loaded. Check Diagnostics for QML errors.");
            return false;
        }
        auto format = window_->format();
        format.setAlphaBufferSize(8);
        window_->setFormat(format);
        // GPU timestamps must be requested before the Desktop scene graph starts.
        // The main WHAT window keeps its own graphics configuration.
        auto graphics = window_->graphicsConfiguration();
        graphics.setTimestamps(true);
        window_->setGraphicsConfiguration(graphics);
        window_->setObjectName("whatDesktopWindow");
        window_->setIcon(QGuiApplication::windowIcon());
        connect(window_, &QWindow::xChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::yChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::screenChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::visibleChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::visibilityChanged, this, [this](QWindow::Visibility visibility) {
            if (visibility == QWindow::Windowed)
                QTimer::singleShot(0, this, [this] { placeOnMonitor(); });
        });
        connect(window_, &QWindow::activeChanged, this, &WhatDesktop::updateMainWindowGlow);
        updateMainWindowGlow();
        placement_ = std::make_unique<DesktopWindowPlacement>();
        placement_->setMainWindow(window_);
        connect(window_, SIGNAL(closeRequested()), this, SLOT(queueClose()));
        connect(window_, SIGNAL(dismissRequested()), this, SLOT(dismissOverlay()));
        if (auto *board = window_->property("workspaceBoard").value<QObject *>())
            connect(board, SIGNAL(widgetLimitReached(QString)), this, SLOT(reportError(QString)));
        reportError(backend_->lastError());
    }
    const bool switchingToPinned = windowed_ && !asWindow;
    if (switchingToPinned) saveWindowGeometry();
    windowed_ = asWindow;
    const auto bounds = savedWindowGeometry();
    // On a mode change the old frame belongs to the other mode. Leave the
    // geometry alone until the new window flags have taken effect.
    if (!window_->handle()) placeOnMonitor(true, bounds);
    // Only pinning needs an isolated test path. Use the real decorated
    // frame refresh on restore so Windows reports its current margins.
    if (testing_ && !asWindow) {
        window_->setFlags(Qt::Tool | Qt::FramelessWindowHint);
        placement_->showCanvas(activate);
    } else if (asWindow) {
        placement_->showNormal(activate);
    } else {
        placement_->stickyFullscreen(false);
    }
    // Native frame margins become available after the decorated window is shown.
    placeOnMonitor(true, bounds);
    if (activate) placement_->bringToFront();
    emit stateChanged();
    return true;
}

void WhatDesktop::performIconAction(const QString &action) {
    if (!enabled()) return;
    if (action == "minimise") { minimise(); return; }
    if (action == "close") { close(); return; }
    if (action == "toggle") {
        if (window_ && window_->isVisible() && window_->visibility() != QWindow::Minimized)
            minimise();
        else
            open();
        return;
    }
    if (action != "front" && action != "edit") return;
    if (bringToFront() && action == "edit") QMetaObject::invokeMethod(window_, "editLayout");
}

void WhatDesktop::minimise() {
    if (placement_) placement_->minimize();
}
void WhatDesktop::close() {
    if (window_) QMetaObject::invokeMethod(window_, "beginGracefulQuit");
}
void WhatDesktop::queueClose() {
    // Leave the QML animation callback before destroying its engine. A
    // disable and reopen in the meantime must leave the new canvas alone.
    QTimer::singleShot(0, this, [this, generation = canvasGeneration_] {
        if (generation == canvasGeneration_) shutdown();
    });
}
bool WhatDesktop::flush() {
    if (!window_) return !backend_ || backend_->flushPendingWrites();
    QVariant result;
    const bool called = QMetaObject::invokeMethod(window_, "flushForClose", Q_RETURN_ARG(QVariant, result));
    if (!called || !result.toBool()) {
        reportError(backend_->lastError().isEmpty() ? "Could not save the desktop layout; it remains open." : backend_->lastError());
        return false;
    }
    return true;
}
QFuture<bool> WhatDesktop::flushForExport() {
    if (!backend_) return QtFuture::makeReadyValueFuture(true);
    QVariant result;
    if (window_ && (!QMetaObject::invokeMethod(window_, "snapshotForExport", Q_RETURN_ARG(QVariant, result))
                    || !result.toBool()))
        return QtFuture::makeReadyValueFuture(false);
    return backend_->flushForExport();
}
bool WhatDesktop::prepareForExit() {
    // aboutToQuit is too late to cancel a voluntary exit. Keep the live board
    // and its pending snapshot available for repair and retry.
    if (flush()) return true;
    if (window_) {
        window_->setProperty("exitBlocked", true);
        window_->setProperty("saveError", lastError());
        placement_->bringToFront();
    }
    return false;
}
void WhatDesktop::quitApplication() {
    if (prepareForExit()) QCoreApplication::exit(0);
}
void WhatDesktop::setDisplays(const QVariantMap &value) {
    if (backend_) backend_->setDisplays(value);
}

void WhatDesktop::shutdown() {
    if (shuttingDown_) return;
    shuttingDown_ = true;
    ++canvasGeneration_;
    if (window_) {
        flush();
        if (windowed_) saveWindowGeometry();
        normalBounds_ = {};
        // Remove desktop hooks before hiding/destroying the native window.
        placement_.reset();
        window_->setPersistentSceneGraph(false);
        window_->setPersistentGraphics(false);
        window_->hide();
        window_->releaseResources();
    }
    engine_.reset();
    window_.clear();
    placement_.reset();
    backend_.reset();
    shuttingDown_ = false;
    emit stateChanged();
}
void WhatDesktop::setMainWindow(QQuickWindow *window) {
    if (mainWindow_ == window) return;
    if (mainWindow_) disconnect(mainWindow_, nullptr, this, nullptr);
    mainWindow_ = window;
    if (window) {
        connect(window, &QWindow::xChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::yChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::widthChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::heightChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::screenChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::visibleChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::visibilityChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QWindow::activeChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window, &QObject::destroyed, this, &WhatDesktop::updateMainWindowGlow);
    }
    updateMainWindowGlow();
}
void WhatDesktop::updateMainWindowGlow() {
    if (!window_) return;
    QRectF rect;
    bool above = mainWindow_ && mainWindow_->isVisible() && mainWindow_->visibility() != QWindow::Minimized;
#ifdef Q_OS_WIN
    if (above && QGuiApplication::platformName() == "windows") {
        if (!mainWindow_->handle() || !window_->handle()) return;
        const auto main = reinterpret_cast<HWND>(mainWindow_->winId());
        const auto canvas = reinterpret_cast<HWND>(window_->winId());
        RECT client{};
        POINT origin{};
        if (DesktopPlacement::isAbove(main, canvas) && GetClientRect(main, &client)
            && ClientToScreen(main, &origin) && ScreenToClient(canvas, &origin)) {
            // Both client rectangles are in native pixels, even on differently scaled monitors.
            const auto dpr = window_->devicePixelRatio();
            rect = QRectF(origin.x / dpr, origin.y / dpr, client.right / dpr, client.bottom / dpr);
        }
    } else
#endif
    if (above) {
        rect = QRectF(window_->mapFromGlobal(mainWindow_->position()), mainWindow_->size());
    }
    window_->setProperty("mainWindowGlow", rect);
}
bool WhatDesktop::eventFilter(QObject *watched, QEvent *event) {
    if (!window_ || watched != window_) return false;
    // Keep the last normal client rectangle in memory. Saving a maximized
    // frame would make the next open fill the screen with no restore size.
    if (windowed_ && (event->type() == QEvent::Move || event->type() == QEvent::Resize)
            && window_->visibility() == QWindow::Windowed)
        normalBounds_ = window_->geometry();
    auto *board = window_->property("workspaceBoard").value<QObject *>();
    if (!board) return false;
    if (event->type() == QEvent::WindowDeactivate) board->setProperty("editModifier", false);
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Control && !key->isAutoRepeat()) {
            const auto *focus = window_->activeFocusItem();
            // Text editing shortcuts must never unlock the layout.
            const bool typing = focus && focus->flags().testFlag(QQuickItem::ItemAcceptsInputMethod);
            board->setProperty("editModifier", !typing && event->type() == QEvent::KeyPress);
        }
    }
    return false;
}

bool WhatDesktop::nativeEventFilter(const QByteArray &, void *message, qintptr *result) {
#ifdef Q_OS_WIN
    const auto *event = static_cast<MSG *>(message);
    if (event->message == WM_HOTKEY && hotkeyId_ && event->wParam == WPARAM(hotkeyId_)) {
        if (result) *result = 0;
        // Opening a closed canvas loads QML. Let the native dispatcher unwind first.
        QTimer::singleShot(0, this, [this, generation = canvasGeneration_, shortcut = hotkeyGeneration_] {
            if (generation == canvasGeneration_ && shortcut == hotkeyGeneration_)
                toggleDesktop();
        });
        return true;
    }
    // A resize notification can still be queued when the next operation
    // minimizes or maximizes the HWND. Qt still has the normal client bounds
    // at the start of that transition.
    if (event->message == WM_WINDOWPOSCHANGING && windowed_ && window_ && window_->handle()
            && event->hwnd == reinterpret_cast<HWND>(window_->winId())
            && window_->visibility() == QWindow::Windowed
            && (IsZoomed(event->hwnd) || IsIconic(event->hwnd)))
        normalBounds_ = window_->geometry();
    if (!window_ || !mainWindow_ || glowUpdateQueued_) return false;
    if (event->message != WM_WINDOWPOSCHANGED && event->message != WM_SHOWWINDOW && event->message != WM_DPICHANGED) return false;
    // Never ask for winId() from inside window creation messages: Qt may not
    // have installed its platform window yet, and winId() would create it again.
    // These messages already belong to this process; coalesce them below.
    // Window order changes can arrive in a burst. One queued update sees the
    // completed operation and adds no idle timer or continuous repaint.
    glowUpdateQueued_ = true;
    QTimer::singleShot(0, this, [this] { glowUpdateQueued_ = false; updateMainWindowGlow(); });
#else
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return false;
}
