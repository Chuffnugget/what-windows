#pragma once
#include <QJsonArray>
#include <QByteArray>

// Called only by the dedicated media worker. Track metadata is opt-in.
QJsonArray readMediaSessions(bool includeTitles);

// Downscale to at most 512 px on the longest edge, JPEG-encode within the wire
// size cap and return the result as Base64. Returns an empty array when the
// input is not a decodable image or cannot fit under the cap. Exported so the
// test suite can verify the encoder without a live media session.
QByteArray encodeAlbumArt(const QByteArray &imageData);
