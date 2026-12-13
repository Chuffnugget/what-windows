#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <utility>

// Owned exclusively by the network worker. One-second buckets cover the current
// second and the preceding 59 seconds. Never retain sensor values or payloads.
class PublishingStats {
    static constexpr int window = 60;
    struct Totals {
        qint64 bytes = 0, held = 0, initial = 0;
    };
    struct Reading {
        QString source, name;
        qint64 changes = 0;
    };
    struct Activity : Reading {
        std::array<quint32, window> history{};
    };
    QHash<QString, Activity> active;
    std::array<Totals, window> totals{};
    qint64 first = -1, second = -1;

    void advance(qint64 now) {
        const auto current = now / 1000;
        if (second == current)
            return;
        if (second < 0 || current - second >= window) {
            active.clear();
            totals = {};
            second = current;
            return;
        }
        // Only one pass over the changed IDs even after sleep or a stalled route.
        for (auto it = active.begin(); it != active.end();) {
            for (auto i = second + 1; i <= current; ++i) {
                auto &expired = it->history[i % window];
                it->changes -= expired;
                expired = 0;
            }
            if (it->changes == 0)
                it = active.erase(it);
            else
                ++it;
        }
        while (second < current)
            totals[++second % window] = {};
    }

public:
    void suppress(qint64 now, int changes) {
        if (changes <= 0)
            return;
        advance(now);
        totals[second % window].held += changes;
    }

    void sent(qint64 now, qint64 bytes, const QJsonArray &rows, bool initial, bool delta,
              const QJsonObject &previous) {
        advance(now);
        if (first < 0)
            first = now;
        auto &bucket = totals[second % window];
        bucket.bytes += bytes;
        if (initial) {
            bucket.initial += rows.size();
            return;
        }
        for (const auto &value : rows) {
            const auto row = value.toObject();
            const auto id = row.value("id").toString();
            // A mandatory metadata refresh, or a client without delta support,
            // can resend every reading without changing any states.
            if (!delta && previous.value(id) == value)
                continue;
            auto &entry = active[id];
            entry.source = row.value("source").toString();
            entry.name = row.value("name").toString();
            ++entry.changes;
            ++entry.history[second % window];
        }
    }

    // Build a combined report only on request, never on the GUI thread.
    struct Report {
        QHash<QString, Reading> readings;
        Totals sum;
        double seconds = 0;

        QVariantMap toMap() const {
            QHash<QString, qint64> modules;
            qint64 count = 0;
            using Ranking = QPair<QString, qint64>;
            QList<Ranking> top;
            top.reserve(readings.size());
            for (auto it = readings.cbegin(); it != readings.cend(); ++it) {
                count += it->changes;
                modules[it->source] += it->changes;
                top.append(Ranking{it.key(), it->changes});
            }
            const auto busiest = [](const Ranking &a, const Ranking &b) {
                return a.second == b.second ? a.first < b.first : a.second > b.second;
            };
            const qsizetype size = qMin(qsizetype(5), top.size());
            std::partial_sort(top.begin(), top.begin() + size, top.end(), busiest);
            QVariantList sensors;
            for (qsizetype i = 0; i < size; ++i) {
                const auto &id = top.at(i).first;
                const auto &row = readings.constFind(id).value();
                sensors.append(QVariantMap{{"id", id}, {"name", row.name}, {"source", row.source},
                                           {"changes", row.changes}});
            }
            QList<Ranking> byModule;
            for (auto it = modules.cbegin(); it != modules.cend(); ++it)
                byModule.append(Ranking{it.key(), it.value()});
            std::sort(byModule.begin(), byModule.end(), busiest);
            QVariantList sources;
            for (const auto &module : std::as_const(byModule))
                sources.append(QVariantMap{{"source", module.first}, {"changes", module.second}});
            return {{"seconds", seconds}, {"changed", count}, {"held", sum.held}, {"initial", sum.initial},
                    {"bytes", sum.bytes}, {"sensors", sensors}, {"modules", sources}};
        }
    };

    void collect(qint64 now, Report &out) {
        if (first < 0)
            return;
        advance(now);
        const auto start = qMax(first, (second - window + 1) * 1000);
        out.seconds = qMax(out.seconds, qMax(1.0, double(now - start) / 1000.0));
        for (const auto &bucket : totals) {
            out.sum.bytes += bucket.bytes;
            out.sum.held += bucket.held;
            out.sum.initial += bucket.initial;
        }
        for (auto it = active.cbegin(); it != active.cend(); ++it) {
            auto &row = out.readings[it.key()];
            row.source = it->source;
            row.name = it->name;
            row.changes += it->changes;
        }
    }
};
