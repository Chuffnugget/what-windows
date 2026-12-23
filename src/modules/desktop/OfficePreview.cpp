#include "OfficePreview.h"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QXmlStreamReader>

namespace {
using OfficePreview::Part;

QString attr(const QXmlStreamReader &xml, QLatin1StringView name) {
    for (const auto &a : xml.attributes())
        if (a.name() == name) return a.value().toString();
    return {};
}
using namespace Qt::StringLiterals;

QColor rgb(const QString &value) {
    if (value.size() != 6) return {};
    bool ok = false;
    const auto v = value.toUInt(&ok, 16);
    return ok ? QColor::fromRgb(v) : QColor{};
}

class Media {
    QHash<QString, QString> names;
    const Part &read;
    int remaining = 24 * 1024 * 1024;
    int images = 0;
    qint64 pixels = 0;
public:
    Media(const QByteArray &relationships, bool slides, const Part &reader) : read(reader) {
        QXmlStreamReader xml(relationships);
        const auto root = slides ? QStringLiteral("/ppt/") : QStringLiteral("/word/");
        static const QRegularExpression path(
            QStringLiteral(R"(^media/[a-zA-Z0-9 _-]{1,160}\.(?:jpe?g|png)$)"),
            QRegularExpression::CaseInsensitiveOption);
        while (!xml.atEnd() && names.size() < 256) {
            const auto token = xml.readNext();
            if (token == QXmlStreamReader::DTD) return;
            if (token != QXmlStreamReader::StartElement || xml.name() != u"Relationship") continue;
            const auto a = xml.attributes();
            if (a.value("TargetMode") == u"External" || !a.value("Type").endsWith(u"/image")) continue;
            auto target = a.value("Target").toString();
            if (target.startsWith(root)) target.remove(0,root.size());
            else if (slides && target.startsWith("../")) target.remove(0,3);
            if (path.match(target).hasMatch()) names.insert(a.value("Id").toString(), root + target);
        }
    }
    QImage image(const QString &key) {
        if (!names.contains(key) || remaining <= 0 || ++images > 48 || pixels >= 12000000) return {};
        auto bytes = read(names.value(key));
        remaining -= int(bytes.size());
        if (remaining < 0 || bytes.isEmpty()) return {};
        const QByteArray format = bytes.startsWith("\x89PNG\r\n\x1a\n") ? "png"
                                : bytes.startsWith("\xff\xd8\xff") ? "jpeg" : "";
        if (format.isEmpty()) return {};
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader decoder(&buffer,format);
        decoder.setAutoDetectImageFormat(false);
        const QSize size = decoder.size();
        if (size.isEmpty() || qint64(size.width()) * size.height() > 20000000) return {};
        const auto fitted = size.boundedTo(QSize(1600,1600));
        auto scaled = size.scaled(fitted, Qt::KeepAspectRatio);
        if (scaled.isEmpty()) return {};
        if (scaled != size) decoder.setScaledSize(scaled);
        pixels += qint64(scaled.width()) * scaled.height();
        if (pixels > 12000000) return {};
        return decoder.read();
    }
};

bool finish(QVariantMap &result, const QImage &page, const QString &mode) {
    QByteArray image;
    QBuffer buffer(&image);
    if (!buffer.open(QIODevice::WriteOnly) || !page.save(&buffer, "PNG")) return false;
    result["image"] = "data:image/png;base64," + QString::fromLatin1(image.toBase64());
    result["mode"] = mode;
    return true;
}

// Geometry is in English Metric Units. Ignore master effects, transitions,
// hyperlinks and executable parts. Text is always drawn as literal text.
QSizeF slideSize(const QByteArray &presentation) {
    QXmlStreamReader xml(presentation);
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::DTD) break;
        if (token != QXmlStreamReader::StartElement || xml.name() != u"sldSz") continue;
        const auto a = xml.attributes();
        const auto width = a.value("cx").toLongLong(), height = a.value("cy").toLongLong();
        if (width > 0 && height > 0 && width <= 52000000 && height <= 52000000 &&
                width <= height * 5 && height <= width * 5) return {double(width),double(height)};
        break;
    }
    return {12192000, 6858000};
}

struct SlideShape {
    QRectF box;
    QString text, image, placeholder;
    QColor fill, ink;
    double points = 18;
    bool bold = false, ellipse = false, centre = false;
    bool parse(QXmlStreamReader &xml, const QSizeF &size) {
        bool inText = false, inLine = false, solid = false;
        int depth = 1;
        while (!xml.atEnd() && depth > 0) {
            const auto token = xml.readNext();
            const auto name = xml.name();
            if (token == QXmlStreamReader::StartElement) {
                if (++depth > 80) return false;
                const auto a = xml.attributes();
                if (name == u"off") box.moveTo(a.value("x").toLongLong(), a.value("y").toLongLong());
                else if (name == u"ext" && a.hasAttribute("cx"))
                    box.setSize(QSizeF(a.value("cx").toLongLong(),a.value("cy").toLongLong()));
                else if (name == u"ph") placeholder = a.value("type").toString();
                else if (name == u"blip") image = attr(xml,"embed"_L1);
                else if (name == u"prstGeom") ellipse = a.value("prst") == u"ellipse";
                else if (name == u"txBody") inText = true;
                else if (name == u"ln") inLine = true;
                else if (name == u"solidFill") solid = true;
                else if (name == u"srgbClr" && solid && !inLine)
                    (inText ? ink : fill) = rgb(a.value("val").toString());
                else if (name == u"pPr") centre |= a.value("algn") == u"ctr";
                else if (name == u"rPr" || name == u"defRPr") {
                    const auto fs = a.value("sz").toInt();
                    if (fs > 0) points = qBound(4.,fs / 100.,120.);
                    bold |= a.value("b") == u"1" || a.value("b") == u"true";
                } else if (name == u"t") {
                    text += xml.readElementText();
                    --depth;
                } else if (name == u"br") text += '\n';
            } else if (token == QXmlStreamReader::EndElement) {
                if (name == u"txBody") inText = false;
                if (name == u"ln") inLine = false;
                if (name == u"solidFill") solid = false;
                if (name == u"p" && inText) text += '\n';
                --depth;
            }
            if (text.size() > 24000) return false;
        }
        text = text.trimmed();
        if (box.isEmpty() && !text.isEmpty()) {
            const bool title = placeholder == "title" || placeholder == "ctrTitle";
            if (title) { points = 32; bold = true; }
            box = QRectF(size.width() * 0.06, size.height() * (title ? 0.04 : 0.25),
                         size.width() * 0.88, size.height() * (title ? 0.2 : 0.69));
        }
        return !xml.hasError() && !box.isEmpty() && box.width() <= size.width() * 4 &&
               box.height() <= size.height() * 4 && box.intersects(QRectF(QPointF(),size));
    }
    bool draw(QPainter &painter, double scale, Media &media) const {
        const QRectF rect(box.x()*scale,box.y()*scale,box.width()*scale,box.height()*scale);
        bool drawn = false;
        if (fill.isValid()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            if (ellipse) painter.drawEllipse(rect);
            else painter.drawRect(rect);
            drawn = true;
        }
        if (!image.isEmpty()) {
            const auto data = media.image(image);
            if (!data.isNull()) {
                painter.drawImage(rect,data);
                drawn = true;
            }
        }
        if (!text.isEmpty()) {
            QFont font(QStringLiteral("Segoe UI"));
            font.setBold(bold);
            font.setPixelSize(qBound(6,qRound(points*12700.0*scale),240));
            painter.setFont(font);
            painter.setPen(ink.isValid() ? ink : fill.isValid() && fill.lightness() < 125
                ? QColor(Qt::white) : QColor("#1a2433"));
            const auto flags = (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignTop;
            painter.drawText(rect.adjusted(4,3,-4,-3), int(flags) | Qt::TextWordWrap, text);
            drawn = true;
        }
        return drawn;
    }
};
}

void OfficePreview::slide(QVariantMap &result, const QByteArray &presentation, const QByteArray &content,
                          const QByteArray &relationships, const Part &part) {
    const auto size = slideSize(presentation);
    const double scale = qMin(1440.0/size.width(),1080.0/size.height());
    QImage canvas((size * scale).toSize(), QImage::Format_RGB32);
    canvas.fill(Qt::white);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    Media media(relationships,true,part);
    int count = 0, characters = 0;
    bool drawn = false;
    QXmlStreamReader xml(content);
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::DTD) return;
        if (token != QXmlStreamReader::StartElement) continue;
        if (xml.name() != u"sp" && xml.name() != u"pic") continue;
        if (++count > 350) return;
        SlideShape shape;
        if (!shape.parse(xml,size)) continue;
        characters += int(shape.text.size());
        if (characters > 65536) return;
        drawn |= shape.draw(painter,scale,media);
    }
    painter.end();
    if (drawn && !xml.hasError()) finish(result,canvas,"Slide");
}

void OfficePreview::word(QVariantMap &result, const QByteArray &content, const QByteArray &relationships,
                         const Part &part, int requested) {
    // Build paragraphs explicitly. No HTML, field evaluation, links or embedded objects.
    if (content.size() > 4*1024*1024 || result.value("text").toString().size() > 128*1024) return;
    constexpr int pageWidth = 816, pageHeight = 1056;
    QTextDocument document;
    document.setUndoRedoEnabled(false);
    document.setLayoutEnabled(false);
    document.setPageSize(QSizeF(pageWidth,pageHeight));
    document.setDocumentMargin(66);
    QFont font(QStringLiteral("Segoe UI"));
    font.setPixelSize(16);
    document.setDefaultFont(font);
    QTextCursor cursor(&document);
    QTextCharFormat base, run;
    base.setForeground(QColor("#202124"));
    base.setFont(font);
    Media media(relationships,false,part);
    QXmlStreamReader xml(content);
    int blocks = 0, runs = 0, images = 0;
    bool inParagraph = false, table = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::DTD) return;
        const auto name = xml.name();
        if (token == QXmlStreamReader::EndElement) {
            if (name == u"p") inParagraph = false;
            if (name == u"tbl") table = false;
            if (name == u"tc") cursor.insertText("\t");
            continue;
        }
        if (token != QXmlStreamReader::StartElement) continue;
        if (name == u"tbl") table = true;
        if (name == u"p") {
            if (++blocks > 5000) return;
            inParagraph = true;
            base.setFont(font);
            base.setForeground(QColor("#202124"));
            run = base;
            QTextBlockFormat format;
            format.setBottomMargin(table ? 1 : 8);
            if (blocks == 1) cursor.setBlockFormat(format);
            else cursor.insertBlock(format,base);
            continue;
        }
        if (!inParagraph) continue;
        if (name == u"r") {
            if (++runs > 18000) return;
            run = base;
        } else if (name == u"pStyle") {
            const QString style = attr(xml,"val"_L1).toLower();
            if (style.startsWith("heading") || style == "title" || style == "subtitle") {
                base.setFontWeight(QFont::DemiBold);
                base.setFontPointSize(style == "title" ? 22 : style.endsWith('1') ? 18 : 14);
                base.setForeground(QColor("#16395a"));
                run = base;
            }
        } else if (name == u"jc") {
            auto block = cursor.blockFormat();
            const auto align = attr(xml,"val"_L1);
            block.setAlignment(align == "center" ? Qt::AlignHCenter :
                               align == "right" || align == "end" ? Qt::AlignRight :
                               align == "both" ? Qt::AlignJustify : Qt::AlignLeft);
            cursor.setBlockFormat(block);
        } else if (name == u"b" || name == u"i" || name == u"u") {
            const auto value = attr(xml,"val"_L1);
            const bool enabled = value != "0" && value != "false" && value != "none" && value != "off";
            if (name == u"b") run.setFontWeight(enabled ? QFont::Bold : QFont::Normal);
            else if (name == u"i") run.setFontItalic(enabled);
            else run.setFontUnderline(enabled);
        } else if (name == u"sz") {
            const int halfPoints = attr(xml,"val"_L1).toInt();
            if (halfPoints > 0) run.setFontPointSize(qBound(6.0,halfPoints/2.0,72.0));
        } else if (name == u"color") {
            const auto ink = rgb(attr(xml,"val"_L1));
            if (ink.isValid()) run.setForeground(ink);
        } else if (name == u"t") {
            cursor.insertText(xml.readElementText(),run);
        } else if (name == u"tabs") {
            xml.skipCurrentElement(); // Paragraph tab stops are formatting.
        } else if (name == u"tab") {
            cursor.insertText("\t",run);
        } else if (name == u"br" || name == u"cr") {
            if (attr(xml,"type"_L1) == "page") {
                QTextBlockFormat next;
                next.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
                cursor.insertBlock(next,run);
            } else cursor.insertText(QString(QChar::LineSeparator),run);
        } else if (name == u"blip") {
            const QImage data = media.image(attr(xml,"embed"_L1));
            if (data.isNull()) continue;
            const auto path = QString("inline:%1").arg(++images);
            document.addResource(QTextDocument::ImageResource,QUrl(path),data);
            QTextImageFormat format;
            format.setName(path);
            const auto size = data.size().scaled(data.size().boundedTo({680,850}),Qt::KeepAspectRatio);
            format.setWidth(size.width());
            format.setHeight(size.height());
            cursor.insertImage(format);
        }
    }
    if (xml.hasError() || !blocks || document.isEmpty()) return;
    document.setLayoutEnabled(true);
    const int pages = document.pageCount();
    if (pages < 1 || pages > 1024) return;
    const int page = qBound(0,requested,pages-1);
    QImage canvas(pageWidth*2,pageHeight*2,QImage::Format_RGB32);
    canvas.fill(Qt::white);
    QPainter painter(&canvas);
    painter.scale(2,2);
    painter.translate(0,-page*pageHeight);
    document.drawContents(&painter,QRectF(0,page*pageHeight,pageWidth,pageHeight));
    painter.end();
    if (finish(result,canvas,"Word")) {
        result["page"] = page;
        result["count"] = pages;
    }
}
