#pragma once

#include <QHash>
#include <QString>
#include <algorithm>

// Attached to one pending camera request on one authenticated route. No
// retained image, URL, credential, or replay buffer. QML already keeps one
// in-progress decode and one replaceable latest frame per visible tile.
struct DesktopCameraConsumers {
    QString watchKey;
    QString entity;
    QString registry;
    int fps = 0;
    QHash<QString, int> joinedAfter;

    bool orphaned(int sequence) const {
        return std::none_of(joinedAfter.cbegin(), joinedAfter.cend(),
                            [sequence](int after) { return after < sequence; });
    }

    bool eligible(const QString &consumer, int sequence) const {
        // A late joiner cannot consume old packets. If their recipients all
        // left before presenting them, the broker returns their credits.
        return consumer.isEmpty() ? orphaned(sequence) : joinedAfter.value(consumer, sequence) < sequence;
    }
};
