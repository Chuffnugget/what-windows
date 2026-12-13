#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QString>

struct HwinfoSnapshot {
    bool valid = false;
    QString status;
    QString details;
    qint64 pollTime = 0;
    quint32 pollPeriod = 2000;
    QJsonArray readings;
    bool mappingUnavailable = false;
};

// Own parser; no bundled HWiNFO SDK/header or proprietary binaries.
class HwinfoReader {
public:
    static HwinfoSnapshot parse(const QByteArray &bytes);
    HwinfoSnapshot read(bool testMode = false) const;
    HwinfoSnapshot readTestMapping(const wchar_t *mappingName, const wchar_t *mutexName) const;

private:
    HwinfoSnapshot readMapping(const wchar_t *mappingName, const wchar_t *mutexName, bool testMode) const;
    QString missingMemoryStatus() const;

    mutable QByteArray previousBytes;
    mutable HwinfoSnapshot previousSnapshot;
    mutable QElapsedTimer processCheckAge;
    mutable QString missingMemoryMessage;
};
