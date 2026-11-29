#pragma once

#include <QDeadlineTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// Bindings persist installation and registry IDs. Route IDs exist only for the
// lifetime of one authenticated connection and must never be saved in profiles.
class DesktopHomeAssistant final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList installations READ installations NOTIFY installationsChanged)
    Q_PROPERTY(QString defaultInstallationId READ defaultInstallationId NOTIFY defaultInstallationIdChanged)
public:
    Q_PROPERTY(QVariantList pages READ pages CONSTANT)
    explicit DesktopHomeAssistant(QObject *parent = nullptr);
    QVariantList pages() const;
    Q_INVOKABLE bool openPage(const QString &installation, const QString &pageKey) const;
    QVariantList installations() const;
    QString defaultInstallationId() const { return defaultInstallation_; }
    Q_INVOKABLE QString bindingKey(const QVariantMap &binding) const;
    Q_INVOKABLE QVariantMap watch(const QString &installation, const QVariantMap &binding);
    Q_INVOKABLE void unwatch(const QString &handle);
    Q_INVOKABLE QVariantMap state(const QString &installation, const QVariantMap &binding) const;
    Q_INVOKABLE QString search(const QString &installation, const QString &query, const QString &kind,
                               int offset, const QString &area = {}, const QString &domain = {});
    Q_INVOKABLE QString act(const QString &installation, const QVariantMap &binding, const QString &action,
                            const QVariantMap &data);
    Q_INVOKABLE QString actWithTemplates(const QString &installation, const QVariantMap &binding,
                                         const QString &action, const QVariantMap &data, const QVariantMap &expressions);
    Q_INVOKABLE QString detail(const QString &installation, const QVariantMap &binding, const QString &kind,
                               const QVariantMap &options);
    Q_INVOKABLE void cancel(const QString &requestId);
    void setInstallations(const QVariantList &entries, const QString &preferredId = {});
    void setConnection(const QString &installation, const QVariantMap &status);
    void setRoute(const QString &installation, const QString &route);
    void receiveMessage(const QString &installation, const QString &route, const QVariantMap &message);
signals:
    void installationsChanged();
    void defaultInstallationIdChanged();
    void stateChanged(QString installation, QString bindingKey);
    void watchCapacityAvailable(QString installation);
    void result(QString requestId, bool ok, QVariantMap payload);
    void request(QString installation, QString route, QJsonObject message);
private:
    struct Watched {
        QVariantMap binding;
        QVariantMap row;
        int references = 0;
        qsizetype bindingBytes = 0;
    };
    struct House {
        QString name;
        bool enabled = false;
        bool connected = false;
        bool templates = false;
        qsizetype bindingBytes = 0;
        qint64 lastSeen = 0;
        QString route;
        QString subscription;
        QUrl webBase;
        QHash<QString, Watched> readings;
    };
    struct Pending {
        QString installation;
        QString route;
        QString op;
        QDeadlineTimer deadline;
    };
    QString send(const QString &installation, const QString &op, QJsonObject parameters);
    void scheduleSubscription(const QString &installation);
    void flushSubscriptions();
    void retire(const QString &installation);
    void acceptRows(const QString &installation, const QVariantMap &message, bool snapshot);
    void failLater(const QString &requestId, const QString &reason);
    QStringList order_;
    QString defaultInstallation_;
    QHash<QString, House> houses_;
    QHash<QString, QPair<QString, QString>> watches_;
    QHash<QString, Pending> pending_;
    QSet<QString> dirty_;
    QTimer flushTimer_;
    QTimer deadlineTimer_;
};
