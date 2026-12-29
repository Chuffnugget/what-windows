#pragma once
#include <QObject>
#include <QFuture>
#include <QAbstractNativeEventFilter>
#include <QPointer>
#include <QRect>
#include <QSettings>
#include "DesktopHomeAssistant.h"
#include "DesktopIconLibrary.h"
#include <memory>

class DesktopBackend;
class DesktopWindowPlacement;
class QQmlApplicationEngine;
class QQuickWindow;
class QScreen;

// One optional canvas, owned by WHAT. No separate app identity, startup entry,
// mandatory tray icon or process; its QML engine and profile writer exist only while open.
class WhatDesktop final : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY configurationChanged)
    Q_PROPERTY(bool openOnStart READ openOnStart WRITE setOpenOnStart NOTIFY configurationChanged)
    Q_PROPERTY(bool windowed READ windowed WRITE setWindowed NOTIFY configurationChanged)
    Q_PROPERTY(QString hotkey READ hotkey NOTIFY configurationChanged)
    Q_PROPERTY(QString hotkeyError READ hotkeyError NOTIFY configurationChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(QString monitor READ monitor WRITE setMonitor NOTIFY monitorsChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)
    Q_PROPERTY(QString profileDirectory READ profileDirectory CONSTANT)
    Q_PROPERTY(DesktopHomeAssistant *homeAssistant READ homeAssistant CONSTANT)
    Q_PROPERTY(DesktopIconLibrary *iconLibrary READ iconLibrary CONSTANT)
public:
    WhatDesktop(QSettings &settings, const QString &directory, bool testing, QObject *parent = nullptr);
    ~WhatDesktop() override;
    bool enabled() const;
    bool openOnStart() const;
    bool windowed() const;
    QString hotkey() const;
    QString hotkeyError() const { return hotkeyError_; }
    Q_INVOKABLE bool setHotkey(const QString &text);
    QVariantList monitors() const;
    QString monitor() const;
    void setMonitor(const QString &id);
    bool running() const;
    QString lastError() const { return error_; }
    QString profileDirectory() const { return directory_; }
    DesktopHomeAssistant *homeAssistant() const { return homeAssistant_; }
    DesktopIconLibrary *iconLibrary();
    void setDisplays(const QVariantMap &value);
    Q_INVOKABLE bool addEntityWidget(const QString &installationId, const QVariantMap &entity);
    QQuickWindow *window() const;
    void setMainWindow(QQuickWindow *window);
    void setEnabled(bool enabled);
    Q_INVOKABLE void setEnabledFromWizard(bool enabled);
    void setOpenOnStart(bool enabled);
    void setWindowed(bool enabled);
    Q_INVOKABLE bool open();
    Q_INVOKABLE bool open(bool windowed);
    Q_INVOKABLE bool bringToFront();
    Q_INVOKABLE void minimise();
    void performIconAction(const QString &action);
    Q_INVOKABLE void close();
    bool flush();
    QFuture<bool> flushForExport();
    bool prepareForExit();
    void shutdown();
public slots:
    void quitApplication();
signals:
    void monitorCommand(const QVariantMap &arguments);
    void monitorStateRequested();
    void configurationChanged();
    void stateChanged();
    void monitorsChanged();
    void diagnostic(const QString &message);
private slots:
    void dismissOverlay();
    void queueClose();
    void reportError(const QString &message);
private:
    void configureEnabled(bool value, bool openNow);
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;
    bool registerHotkey(const QString &text);
    void releaseHotkey();
    void toggleDesktop();
    QString hotkeyError_;
    int hotkeyId_ = 0;
    // A queued callback can outlive the canvas or a shortcut registration.
    quint64 canvasGeneration_ = 0;
    quint64 hotkeyGeneration_ = 0;
    bool glowUpdateQueued_ = false;
    void updateMainWindowGlow();
    void watchScreen(QScreen *screen);
    QString monitorId(QScreen *screen) const;
    QScreen *screenForId(const QString &id) const;
    void refreshMonitors();
    void placeOnMonitor(bool force = false, QRect bounds = {});
    void saveWindowGeometry();
    QRect savedWindowGeometry() const;
    mutable QHash<QScreen *, QString> monitorIds_;
    QPointer<QScreen> placedScreen_;
    QRect placedArea_;
    QRect normalBounds_;
    bool showCanvas(bool asWindow, bool activate);
    QPointer<QQuickWindow> mainWindow_;
    QSettings &settings_;
    DesktopHomeAssistant *homeAssistant_;
    DesktopIconLibrary *iconLibrary_ = nullptr;
    QString directory_;
    QString error_;
    bool testing_;
    bool shuttingDown_ = false;
    bool windowed_ = false;
    // Destroy QML first: its destruction handlers may still save to the backend.
    std::unique_ptr<DesktopBackend> backend_;
    std::unique_ptr<DesktopWindowPlacement> placement_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QPointer<QQuickWindow> window_;
};
