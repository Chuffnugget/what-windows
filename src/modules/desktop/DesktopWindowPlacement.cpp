// backend/DesktopWindowPlacement.cpp
#include "DesktopWindowPlacement.h"

#include <QWindow>
#include <QGuiApplication>
#include <QScreen>

#ifdef Q_OS_WIN
#  include "../haweb/DesktopPlacement.h"
#endif

DesktopWindowPlacement::DesktopWindowPlacement(QObject* parent)
    : QObject(parent)
{
}

DesktopWindowPlacement::~DesktopWindowPlacement() = default;

void DesktopWindowPlacement::setMainWindow(QWindow* win)
{
    if (mainWindow_ == win) return;
    if (mainWindow_) disconnect(mainWindow_, nullptr, this, nullptr);
    mainWindow_ = win;
#ifdef Q_OS_WIN
    desktop_.reset();
    if (mainWindow_) connect(mainWindow_, &QWindow::visibilityChanged, this, [this](QWindow::Visibility visibility) {
        // Reattach when a minimised canvas is restored, including by Windows.
        if (sticky_ && visibility == QWindow::Windowed && !desktop_) {
            desktop_ = std::make_unique<DesktopPlacement>(nullptr, true);
            desktop_->attach(mainWindow_);
        }
    });
#endif
}

void DesktopWindowPlacement::sizeToAvailableGeometry()
{
    if (!mainWindow_) return;

    QScreen* s = mainWindow_->screen();
    if (!s) s = QGuiApplication::primaryScreen();
    if (!s) return;

    // availableGeometry excludes the taskbar/dock
    const QRect r = s->availableGeometry();

    mainWindow_->setFlags(Qt::FramelessWindowHint | Qt::Tool);
    mainWindow_->setGeometry(r);
}

void DesktopWindowPlacement::showCanvas(bool activate)
{
    if (!mainWindow_) return;
    // Editors can still take keyboard focus once the canvas is visible.
    if (!activate) mainWindow_->setFlag(Qt::WindowDoesNotAcceptFocus, true);
    mainWindow_->setVisibility(QWindow::Windowed);
    if (!activate) mainWindow_->setFlag(Qt::WindowDoesNotAcceptFocus, false);
}

void DesktopWindowPlacement::applyStartupChrome(bool activate)
{
    if (!mainWindow_) return;

    sticky_ = false;
#ifdef Q_OS_WIN
    desktop_.reset();
#endif
    sizeToAvailableGeometry();
    sticky_ = true;
#ifdef Q_OS_WIN
    // Pin the hidden HWND before its first frame, including the intro.
    desktop_ = std::make_unique<DesktopPlacement>(nullptr, true);
    desktop_->attach(mainWindow_);
#endif
    showCanvas(false);
    if (activate) bringToFront();
}

void DesktopWindowPlacement::restorePinned()
{
    if (!mainWindow_) return;
    if (!mainWindow_->isVisible() || mainWindow_->visibility() == QWindow::Minimized) {
#ifdef Q_OS_WIN
        if (sticky_ && mainWindow_->handle()) {
            // Qt's normal restore can activate the window synchronously.
            ShowWindow(reinterpret_cast<HWND>(mainWindow_->winId()), SW_SHOWNOACTIVATE);
        } else
#endif
            showCanvas(false);
    }
    dismiss();
}

void DesktopWindowPlacement::showNormal(bool activate)
{
    if (!mainWindow_) return;
    sticky_ = false;

#ifdef Q_OS_WIN
    desktop_.reset();
    const bool wasFrameless = mainWindow_->flags().testFlag(Qt::FramelessWindowHint);
#endif

    mainWindow_->setFlags(Qt::Tool | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                          Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
#ifdef Q_OS_WIN
    // During setFlags Qt still handles WM_NCCALCSIZE as a frameless window.
    // Refresh the frame before Qt positions the saved client rectangle.
    if (wasFrameless && mainWindow_->handle())
        SetWindowPos(reinterpret_cast<HWND>(mainWindow_->winId()), nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
#endif
    showCanvas(activate);
}

void DesktopWindowPlacement::bringToFront()
{
    if (!mainWindow_) return;
#ifdef Q_OS_WIN
    // Restoring a minimised HWND can activate it synchronously, even if
    // the Qt window was given WindowDoesNotAcceptFocus for the show.
    const auto previous = DesktopPlacement::foregroundWindow();
#endif
    if (!mainWindow_->isVisible() || mainWindow_->visibility() == QWindow::Minimized)
        showCanvas(false);
#ifdef Q_OS_WIN
    if (desktop_) {
        desktop_->bringToFront(previous);
        return;
    }
#endif
    mainWindow_->requestActivate();
    mainWindow_->raise();
}

bool DesktopWindowPlacement::raised() const
{
#ifdef Q_OS_WIN
    return desktop_ && desktop_->raised();
#else
    return false;
#endif
}

void DesktopWindowPlacement::dismiss()
{
#ifdef Q_OS_WIN
    if (desktop_) desktop_->dismiss();
#endif
}

void DesktopWindowPlacement::minimize()
{
    if (!mainWindow_) return;

#ifdef Q_OS_WIN
    desktop_.reset();
    // Minimising an inactive canvas with Qt's activating show command can
    // switch focus to a different app behind the one the user was using.
    if (sticky_ && mainWindow_->handle() && !mainWindow_->isActive())
        ShowWindow(reinterpret_cast<HWND>(mainWindow_->winId()), SW_SHOWMINNOACTIVE);
    else
        mainWindow_->showMinimized();
#else
    mainWindow_->setVisibility(QWindow::Minimized);
#endif
}

void DesktopWindowPlacement::stickyFullscreen(bool activate)
{
    applyStartupChrome(activate);
}
