#include "MediaSessions.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QHash>
#include <QImage>
#include <QJsonDocument>
#include <QMutex>
#include <QScopeGuard>
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <chrono>
#include <functional>

namespace {
using namespace winrt;
using namespace Windows::Data::Json;
using namespace Windows::Media::Control;

// Wire limits for win_media_album_art (kind "image"): the Base64 JPEG must fit
// the integration's validated cap, and pathological source streams are rejected
// before they can force a large allocation on the media worker.
constexpr int kAlbumArtMaxEdge = 512;
constexpr int kAlbumArtFallbackEdge = 384;
constexpr qint64 kAlbumArtMaxBase64 = 96 * 1024;
constexpr qint64 kAlbumArtMaxInput = 16 * 1024 * 1024;
constexpr int kAlbumArtCacheLimit = 32;

template <class Operation> auto awaitMedia(Operation operation) {
    if (operation.wait_for(std::chrono::seconds(2)) != Windows::Foundation::AsyncStatus::Completed) {
        operation.Cancel();
        throw hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return operation.GetResults();
}

JsonValue text(hstring value) {
    auto s = std::wstring(value);
    if (s.size() > 255)
        s.resize(255);
    return JsonValue::CreateStringValue(s);
}

void add(JsonArray &rows, const wchar_t *id, const wchar_t *group, const wchar_t *name, IJsonValue value,
         const wchar_t *kind = L"text") {
    JsonObject row;
    row.SetNamedValue(L"id", text(id));
    row.SetNamedValue(L"source", text(L"windows"));
    row.SetNamedValue(L"group", text(group));
    row.SetNamedValue(L"name", text(name));
    row.SetNamedValue(L"value", value);
    row.SetNamedValue(L"kind", text(kind));
    row.SetNamedValue(L"type", JsonValue::CreateNumberValue(0));
    row.SetNamedValue(L"unit", text(L""));
    row.SetNamedValue(L"available", JsonValue::CreateBooleanValue(value.ValueType() != JsonValueType::Null));
    row.SetNamedValue(L"state_class", text(kind == std::wstring(L"number") ? L"measurement" : L""));
    rows.Append(row);
}

QByteArray encodeJpeg(const QImage &image, int quality) {
    QByteArray buffer;
    QBuffer device(&buffer);
    if (!device.open(QIODevice::WriteOnly) || !image.save(&device, "JPEG", quality))
        return {};
    device.close();
    return buffer;
}

// Cached encoded art per track, keyed by a hash of the source app plus
// title and artist (the same title from different apps can carry different
// art). The media worker re-runs about every 15 seconds; without this cache
// the same thumbnail would be decoded and re-encoded on every cycle. Empty
// results are never cached: a null thumbnail is usually transient (the first
// poll after a track change often lands before the app has loaded its art),
// and re-fetching is nearly free — a null reference costs one OpenReadAsync.
QHash<QByteArray, QByteArray> &albumArtCache() {
    static QHash<QByteArray, QByteArray> cache;
    return cache;
}
QMutex &albumArtCacheMutex() {
    static QMutex mutex;
    return mutex;
}

QByteArray cachedAlbumArt(const QByteArray &key, const std::function<QByteArray()> &fetch) {
    {
        QMutexLocker lock(&albumArtCacheMutex());
        const auto it = albumArtCache().constFind(key);
        if (it != albumArtCache().constEnd())
            return it.value();
    }
    const auto value = fetch();
    if (value.isEmpty())
        return value;
    QMutexLocker lock(&albumArtCacheMutex());
    auto &cache = albumArtCache();
    if (cache.size() >= kAlbumArtCacheLimit)
        cache.clear();
    cache.insert(key, value);
    return value;
}

QByteArray fetchAlbumArt(const GlobalSystemMediaTransportControlsSessionMediaProperties &properties) {
    using namespace Windows::Storage::Streams;
    const auto reference = properties.Thumbnail();
    if (!reference)
        return {};
    const auto stream = awaitMedia(reference.OpenReadAsync());
    const auto size = stream.Size();
    if (size == 0 || size > kAlbumArtMaxInput)
        return {};
    const auto count = static_cast<uint32_t>(size);
    auto buffer = Buffer(count);
    const auto input = stream.GetInputStreamAt(0);
    const auto read = awaitMedia(input.ReadAsync(buffer, count, InputStreamOptions::None));
    const auto length = read.Length();
    if (length == 0)
        return {};
    return QByteArray(reinterpret_cast<const char *>(read.data()), static_cast<int>(length));
}
} // namespace

QByteArray encodeAlbumArt(const QByteArray &imageData) {
    if (imageData.isEmpty() || imageData.size() > kAlbumArtMaxInput)
        return {};
    QImage image;
    if (!image.loadFromData(imageData) || image.isNull())
        return {};
    // JPEG has no alpha channel; flatten so transparent pixels cannot encode
    // as artifacts.
    image = image.convertToFormat(QImage::Format_RGB32);
    if (image.width() > kAlbumArtMaxEdge || image.height() > kAlbumArtMaxEdge)
        image = image.scaled(kAlbumArtMaxEdge, kAlbumArtMaxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // A photo-like image that still exceeds the cap at the lowest quality on
    // the 512 px edge gets one more chance at a smaller edge before giving up.
    for (const int edge : {kAlbumArtMaxEdge, kAlbumArtFallbackEdge}) {
        QImage candidate = image;
        if (edge != kAlbumArtMaxEdge)
            candidate = candidate.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        for (const int quality : {85, 70, 55, 40}) {
            const auto jpeg = encodeJpeg(candidate, quality);
            if (jpeg.isEmpty())
                continue;
            const auto base64 = jpeg.toBase64();
            if (base64.size() <= kAlbumArtMaxBase64)
                return base64;
        }
    }
    return {};
}

QJsonArray readMediaSessions(bool includeTitles) {
    // All WinRT objects are released before this worker's COM apartment closes.
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const auto cleanup = qScopeGuard([] { winrt::uninit_apartment(); });
    JsonArray rows;
    {
        try {
            auto manager = awaitMedia(GlobalSystemMediaTransportControlsSessionManager::RequestAsync());
            auto session = manager.GetCurrentSession();
            add(rows, L"win_media_status", L"Media", L"Collection status",
                text(session ? L"Ready" : L"No media session"));
            add(rows, L"win_media_app", L"Media", L"Current media application",
                session ? text(session.SourceAppUserModelId()) : JsonValue::CreateNullValue());
            hstring state = L"No session";
            if (session)
                switch (session.GetPlaybackInfo().PlaybackStatus()) {
                case GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing:
                    state = L"Playing";
                    break;
                case GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused:
                    state = L"Paused";
                    break;
                case GlobalSystemMediaTransportControlsSessionPlaybackStatus::Stopped:
                    state = L"Stopped";
                    break;
                case GlobalSystemMediaTransportControlsSessionPlaybackStatus::Closed:
                    state = L"Closed";
                    break;
                case GlobalSystemMediaTransportControlsSessionPlaybackStatus::Changing:
                    state = L"Changing";
                    break;
                default:
                    state = L"Opened";
                }
            add(rows, L"win_media_state", L"Media", L"Playback state", text(state));
            if (session) {
                auto playback = session.GetPlaybackInfo();
                auto controls = playback.Controls();
                auto timeline = session.GetTimelineProperties();
                add(rows, L"win_media_can_play", L"Media", L"Play supported",
                    JsonValue::CreateBooleanValue(controls.IsPlayEnabled()), L"binary");
                add(rows, L"win_media_can_pause", L"Media", L"Pause supported",
                    JsonValue::CreateBooleanValue(controls.IsPauseEnabled()), L"binary");
                add(rows, L"win_media_can_stop", L"Media", L"Stop supported",
                    JsonValue::CreateBooleanValue(controls.IsStopEnabled()), L"binary");
                add(rows, L"win_media_can_next", L"Media", L"Next supported",
                    JsonValue::CreateBooleanValue(controls.IsNextEnabled()), L"binary");
                add(rows, L"win_media_can_previous", L"Media", L"Previous supported",
                    JsonValue::CreateBooleanValue(controls.IsPreviousEnabled()), L"binary");
                auto position = timeline.Position().count();
                if (playback.PlaybackStatus() ==
                    GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing)
                    position +=
                        std::max<int64_t>(0, (winrt::clock::now() - timeline.LastUpdatedTime()).count());
                if (timeline.EndTime().count() > 0)
                    position = std::min(position, timeline.EndTime().count());
                add(rows, L"win_media_position", L"Media", L"Playback position",
                    JsonValue::CreateNumberValue(double(std::max<int64_t>(0, position)) / 10000000),
                    L"number");
                add(rows, L"win_media_duration", L"Media", L"Duration",
                    JsonValue::CreateNumberValue(double(std::max<int64_t>(0, timeline.EndTime().count())) /
                                                 10000000),
                    L"number");
                add(rows, L"win_media_can_seek", L"Media", L"Seek supported",
                    JsonValue::CreateBooleanValue(controls.IsPlaybackPositionEnabled()), L"binary");
                add(rows, L"win_media_can_shuffle", L"Media", L"Shuffle supported",
                    JsonValue::CreateBooleanValue(controls.IsShuffleEnabled()), L"binary");
                add(rows, L"win_media_can_repeat", L"Media", L"Repeat supported",
                    JsonValue::CreateBooleanValue(controls.IsRepeatEnabled()), L"binary");
                auto shuffle = playback.IsShuffleActive();
                add(rows, L"win_media_shuffle", L"Media", L"Shuffle",
                    shuffle ? JsonValue::CreateBooleanValue(shuffle.Value()) : JsonValue::CreateNullValue(),
                    L"binary");
                auto repeat = playback.AutoRepeatMode();
                using Windows::Media::MediaPlaybackAutoRepeatMode;
                add(rows, L"win_media_repeat", L"Media", L"Repeat",
                    text(!repeat || repeat.Value() == MediaPlaybackAutoRepeatMode::None ? L"off"
                         : repeat.Value() == MediaPlaybackAutoRepeatMode::Track         ? L"one"
                                                                                        : L"all"));
            }
            if (includeTitles) {
                if (session) {
                    auto properties = awaitMedia(session.TryGetMediaPropertiesAsync());
                    const auto title = properties.Title();
                    const auto artist = properties.Artist();
                    add(rows, L"win_media_title", L"Media", L"Track title", text(title));
                    add(rows, L"win_media_artist", L"Media", L"Artist", text(artist));
                    // Album art gets its own failure domain: a broken or slow
                    // thumbnail must not reset the other readings through the
                    // catch below. The Base64 value bypasses text(), which
                    // truncates at 255 characters.
                    QByteArray art;
                    try {
                        const auto key = QCryptographicHash::hash(
                            (QString::fromStdWString(std::wstring(session.SourceAppUserModelId())) +
                             QChar(0x1f) + QString::fromStdWString(std::wstring(title)) + QChar(0x1f) +
                             QString::fromStdWString(std::wstring(artist)))
                                .toUtf8(),
                            QCryptographicHash::Sha256);
                        art = cachedAlbumArt(key, [&properties] { return encodeAlbumArt(fetchAlbumArt(properties)); });
                    } catch (hresult_error const &) {
                        // Transient thumbnail failure: emit no art this cycle
                        // and retry on the next one. Not cached, by design.
                    }
                    add(rows, L"win_media_album_art", L"Media", L"Album art",
                        art.isEmpty() ? JsonValue::CreateNullValue()
                                      : JsonValue::CreateStringValue(QString::fromLatin1(art).toStdWString()),
                        L"image");
                } else {
                    add(rows, L"win_media_title", L"Media", L"Track title", JsonValue::CreateNullValue());
                    add(rows, L"win_media_artist", L"Media", L"Artist", JsonValue::CreateNullValue());
                    add(rows, L"win_media_album_art", L"Media", L"Album art", JsonValue::CreateNullValue(),
                        L"image");
                }
            }
        } catch (hresult_error const &) {
            rows = JsonArray{};
            add(rows, L"win_media_status", L"Media", L"Collection status",
                text(L"Media API unavailable or access denied"));
        }
    }
    const auto json = winrt::to_string(rows.Stringify());
    return QJsonDocument::fromJson(QByteArray::fromStdString(json)).array();
}
