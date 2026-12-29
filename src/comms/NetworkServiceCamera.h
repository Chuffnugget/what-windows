#pragma once

#include <QStringView>
#include <algorithm>
#include <array>
#include <chrono>

// Track credit on both sides of the queued connection. The network worker
// bounds queued GUI events, and the desktop only acknowledges a delivered
// frame once. Defer credit for superseded frames until a decoder is free.
struct DesktopCameraFlow {
    static constexpr int maxStreams = 2;
    static constexpr std::chrono::seconds frameTimeout{15};
    static constexpr int maxWidth = 960;
    static constexpr int maxHeight = 540;
    static constexpr int maxJpegBytes = 220000;
    static constexpr QStringView prefix = u"data:image/jpeg;base64,";

    static bool validRate(int fps) {
        return fps == 5 || fps == 10 || fps == 15 || fps == 24 || fps == 30;
    }

    static bool validUri(QStringView image) {
        const auto length = image.size() - prefix.size();
        return length > 0 && length <= ((maxJpegBytes + 2) / 3) * 4 && length % 4 == 0 &&
               image.startsWith(prefix) && image.sliced(prefix.size()).startsWith(u"/9j/");
    }

    bool canReceive(int sequence) const {
        return sequence > latest && (!waiting[0] || !waiting[1]);
    }

    void receive(int sequence) {
        waiting[waiting[0] ? 1 : 0] = latest = sequence;
    }

    int latestSequence() const { return latest; }

    std::array<int, 2> pendingSequences() const {
        auto result = waiting;
        if (result[0] > result[1]) std::swap(result[0], result[1]);
        return result;
    }

    bool acknowledge(int sequence) {
        if (sequence <= 0) return false;
        const auto pending = std::find(waiting.begin(), waiting.end(), sequence);
        if (pending == waiting.end()) return false;
        *pending = 0;
        return true;
    }

private:
    int latest = 0;
    std::array<int, 2> waiting{};
};
