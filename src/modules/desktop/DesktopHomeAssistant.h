#pragma once

#include "comms/NetworkServiceCamera.h"

#include <QDeadlineTimer>
#include <QtQmlIntegration/qqmlintegration.h>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QSharedPointer>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

struct DesktopCameraConsumers;

class DesktopReadingUpdates final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
signals:
    void changed();
};

// Owned by a single QML detail view. Dispatch in C++ so unrelated charts
// never have to convert a recorder response into a JavaScript value.
class DesktopDetailReply : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    using QObject::QObject;
signals:
    void finished(QString requestId, bool ok, QVariantMap payload);
};

// Bindings persist installation and registry IDs. Route IDs exist only for the
// lifetime of one authenticated connection and must never be saved in profiles.
class DesktopHomeAssistant : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The Desktop backend owns the Home Assistant connection.")
    Q_PROPERTY(QVariantList installations READ installations NOTIFY installationsChanged)
    Q_PROPERTY(QString defaultInstallationId READ defaultInstallationId NOTIFY defaultInstallationIdChanged)
public:
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)
    Q_PROPERTY(int maximumActionTemplates READ maximumActionTemplates CONSTANT)
    int maximumActionTemplates() const;
    explicit DesktopHomeAssistant(QObject *parent = nullptr);
    QVariantList pages() const;
    Q_INVOKABLE bool openPage(const QString &installation, const QString &pageKey) const;
    QVariantList installations() const;
    QString defaultInstallationId() const { return defaultInstallation_; }
    Q_INVOKABLE QString bindingKey(const QVariantMap &binding) const;
    Q_INVOKABLE QVariantMap watch(const QString &installation, const QVariantMap &binding);
    Q_INVOKABLE void unwatch(const QString &handle);
    Q_INVOKABLE void setDashboardMotion(QObject *board, const QString &installation);
    Q_INVOKABLE QVariantMap state(const QString &installation, const QVariantMap &binding) const;
    Q_INVOKABLE QVariantList filterStates(const QString &installation, const QStringList &handles) const;
    Q_INVOKABLE QString search(const QString &installation, const QString &query, const QString &kind,
                               int offset, const QString &area = {}, const QString &domain = {});
    Q_INVOKABLE QString searchDevice(const QString &installation, const QString &deviceId, int offset);
    Q_INVOKABLE QString listDashboards(const QString &installation);
    Q_INVOKABLE QString fetchDashboard(const QString &installation, const QString &urlPath);
    Q_INVOKABLE QString act(const QString &installation, const QVariantMap &binding, const QString &action,
                            const QVariantMap &data);
    Q_INVOKABLE QString actWithTemplates(const QString &installation, const QVariantMap &binding,
                                         const QString &action, const QVariantMap &data, const QVariantMap &expressions);
    Q_INVOKABLE QString detail(const QString &installation, const QVariantMap &binding, const QString &kind,
                               const QVariantMap &options);
    Q_INVOKABLE QString detailFor(DesktopDetailReply *reply, const QString &installation,
                                  const QVariantMap &binding, const QString &kind, const QVariantMap &options);
    Q_INVOKABLE bool cameraStreaming(const QString &installation) const;
    Q_INVOKABLE bool cameraSlotAvailable(const QString &installation) const;
    Q_INVOKABLE QString openCamera(const QString &installation, const QVariantMap &binding, int fps);
    Q_INVOKABLE void ackCamera(const QString &requestId, int sequence);
    Q_INVOKABLE QVariantMap acquireCamera(const QString &installation, const QVariantMap &binding, int fps);
    Q_INVOKABLE void releaseCamera(const QString &requestId, const QString &consumer);
    Q_INVOKABLE void presentCameraFrame(const QString &requestId, const QString &consumer, int sequence);
    void acceptCameraFrame(const QString &requestId, const QString &consumer, int sequence);
    Q_INVOKABLE void cancel(const QString &requestId);
    void setInstallations(const QVariantList &entries, const QString &preferredId = {});
    void setConnection(const QString &installation, const QVariantMap &status);
    void setRoute(const QString &installation, const QString &route);
    void receiveMessage(const QString &installation, const QString &route, const QVariantMap &message);
    void setLocalSource(const QString &pc, QSettings *settings);
    QSet<QString> localReadingIds() const;
    void updateLocalReadings(const QSet<QString> &sampled, const QVariantList &rows);
signals:
    void installationsChanged();
    void localOriginsChanged();
    void defaultInstallationIdChanged();
    void watchCapacityAvailable(QString installation);
    void readingsChanged(QString installation);
    void watchCapacityNeeded(QString installation);
    void result(QString requestId, bool ok, QVariantMap payload);
    void cameraFrame(QString requestId, int sequence, QString image);
    void cameraSlotReleased(QString installation);
    void request(QString installation, QString route, QJsonObject message);
private:
    friend class ChuffHudTests;
    friend class DesktopModuleTests;
    void cancelPending(const QString &requestId);
    struct Watched {
        DesktopReadingUpdates *updates = nullptr;
        QVariantMap binding;
        QVariantMap row;
        QVariantMap origin;
        QVariantMap sample;
        int attributeReferences = 0;
        int references = 0;
        qsizetype bindingBytes = 0;
    };
    struct DetailRead {
        QJsonObject message;
        int busyReplies = 0;
        bool cameraPreview() const { return message["kind"] == "camera"; }
    };
    struct House {
        QString name;
        bool enabled = false;
        bool connected = false;
        bool templates = false;
        bool cameraStream = false;
        bool dashboardImport = false;
        qsizetype bindingBytes = 0;
        qint64 lastSeen = 0;
        QString route;
        QString subscription;
        QString requestedSubscription;
        QSet<QString> requestedKeys;
        QSet<QString> snapshotMissing;
        QPointer<QObject> movingBoard;
        QDeadlineTimer watchDeadline;
        int retryDelayMs = 250;
        QList<DetailRead> detailQueue;
        QList<QDeadlineTimer> detailWindow;
        bool preferCameraPreview = false;
        QDeadlineTimer nextDetail;
        QUrl webBase;
        QHash<QString, Watched> readings;
    };
    static QVariantMap currentRow(const House &house, const Watched &reading, bool remoteAttributes);
    struct Pending {
        QString installation;
        QString route;
        QString op;
        QDeadlineTimer deadline;
        DetailRead detail;
        DesktopCameraFlow camera{};
        QSharedPointer<DesktopCameraConsumers> consumers{};
    };
    QString send(const QString &installation, const QString &op, QJsonObject parameters,
                 QSharedPointer<DesktopCameraConsumers> consumers = {});
    void revokeCameraConsumers(const QString &installation, const QString &watchKey);
    void scheduleSubscription(const QString &installation, bool watchChange = false);
    void armSubscriptionTimer(int delayMs);
    void retrySubscription(const QString &installation, const QString &id);
    void flushSubscriptions();
    void scheduleDetails(int delayMs = 0);
    void flushDetails();
    void retire(const QString &installation);
    void updateDeadlineTimer();
    void acceptRows(const QString &installation, const QVariantMap &message);
    void notifyReading(const QString &installation, const QString &key);
    void failLater(const QString &requestId, const QString &reason, const QString &code = {});
    QStringList order_;
    void rememberOrigin(const QString &installation, const QString &key, const QVariantMap &origin);
    QString pc_;
    QSettings *settings_ = nullptr;
    QVariantMap origins_;
    QSet<QString> attributeHandles_;
    QString defaultInstallation_;
    QHash<QString, House> houses_;
    QHash<QString, QPair<QString, QString>> watches_;
    QHash<QString, Pending> pending_;
    QHash<QString, QPointer<DesktopDetailReply>> detailReplies_;
    // The subscription request finishes on the first packet. A multipart
    // snapshot still needs a deadline until its final rows have arrived.
    QHash<QString, QDeadlineTimer> snapshotDeadlines_;
    QSet<QString> dirty_;
    QTimer flushTimer_;
    QTimer detailTimer_;
    QTimer deadlineTimer_;
};
