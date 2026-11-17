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
        // Restoring through the taskbar bypasses WhatDesktop::open(). Reattach
        // after an explicit minimise so it still returns to the desktop.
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

    mainWindow_->setVisibility(QWindow::Windowed);
    mainWindow_->setFlags(Qt::FramelessWindowHint | Qt::Window);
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
    mainWindow_->show();
    sticky_ = true;
#ifdef Q_OS_WIN
    // Keep a top-level taskbar window; parenting to Explorer would remove it
    // from the taskbar and can change the process's DPI awareness.
    const auto hwnd = reinterpret_cast<HWND>(mainWindow_->winId());
    const auto style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, (style | WS_EX_APPWINDOW) & ~WS_EX_TOOLWINDOW);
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

    mainWindow_->setFlags(Qt::Window);
    mainWindow_->setVisibility(QWindow::Windowed);
    mainWindow_->show();
    mainWindow_->raise();
    mainWindow_->requestActivate();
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
