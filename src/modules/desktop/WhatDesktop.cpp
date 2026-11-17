#include "WhatDesktop.h"
#include "DesktopBackend.h"
#include "DesktopWindowPlacement.h"
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <QSurfaceFormat>
#include <QTimer>
#include <QKeyEvent>
#include <QQuickItem>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

WhatDesktop::WhatDesktop(QSettings &settings, const QString &directory, bool testing, QObject *parent)
    : QObject(parent), settings_(settings), directory_(QDir(directory).filePath("desktop")), testing_(testing) {
    qApp->installEventFilter(this);
    qApp->installNativeEventFilter(this);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &WhatDesktop::shutdown);
    if (!testing_)
        QTimer::singleShot(0, this, [this] {
            if (enabled() && openOnStart() && !shuttingDown_)
                open();
        });
}

WhatDesktop::~WhatDesktop() { qApp->removeNativeEventFilter(this); shutdown(); }
bool WhatDesktop::enabled() const { return settings_.value("modules/desktop/enabled", false).toBool(); }
bool WhatDesktop::openOnStart() const { return settings_.value("modules/desktop/open_on_start", false).toBool(); }
bool WhatDesktop::windowed() const { return settings_.value("modules/desktop/windowed", false).toBool(); }
bool WhatDesktop::running() const { return !window_.isNull(); }
QQuickWindow *WhatDesktop::window() const { return window_.data(); }

void WhatDesktop::setEnabled(bool value) {
    if (value == enabled()) return;
    if (!value) {
        if (!flush()) return;
        shutdown();
    }
    settings_.setValue("modules/desktop/enabled", value);
    emit configurationChanged();
    if (value) open();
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

bool WhatDesktop::open() { return open(windowed()); }
bool WhatDesktop::open(bool asWindow) {
    if (!enabled()) return false;
    if (!engine_) {
        if (!QDir().mkpath(directory_)) {
            reportError("Cannot create profile directory: " + directory_);
            return false;
        }
        backend_ = std::make_unique<DesktopBackend>(nullptr, directory_);
        connect(backend_.get(), &DesktopBackend::persistenceError, this, &WhatDesktop::reportError);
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
        window_->setObjectName("whatDesktopWindow");
        window_->setIcon(QGuiApplication::windowIcon());
        connect(window_, &QWindow::xChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::yChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::screenChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::visibleChanged, this, &WhatDesktop::updateMainWindowGlow);
        connect(window_, &QWindow::activeChanged, this, &WhatDesktop::updateMainWindowGlow);
        updateMainWindowGlow();
        placement_ = std::make_unique<DesktopWindowPlacement>();
        placement_->setMainWindow(window_);
        // Queued: never destroy the QML engine inside its close animation callback.
        // The root signals closeRequested instead of Qt.quit(), which would quit WHAT.
        connect(window_, SIGNAL(closeRequested()), this, SLOT(finishClose()), Qt::QueuedConnection);
        reportError(backend_->lastError());
    }
    // A repeated open during the closing sequence must wait for its completion.
    if (window_->property("quitting").toBool()) return false;
    windowed_ = asWindow;
    if (testing_) {
        window_->setFlags(Qt::Window);
        window_->resize(1280, 800);
        window_->show();
    } else if (asWindow) {
        auto bounds = settings_.value("modules/desktop/window_geometry").toRect();
        auto *screen = window_->screen() ? window_->screen() : QGuiApplication::primaryScreen();
        const auto available = screen->availableGeometry();
        if (!bounds.isValid() || !available.intersects(bounds))
            bounds = QRect(available.topLeft(), QSize(qMin(1280, available.width()), qMin(800, available.height())));
        bounds.setSize(bounds.size().boundedTo(available.size()).expandedTo(QSize(780, 520)));
        bounds.moveLeft(qBound(available.left(), bounds.left(), qMax(available.left(), available.right() - bounds.width() + 1)));
        bounds.moveTop(qBound(available.top(), bounds.top(), qMax(available.top(), available.bottom() - bounds.height() + 1)));
        placement_->showNormal();
        window_->setGeometry(bounds);
    } else {
        placement_->stickyFullscreen();
    }
    emit stateChanged();
    return true;
}

void WhatDesktop::performIconAction(const QString &action) {
    if (!enabled()) return;
    if (action == "minimise") { minimise(); return; }
    if (action == "close") { close(); return; }
    if (action == "toggle" && window_ && window_->isVisible() && window_->visibility() != QWindow::Minimized) {
        minimise();
        return;
    }
    if (action != "front" && action != "toggle" && action != "edit") return;
    if (!window_) {
        if (!open()) return;
    } else {
        if (window_->property("quitting").toBool()) return;
        // Restore the existing canvas without resetting its placement/geometry.
        window_->showNormal();
    }
    window_->raise();
    window_->requestActivate();
    if (action == "edit") QMetaObject::invokeMethod(window_, "editLayout");
}

void WhatDesktop::minimise() {
    if (placement_) placement_->minimize();
}
void WhatDesktop::close() {
    if (window_) QMetaObject::invokeMethod(window_, "beginGracefulQuit");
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
void WhatDesktop::shutdown() {
    if (shuttingDown_) return;
    shuttingDown_ = true;
    if (window_) {
        flush();
        if (windowed_ && window_->visibility() != QWindow::Minimized)
            settings_.setValue("modules/desktop/window_geometry", window_->geometry());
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
        auto sibling = GetWindow(reinterpret_cast<HWND>(window_->winId()), GW_HWNDPREV);
        // Both are top-level windows. Walk only the native z-order, not processes
        // or window contents; inactive WHAT windows still illuminate the grid.
        while (sibling && sibling != main) sibling = GetWindow(sibling, GW_HWNDPREV);
        above = sibling == main;
    }
#endif
    if (above) rect = QRectF(window_->mapFromGlobal(mainWindow_->position()), mainWindow_->size());
    window_->setProperty("mainWindowGlow", rect);
}
bool WhatDesktop::eventFilter(QObject *watched, QEvent *event) {
    if (!window_ || watched != window_) return false;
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

bool WhatDesktop::nativeEventFilter(const QByteArray &, void *message, qintptr *) {
#ifdef Q_OS_WIN
    if (!window_ || !mainWindow_ || glowUpdateQueued_) return false;
    const auto *event = static_cast<MSG *>(message);
    if (event->message != WM_WINDOWPOSCHANGED && event->message != WM_SHOWWINDOW) return false;
    // Never ask for winId() from inside window creation messages: Qt may not
    // have installed its platform window yet, and winId() would create it again.
    // These messages already belong to this process; coalesce them below.
    // Window order changes can arrive in a burst. One queued update sees the
    // completed operation and adds no idle timer or continuous repaint.
    glowUpdateQueued_ = true;
    QTimer::singleShot(0, this, [this] { glowUpdateQueued_ = false; updateMainWindowGlow(); });
#else
    Q_UNUSED(message);
#endif
    return false;
}
