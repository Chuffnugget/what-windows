#pragma once

#include <QObject>
#include <QPointer>
#include <memory>

class QWindow;
#ifdef Q_OS_WIN
class DesktopPlacement;
#endif

class DesktopWindowPlacement : public QObject
{
    Q_OBJECT
public:
    explicit DesktopWindowPlacement(QObject* parent = nullptr);
    ~DesktopWindowPlacement() override;

    void setMainWindow(QWindow* win);

    // Re-apply your “desktop sticky + fullscreen minus taskbar” chrome
    Q_INVOKABLE void applyStartupChrome(bool activate = false);

    // Convenience ops used by tray:
    Q_INVOKABLE void showNormal(bool activate = true);
    void showCanvas(bool activate);
    void restorePinned();
    void bringToFront();
    bool raised() const;
    void dismiss();
    Q_INVOKABLE void minimize();
    Q_INVOKABLE void stickyFullscreen(bool activate = false); // same as applyStartupChrome()

private:
    void sizeToAvailableGeometry(); // fills the screen minus taskbar

    QPointer<QWindow> mainWindow_;
    bool sticky_ = false;
#ifdef Q_OS_WIN
    std::unique_ptr<DesktopPlacement> desktop_;
#endif
};
