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

void DesktopWindowPlacement::applyStartupChrome()
{
    if (!mainWindow_) return;

    sticky_ = false;
#ifdef Q_OS_WIN
    desktop_.reset();
#endif
    sizeToAvailableGeometry();
    mainWindow_->setVisibility(QWindow::Windowed);
    sticky_ = true;
#ifdef Q_OS_WIN
    if (!desktop_) desktop_ = std::make_unique<DesktopPlacement>(nullptr, true);
    desktop_->attach(mainWindow_);
#endif
}

void DesktopWindowPlacement::showNormal()
{
    if (!mainWindow_) return;
    sticky_ = false;

#ifdef Q_OS_WIN
    desktop_.reset();
#endif

    mainWindow_->setFlags(Qt::Tool | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                          Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
    mainWindow_->setVisibility(QWindow::Windowed);
}

void DesktopWindowPlacement::bringToFront()
{
    if (!mainWindow_) return;
    if (!mainWindow_->isVisible() || mainWindow_->visibility() == QWindow::Minimized)
        mainWindow_->showNormal();
#ifdef Q_OS_WIN
    if (desktop_) {
        desktop_->bringToFront();
        return;
    }
#endif
    mainWindow_->requestActivate();
    mainWindow_->raise();
}

void DesktopWindowPlacement::minimize()
{
    if (!mainWindow_) return;

#ifdef Q_OS_WIN
    desktop_.reset();
    mainWindow_->showMinimized();
#else
    mainWindow_->setVisibility(QWindow::Minimized);
#endif
}

void DesktopWindowPlacement::stickyFullscreen()
{
    applyStartupChrome();
}
