#include "MediaSessions.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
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
constexpr qint64 kAlbumArtMaxPixels = 4096 * 4096;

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

QByteArray fetchAlbumArt(const GlobalSystemMediaTransportControlsSessionMediaProperties &properties) {
    using namespace Windows::Storage::Streams;
    const auto reference = properties.Thumbnail();
    if (!reference)
        return {};
    const auto stream = awaitMedia(reference.OpenReadAsync());
    if (!stream)
        return {};
    const auto size = stream.Size();
    if (size == 0 || size > kAlbumArtMaxInput)
        return {};
    const auto count = static_cast<uint32_t>(size);
    auto buffer = Buffer(count);
    const auto input = stream.GetInputStreamAt(0);
    if (!input)
        return {};
    const auto read = awaitMedia(input.ReadAsync(buffer, count, InputStreamOptions::None));
    if (!read || read.Length() != count)
        return {};
    return QByteArray(reinterpret_cast<const char *>(read.data()), static_cast<int>(count));
}

void appendMediaDetails(JsonArray &rows, const GlobalSystemMediaTransportControlsSession &session,
                        AlbumArtCache &cache) {
    auto title = JsonValue::CreateNullValue();
    auto artist = JsonValue::CreateNullValue();
    QByteArray thumbnail;
    if (session) {
        try {
            const auto properties = awaitMedia(session.TryGetMediaPropertiesAsync());
            if (properties) {
                title = text(properties.Title());
                artist = text(properties.Artist());
                thumbnail = fetchAlbumArt(properties);
            }
        } catch (const hresult_error &) {
            // A session closing mid-read or a thumbnail timeout must leave
            // playback controls and any metadata already read intact.
        }
    }
    add(rows, L"win_media_title", L"Media", L"Track title", title);
    add(rows, L"win_media_artist", L"Media", L"Artist", artist);
    const auto art = cache.update(thumbnail);
    add(rows, L"win_media_album_art", L"Media", L"Album art",
        art.isEmpty() ? JsonValue::CreateNullValue()
                      : JsonValue::CreateStringValue(QString::fromLatin1(art).toStdWString()),
        L"image");
}
} // namespace

QByteArray AlbumArtCache::update(const QByteArray &thumbnail) {
    if (thumbnail.isEmpty() || thumbnail.size() > kAlbumArtMaxInput) {
        digest.clear();
        encoded.clear();
        return {};
    }
    // Radio and browser sessions can change the picture without changing any
    // track metadata. Sample the stream on each media poll, then skip decoding
    // unchanged bytes. A missing or malformed cover never returns the old one.
    const auto current = QCryptographicHash::hash(thumbnail, QCryptographicHash::Sha256);
    if (current != digest) {
        encoded = encodeAlbumArt(thumbnail);
        digest = current;
    }
    return encoded;
}

QByteArray encodeAlbumArt(const QByteArray &imageData) {
    if (imageData.isEmpty() || imageData.size() > kAlbumArtMaxInput)
        return {};
    QBuffer source;
    source.setData(imageData);
    if (!source.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&source);
    if (!QList<QByteArray>{"png", "jpeg", "jpg", "webp", "gif", "bmp"}.contains(reader.format()))
        return {};
    const auto size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > kAlbumArtMaxPixels)
        return {};
    if (size.width() > kAlbumArtMaxEdge || size.height() > kAlbumArtMaxEdge)
        reader.setScaledSize(size.scaled(kAlbumArtMaxEdge, kAlbumArtMaxEdge, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull())
        return {};
    // JPEG has no alpha channel; flatten so transparent pixels cannot encode
    // as artifacts.
    image = image.convertToFormat(QImage::Format_RGB32);
    // A photo-like image that still exceeds the cap at the lowest quality on
    // the 512 px edge gets one more chance at a smaller edge before giving up.
    for (const int edge : {kAlbumArtMaxEdge, kAlbumArtFallbackEdge}) {
        QImage candidate = image;
        if (image.width() > edge || image.height() > edge)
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
    // Each Controller owns a dedicated long-lived media worker.
    thread_local AlbumArtCache cache;
    if (!includeTitles)
        cache.update({});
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
            if (includeTitles)
                appendMediaDetails(rows, session, cache);
        } catch (hresult_error const &) {
            cache.update({});
            rows = JsonArray{};
            add(rows, L"win_media_status", L"Media", L"Collection status",
                text(L"Media API unavailable or access denied"));
        }
    }
    const auto json = winrt::to_string(rows.Stringify());
    return QJsonDocument::fromJson(QByteArray::fromStdString(json)).array();
}
