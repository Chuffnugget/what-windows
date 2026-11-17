#pragma once
#include <QObject>
#include <QStringList>

class DesktopIconLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(int count READ count NOTIFY readyChanged)
    Q_PROPERTY(QString version READ version NOTIFY readyChanged)
public:
    explicit DesktopIconLibrary(QObject *parent = nullptr);
    bool ready() const { return ready_; }
    int count() const;
    QString version() const;
    Q_INVOKABLE QString canonicalId(const QString &id) const;
    Q_INVOKABLE QString pathFor(const QString &id) const;
    Q_INVOKABLE QStringList search(const QString &query) const;
    // Native tray artwork already runs on a render worker and needs its path immediately.
    static QString pathForWorker(const QString &id);
signals:
    void readyChanged();
private:
    bool ready_ = false;
};
