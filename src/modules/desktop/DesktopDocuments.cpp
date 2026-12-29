#include "DesktopDocuments.h"
#include "OfficePreview.h"
#include <QBuffer>
#include <QDir>
#include <QImageReader>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QFontMetricsF>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStringConverter>
#include <QXmlStreamReader>
#include <cmath>
#include <cstring>
#include <iterator>
#include <thread>

#include <windows.h>
#include <wincrypt.h>
#include <msopc.h>
#include <filter.h>
#include <ntquery.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

namespace {
using winrt::check_hresult;
using winrt::com_ptr;
const QStringList pictures = QStringLiteral("png jpg jpeg bmp webp gif").split(' ');
const QStringList formats = pictures + QStringLiteral("pdf docx pptx xlsx doc ppt xls txt log md rst csv tsv yaml yml json jsonl xml ini cfg conf toml sql css js ts py cpp h ps1 bat cmd html htm srt").split(' ');
constexpr int maxText = 256 * 1024;
constexpr int maxPart = 8 * 1024 * 1024;
constexpr int maxPages = 2048;

QVariantMap error(const QString &message) { return {{"error", message}}; }

// A profile contains a reference to a file the user chose on this PC. Never
// interpret a path typed into YAML or a portable import as permission to read it.
QByteArray protect(QByteArray bytes, bool seal) {
    if (bytes.isEmpty() || bytes.size() > 128 * 1024) return {};
    DATA_BLOB in{DWORD(bytes.size()), reinterpret_cast<BYTE *>(bytes.data())}, out{};
    char context[] = "WHAT Desktop file reference v1";
    DATA_BLOB entropy{sizeof(context), reinterpret_cast<BYTE *>(context)};
    const auto ok = seal
        ? CryptProtectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
        : CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok) return {};
    QByteArray result(reinterpret_cast<const char *>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return result;
}

QVariantMap textResult(QString text, const QString &mode, int page = 0, int count = 1) {
    if (text.size() > maxText) {
        // Keep supplementary characters intact at the UTF-16 preview boundary.
        text.truncate(text.at(maxText - 1).isHighSurrogate() ? maxText - 1 : maxText);
        text += "\n\n[… Preview limited to 256 Ki characters …]";
    }
    if (text.trimmed().isEmpty()) text = "(No readable text)";
    return {{"text",text},{"mode",mode},{"page",page},{"count",count}};
}

QVariantMap plain(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return error("Cannot open this file. Check its permissions.");
    // A UTF-32 file can need four bytes per character plus a BOM. Read
    // through one extra character so the size warning is accurate.
    const auto data = file.read((maxText + 1) * 4 + 4);
    if (file.error() != QFileDevice::NoError)
        return error("The document read was interrupted. Check the drive and reload.");
    auto encoding = QStringConverter::encodingForData(data).value_or(QStringConverter::Utf8);
    QStringDecoder decode(encoding);
    QString text = decode(data);
    if (text.contains(QChar::Null)) return error("This file contains binary data.");
    if (decode.hasError()) text = QString::fromLocal8Bit(data);
    return textResult(text, "Text");
}

QVariantMap pdf(const QString &path, int requested) {
    using namespace winrt::Windows::Data::Pdf;
    using namespace winrt::Windows::Storage;
    using namespace winrt::Windows::Storage::Streams;
    auto file = StorageFile::GetFileFromPathAsync(path.toStdWString()).get();
    auto document = PdfDocument::LoadFromFileAsync(file).get();
    const int count = int(document.PageCount());
    if (count < 1) return error("This PDF has no pages.");
    const int index = qBound(0, requested, count - 1);
    auto page = document.GetPage(index);
    auto close = qScopeGuard([&] { page.Close(); });
    const auto size = page.Size();
    if (!(size.Width > 0 && size.Height > 0)) return error("Invalid page size.");
    const double scale = std::min(1600.0 / size.Width, 2000.0 / size.Height);
    PdfPageRenderOptions options;
    options.DestinationWidth(qBound(1, int(size.Width * scale), 1600));
    options.DestinationHeight(qBound(1, int(size.Height * scale), 2000));
    InMemoryRandomAccessStream stream;
    page.RenderToStreamAsync(stream, options).get();
    if (!stream.Size() || stream.Size() > 16 * 1024 * 1024) return error("PDF page is too large.");
    DataReader reader(stream.GetInputStreamAt(0));
    const auto n = reader.LoadAsync(uint32_t(stream.Size())).get();
    QByteArray png(n, Qt::Uninitialized);
    reader.ReadBytes({reinterpret_cast<uint8_t *>(png.data()), n});
    return {{"page", index},{"count",count},{"mode","PDF"},
            {"image", "data:image/png;base64," + QString::fromLatin1(png.toBase64())}};
}

// OOXML content does not need a DTD. Reject it before reading element
// contents, including relationship lists and shared spreadsheet strings.
QXmlStreamReader::TokenType nextToken(QXmlStreamReader &xml) {
    const auto token = xml.readNext();
    if (token == QXmlStreamReader::DTD) throw winrt::hresult_error(E_INVALIDARG);
    return token;
}

// Windows Packaging API reads only the selected internal OOXML parts. No
// extraction to disk, external relationships, OLE activation or macro execution.
class Package {
    com_ptr<IOpcFactory> factory;
    com_ptr<IStream> stream;
    com_ptr<IOpcPackage> package;
    com_ptr<IOpcPartSet> parts;
public:
    explicit Package(const QString &path) {
        factory = winrt::create_instance<IOpcFactory>(__uuidof(OpcFactory));
        check_hresult(factory->CreateStreamOnFile(reinterpret_cast<LPCWSTR>(path.utf16()), OPC_STREAM_IO_READ,
                                                  nullptr, FILE_ATTRIBUTE_NORMAL, stream.put()));
        check_hresult(factory->ReadPackageFromStream(stream.get(), OPC_READ_DEFAULT, package.put()));
        check_hresult(package->GetPartSet(parts.put()));
    }
    QByteArray part(const QString &name, bool relationships = false, bool *present = nullptr) const {
        com_ptr<IOpcPartUri> uri;
        check_hresult(factory->CreatePartUri(reinterpret_cast<LPCWSTR>(name.utf16()),uri.put()));
        BOOL exists = FALSE;
        check_hresult(parts->PartExists(uri.get(), &exists));
        if (present) *present = exists != FALSE;
        if (!exists) return {};
        com_ptr<IOpcPart> part;
        check_hresult(parts->GetPart(uri.get(), part.put()));
        com_ptr<IStream> contents;
        if (relationships) {
            com_ptr<IOpcRelationshipSet> relations;
            check_hresult(part->GetRelationshipSet(relations.put()));
            check_hresult(relations->GetRelationshipsContentStream(contents.put()));
        } else {
            check_hresult(part->GetContentStream(contents.put()));
        }
        QByteArray result;
        char data[16384];
        while (true) {
            ULONG n = 0;
            check_hresult(contents->Read(data, sizeof(data), &n));
            if (!n) return result;
            if (result.size() + n > maxPart) throw winrt::hresult_error(E_OUTOFMEMORY);
            result.append(data,n);
        }
    }
    QStringList orderedParts(bool slides) const {
        const auto base = slides ? QStringLiteral("/ppt/") : QStringLiteral("/xl/");
        const auto filename = slides ? "presentation.xml" : "workbook.xml";
        QXmlStreamReader rels(part(base + filename, true));
        QHash<QString,QString> links;
        const auto folder = base + (slides ? "slides/" : "worksheets/");
        while (!rels.atEnd() && links.size() < maxPages) {
            if (nextToken(rels) != QXmlStreamReader::StartElement || rels.name() != u"Relationship") continue;
            const auto attr = rels.attributes();
            if (attr.value("TargetMode") == u"External") continue;
            auto target = attr.value("Target").toString();
            if (!target.startsWith('/')) target = base + target;
            if (target.startsWith(folder) && target.endsWith(".xml") && !target.contains(".."))
                links.insert(attr.value("Id").toString(), target);
        }
        if (rels.hasError()) throw winrt::hresult_error(E_INVALIDARG);
        QXmlStreamReader xml(part(base + filename));
        QStringList names;
        while (!xml.atEnd() && names.size() < maxPages) {
            if (nextToken(xml) != QXmlStreamReader::StartElement || xml.name() != (slides ? u"sldId" : u"sheet")) continue;
            for (const auto &attr : xml.attributes()) {
                if (attr.name() != u"id" || attr.namespaceUri().isEmpty()) continue;
                const auto name = links.value(attr.value().toString());
                if (!name.isEmpty()) names.append(name);
            }
        }
        if (xml.hasError()) throw winrt::hresult_error(E_INVALIDARG);
        return names;
    }
};

QString documentText(const QByteArray &part) {
    QXmlStreamReader xml(part);
    QString text;
    while (!xml.atEnd() && text.size() <= maxText) {
        const auto token = nextToken(xml);
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == u"t") text += xml.readElementText();
            else if (xml.name() == u"tabs" || xml.name() == u"tabLst") xml.skipCurrentElement();
            else if (xml.name() == u"tab") text += '\t';
            else if (xml.name() == u"br" || xml.name() == u"cr") text += '\n';
        } else if (token == QXmlStreamReader::EndElement && xml.name() == u"p") text += '\n';
    }
    if (xml.hasError()) throw winrt::hresult_error(E_INVALIDARG);
    return text;
}

// Shared and inline strings both contain plain text or rich text runs.
// Formatting whitespace and phonetic annotations are not cell values.
QString cellText(QXmlStreamReader &xml) {
    const auto end = xml.name().toString();
    QString text;
    while (!xml.atEnd()) {
        const auto token = nextToken(xml);
        if (token == QXmlStreamReader::EndElement && xml.name() == end) break;
        if (token != QXmlStreamReader::StartElement) continue;
        if (xml.name() == u"rPh") xml.skipCurrentElement();
        else if (xml.name() == u"t") text += xml.readElementText();
    }
    return text;
}

QString worksheet(const Package &package, const QString &name) {
    QStringList strings;
    bool hasTable = false;
    const auto shared = package.part("/xl/sharedStrings.xml", false, &hasTable);
    if (hasTable) {
        QXmlStreamReader table(shared);
        while (!table.atEnd()) {
            if (nextToken(table) == QXmlStreamReader::StartElement && table.name() == u"si") {
                if (strings.size() >= 100000) throw winrt::hresult_error(E_INVALIDARG);
                strings.append(cellText(table));
            }
        }
        if (table.hasError()) throw winrt::hresult_error(E_INVALIDARG);
    }
    QXmlStreamReader xml(package.part(name));
    QString text, type;
    int row = 0, column = 0;
    while (!xml.atEnd() && text.size() <= maxText) {
        const auto token = nextToken(xml);
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == u"row") {
                // Excel omits unused rows. Preserve ordinary gaps without
                // allocating a million empty lines for a distant last cell.
                const auto number = xml.attributes().value("r");
                const int next = number.isEmpty() ? row + 1 : number.toInt();
                if (next <= row || next > 1048576) throw winrt::hresult_error(E_INVALIDARG);
                const int gap = next - row - 1;
                if (gap > 32) text += QStringLiteral("[%1 blank rows]\n").arg(gap);
                else text += QString(gap, QLatin1Char('\n'));
                row = next;
                column = 0;
            } else if (xml.name() == u"c") {
                type = xml.attributes().value("t").toString();
                // A cell at C2 may immediately follow A2 in the XML. Leave
                // a blank field at B2 so it still lines up with its header.
                int target = 0;
                for (const QChar ch : xml.attributes().value("r")) {
                    const auto c = ch.toUpper().unicode();
                    if (c < 'A' || c > 'Z') break;
                    target = target * 26 + c - 'A' + 1;
                    if (target > 16384) throw winrt::hresult_error(E_INVALIDARG);
                }
                if (!target) target = column + 1;
                if (target <= column || target > 16384) throw winrt::hresult_error(E_INVALIDARG);
                text += QString(target - column - 1, QLatin1Char('\t'));
                column = target;
            } else if (xml.name() == u"v" || xml.name() == u"is") {
                auto raw = xml.name() == u"is" ? cellText(xml) : xml.readElementText();
                if (type == "s") {
                    bool ok = false;
                    const int index = raw.toInt(&ok);
                    if (!ok || index < 0 || index >= strings.size()) throw winrt::hresult_error(E_INVALIDARG);
                    raw = strings.at(index);
                }
                // Only the worksheet reader inserts column and row separators.
                // An embedded line break or tab belongs to this same cell.
                static const QRegularExpression breaks(QStringLiteral("[\\t\\r\\n\\x{2028}\\x{2029}]"));
                text += raw.replace(breaks, " ");
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (xml.name() == u"c") text += '\t';
            if (xml.name() == u"row") text += '\n';
        }
    }
    if (xml.hasError()) throw winrt::hresult_error(E_INVALIDARG);
    return text;
}

QVariantMap office(const QString &path, const QString &ext, int requested) {
    Package package(path);
    const auto media = [&](const QString &name) { return package.part(name); };
    if (ext == "docx") {
        const auto xml = package.part("/word/document.xml");
        auto result = textResult(documentText(xml), "Word · text");
        try {
            OfficePreview::word(result,xml,package.part("/word/document.xml",true),media,requested);
        } catch (const winrt::hresult_error &) {
            // A bad picture must not hide readable document text.
        }
        return result;
    }
    const bool slides = ext == "pptx";
    const auto names = package.orderedParts(slides);
    if (names.isEmpty()) return error(slides ? "No readable slides." : "No readable worksheets.");
    const auto page = qBound(0, requested, int(names.size()) - 1);
    if (!slides) return textResult(worksheet(package, names[page]), "Worksheet", page, int(names.size()));
    const auto xml = package.part(names[page]);
    auto result = textResult(documentText(xml), "Slide · text", page, int(names.size()));
    try {
        OfficePreview::slide(result,package.part("/ppt/presentation.xml"),xml,package.part(names[page],true),media);
    } catch (const winrt::hresult_error &) {
        // An unsupported part falls back to the text for this slide.
    }
    return result;
}

QVariantMap legacy(const QString &path) {
    com_ptr<IFilter> filter;
    if (FAILED(LoadIFilter(reinterpret_cast<PCWSTR>(path.utf16()),nullptr,filter.put_void())))
        return error("No Windows text filter is available for this file. Save as DOCX, PPTX or PDF.");
    ULONG flags = 0;
    check_hresult(filter->Init(IFILTER_INIT_CANON_PARAGRAPHS | IFILTER_INIT_CANON_HYPHENS |
                                IFILTER_INIT_CANON_SPACES | IFILTER_INIT_INDEXING_ONLY, 0, nullptr, &flags));
    QString text;
    STAT_CHUNK chunk{};
    for (int i = 0; i < 8192 && text.size() <= maxText && SUCCEEDED(filter->GetChunk(&chunk)); ++i) {
        if (!(chunk.flags & CHUNK_TEXT)) continue;
        if (chunk.breakType != CHUNK_NO_BREAK) text += '\n';
        while (text.size() <= maxText) {
            WCHAR buffer[4096];
            ULONG length = 4096;
            const auto status = filter->GetText(&length, buffer);
            if (FAILED(status) || !length || length > 4096) break;
            text += QString::fromWCharArray(buffer, length);
            if (status != S_OK) break;
        }
    }
    return textResult(text, "Office · text");
}
}

QVariantMap DesktopDocuments::worksheetGrid(const QString &text, const QFont &font) {
    const QFontMetricsF metrics(font);
    // The views only live for this pass over the immutable preview. Hashing
    // avoids repeated shaping without keeping copies of thousands of cells.
    QSet<QStringView> measured;
    qreal widest = 0, noteWidth = 0;
    qsizetype columns = 1;
    for (const auto row : QStringView(text).tokenize(u'\n')) {
        if (row.isEmpty()) continue;
        // A truncation notice or a compressed gap spans the sheet. It must
        // not widen every column or push the last column out of reach.
        if (!row.contains(u'\t')) {
            noteWidth = qMax(noteWidth, metrics.horizontalAdvance(row.toString()));
            continue;
        }
        qsizetype count = 0;
        for (const auto cell : row.tokenize(u'\t')) {
            ++count;
            if (cell.isEmpty() || measured.contains(cell)) continue;
            measured.insert(cell);
            widest = qMax(widest, metrics.horizontalAdvance(cell.toString()));
        }
        columns = qMax(columns, count - (row.endsWith(u'\t') ? 1 : 0));
    }
    const qreal gap = 2 * metrics.height();
    const qreal step = std::ceil(widest + gap);
    return {{"step", step}, {"width", qMax(step * columns, std::ceil(noteWidth + gap))}};
}

QString DesktopDocuments::filters() {
    return "Documents (*." + formats.join(" *.") + ")";
}

bool DesktopDocuments::supports(const QUrl &url) {
    if (!url.isValid() || !url.isLocalFile() || !url.authority().isEmpty() || url.hasQuery() || url.hasFragment())
        return false;
    const auto path = QDir::fromNativeSeparators(url.toLocalFile());
    // Validate without touching a possibly disconnected mapped drive on the GUI thread.
    static const QRegularExpression invalid(R"([<>:"|?*\x00-\x1f])");
    static const QRegularExpression device(
        R"(/(?:CON|PRN|AUX|NUL|COM[0-9\x{b9}\x{b2}\x{b3}]|LPT[0-9\x{b9}\x{b2}\x{b3}]|CONIN\$|CONOUT\$) *(?:\.|/|$))",
        QRegularExpression::CaseInsensitiveOption);
    if (path.size() < 4 || path.size() > 32767 || path[0].toUpper() < u'A' || path[0].toUpper() > u'Z' ||
        path.mid(1,2) != ":/" || invalid.match(path, 2).hasMatch() || device.match(path).hasMatch())
        return false;
    return formats.contains(QFileInfo(path).suffix().toLower());
}

QVariantMap DesktopDocuments::link(const QUrl &url) {
    if (!supports(url)) return {};
    const auto path = QDir::cleanPath(url.toLocalFile());
    const auto ref = protect(path.toUtf8(), true).toBase64();
    if (ref.isEmpty()) return {};
    // The board treats a linked title as literal, including template delimiters.
    return {{"reference",QString::fromLatin1(ref)},{"name",QFileInfo(path).fileName()}};
}

namespace {
QVariantMap picture(const QString &path, const QString &extension) {
    constexpr int maxPayload = 16 * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return error("Cannot open this image.");
    const bool gif = extension == "gif";
    if (file.size() > (gif ? maxPayload : 64 * 1024 * 1024))
        return error(gif ? "GIF previews support up to 16 MiB." : "Image previews support up to 64 MiB.");

    // Inspect the exact bytes we will play. Do not expose a local file URL
    // or allow a renamed file to select an unrelated image decoder.
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (gif) {
        bytes = file.read(maxPayload + 1);
        if (bytes.size() > maxPayload) return error("GIF previews support up to 16 MiB.");
        buffer.open(QIODevice::ReadOnly);
    }
    QImageReader reader(gif ? static_cast<QIODevice *>(&buffer) : &file,
                        extension == "jpg" ? QByteArray("jpeg") : extension.toLatin1());
    reader.setAutoDetectImageFormat(false);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    const auto pixels = qint64(size.width()) * size.height();
    if (size.isEmpty() || pixels > 48000000 || size.width() > 32768 || size.height() > 32768)
        return error("Invalid image or dimensions above the 48 megapixel preview limit.");
    if (gif) {
        // AnimatedImage needs a frame cache to loop a sequential data URL.
        const int frames = reader.imageCount();
        if (frames < 1 || frames > 2000 || pixels * frames > 32 * 1024 * 1024)
            return error("This GIF is too large to play in a widget.");
        if (reader.read().isNull()) return error("Cannot decode this GIF.");
    } else {
        if (size.width() > 2048 || size.height() > 2048)
            reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio));
        auto image = reader.read();
        if (image.isNull()) return error("Cannot decode this image.");
        image = image.convertToFormat(QImage::Format_ARGB32);
        buffer.open(QIODevice::WriteOnly);
        if (!image.save(&buffer, "PNG") || bytes.size() > maxPayload)
            return error("Image too large to preview.");
    }
    const auto prefix = gif ? "data:image/gif;base64," : "data:image/png;base64,";
    return {{"page", 0}, {"count", 1}, {"mode", gif ? "GIF" : "Image"}, {"animated", gif},
            {"image", QString::fromLatin1(prefix) + QString::fromLatin1(bytes.toBase64())}};
}

QVariantMap readFile(const QString &reference, int page) {
    if (reference.isEmpty() || reference.size() > 180000) return error("Choose a document to preview.");
    const auto raw = QByteArray::fromBase64(reference.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const auto path = QDir::toNativeSeparators(QString::fromUtf8(protect(raw, false)));
    if (path.isEmpty() || !DesktopDocuments::supports(QUrl::fromLocalFile(path))) return error("Relink this document on this PC.");
    const QFileInfo info(path);
    if (!info.isFile()) {
        // Keep the extra root lookup in the cancellable reader process. A
        // disconnected mapping can report the same error as a missing file.
        const auto root = path.left(3);
        if (GetFileAttributesW(reinterpret_cast<LPCWSTR>(root.utf16())) == INVALID_FILE_ATTRIBUTES)
            return error(QStringLiteral("Drive %1 is unavailable. Reconnect it or check access, then reload.")
                             .arg(root.left(2).toUpper()));
        return error("File missing or moved. Restore it and reload, or choose another document.");
    }
    const auto ext = info.suffix().toLower();
    if (pictures.contains(ext)) return picture(path, ext);
    if (!QStringList{"pdf","docx","pptx","xlsx","doc","ppt","xls"}.contains(ext)) return plain(path);
    if (info.size() > 128 * 1024 * 1024) return error("Preview supports documents up to 128 MiB.");
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        auto release = qScopeGuard([] { winrt::uninit_apartment(); });
        if (ext == "pdf") return pdf(path, page);
        if (ext.endsWith('x')) return office(path, ext, page);
        return legacy(path);
    } catch (...) {
        return error("Cannot read this document. Check its format, size, permissions or password protection.");
    }
}

// Network files, installed IFilters and Windows PDF rendering can block
// inside a system call. Keep those calls out of both the UI and its process.
// Only the anonymous mapping is inherited. No path, reference or extracted
// content is written to disk or passed on the command line.
constexpr auto helperSwitch = "--what-document-reader";
constexpr DWORD mappingSize = 26 * 1024 * 1024; // 16 MiB PNG as base64 plus text and JSON
constexpr ULONGLONG timeoutMs = 20000;

bool writeMessage(void *memory, const QJsonObject &object) {
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (bytes.size() > qsizetype(mappingSize - sizeof(DWORD))) return false;
    auto *header = static_cast<DWORD *>(memory);
    memcpy(header + 1, bytes.constData(), size_t(bytes.size()));
    *header = DWORD(bytes.size());
    return true;
}

QJsonObject readMessage(const void *memory, DWORD limit) {
    const auto *header = static_cast<const DWORD *>(memory);
    const DWORD size = *header;
    if (!size || size > limit || size > mappingSize - sizeof(DWORD)) return {};
    return QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char *>(header + 1), size)).object();
}
}

int DesktopDocuments::runHelper(int argc, char **argv) {
    if (argc < 2 || std::strcmp(argv[1], helperSwitch)) return -1;
    if (argc != 3) return 2;
    bool ok = false;
    const auto handle = QByteArray(argv[2]).toULongLong(&ok);
    if (!ok || !handle) return 2;
    const HANDLE mapping = reinterpret_cast<HANDLE>(quintptr(handle));
    auto *memory = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, mappingSize);
    if (!memory) return 2;
    auto cleanup = qScopeGuard([&] { UnmapViewOfFile(memory); CloseHandle(mapping); });
    const auto request = readMessage(memory, 200000);
    if (!request.value("reference").isString() || !request.value("page").isDouble()) return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    QGuiApplication app(argc, argv);
    // Qt's Windows GUI thread may already own a single-threaded apartment.
    QVariantMap result;
    std::thread reader([&] {
        result = readFile(request.value("reference").toString(), request.value("page").toInt());
    });
    reader.join();
    return writeMessage(memory, QJsonObject::fromVariantMap(result)) ? 0 : 3;
}

QVariantMap DesktopDocuments::read(const QString &reference, int page, const std::function<bool()> &cancelled) {
    if (reference.isEmpty() || reference.size() > 180000) return error("Choose a document to preview.");
    const auto failed = [] { return error("Cannot start or finish the document preview. Try reloading it."); };
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &security, PAGE_READWRITE, 0, mappingSize, nullptr);
    if (!mapping) return failed();
    auto closeMapping = qScopeGuard([&] { CloseHandle(mapping); });
    auto *memory = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, mappingSize);
    if (!memory) return failed();
    auto unmap = qScopeGuard([&] { UnmapViewOfFile(memory); });
    if (!writeMessage(memory, {{"reference",reference},{"page",page}})) return failed();

    // A job also terminates the helper if the application exits unexpectedly.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) return failed();
    auto closeJob = qScopeGuard([&] { CloseHandle(job); });
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) return failed();
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    if (!size) return failed();
    QByteArray storage(qsizetype(size), Qt::Uninitialized);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size)) return failed();
    auto release = qScopeGuard([&] { DeleteProcThreadAttributeList(startup.lpAttributeList); });
    if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   &mapping, sizeof(mapping), nullptr, nullptr)) return failed();
    wchar_t executable[32768]{};
    const auto length = GetModuleFileNameW(nullptr, executable, DWORD(std::size(executable)));
    if (!length || length >= std::size(executable)) return failed();
    auto command = QStringLiteral("\"%1\" %2 %3").arg(QString::fromWCharArray(executable),
        QString::fromLatin1(helperSwitch), QString::number(quintptr(mapping))).toStdWString();
    PROCESS_INFORMATION process{};
    if (cancelled()) return {};
    if (!CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                        nullptr, nullptr, &startup.StartupInfo, &process)) return failed();
    auto closeChild = qScopeGuard([&] { CloseHandle(process.hThread); CloseHandle(process.hProcess); });
    if (!AssignProcessToJobObject(job, process.hProcess) || ResumeThread(process.hThread) == DWORD(-1)) {
        TerminateProcess(process.hProcess, 1);
        return failed();
    }
    const auto start = GetTickCount64();
    while (true) {
        const auto status = WaitForSingleObject(process.hProcess, 40);
        if (status == WAIT_OBJECT_0) break;
        if (status != WAIT_TIMEOUT) return failed();
        if (cancelled()) return {};
        if (GetTickCount64() - start >= timeoutMs)
            return error("Document preview timed out. Check the file and drive, then reload.");
    }
    DWORD code = 1;
    if (!GetExitCodeProcess(process.hProcess, &code) || code) return failed();
    const auto result = readMessage(memory, mappingSize);
    return !result.contains("mode") && !result.contains("error") ? failed() : result.toVariantMap();
}
