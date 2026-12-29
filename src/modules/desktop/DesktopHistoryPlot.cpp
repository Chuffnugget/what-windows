#include "DesktopHistoryPlot.h"

#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>

namespace {
QThreadPool *chartWorkers() {
    // In Qt 6.11 a QQmlEngine shares one idle-priority Canvas thread.
    // A busy PC can leave the new chart blank for seconds. Keep a small
    // independent queue so chart work can't starve document or file I/O.
    static QThreadPool pool;
    static const auto configured = [] { pool.setMaxThreadCount(2); return true; }();
    Q_UNUSED(configured);
    return &pool;
}

struct Segment {
    QList<double> coordinates;
    QList<QColor> colours;
    QColor ink;
    double baseline = 0, width = 1;
    bool secondary = false, bar = false, fill = false, fade = false, stroke = false;
    bool points = false, smooth = false, stepped = false, dashed = false, dots = false;

    void draw(QPainter &p, qreal height) const {
        const auto point = [&](qsizetype i) { return QPointF(coordinates[i*2], coordinates[i*2+1]); };
        const auto colour = [&](qsizetype i) { return colours.isEmpty() ? ink : colours[i]; };
        p.setOpacity(secondary ? .55 : 1);
        if (bar) {
            for (qsizetype i = 0; i < coordinates.size(); i += 3) {
                const auto y = coordinates[i+1];
                p.fillRect(QRectF(coordinates[i], std::min(y, baseline), coordinates[i+2],
                                  std::max(1., std::abs(baseline - y))), colour(i/3));
            }
            return;
        }

        const auto count = coordinates.size()/2;
        const auto path = [&](qsizetype first, qsizetype last) {
            QPainterPath line;
            line.setFillRule(Qt::WindingFill);
            line.moveTo(point(first));
            for (auto i = first+1; i <= last; ++i) {
                const auto a = point(i-1), b = point(i);
                if (stepped) line.lineTo(b.x(), a.y());
                else if (smooth) {
                    const auto mid = (a.x()+b.x())/2;
                    line.cubicTo(mid, a.y(), mid, b.y(), b.x(), b.y());
                    continue;
                }
                line.lineTo(b);
            }
            return line;
        };
        if (count > 1 && fill && !secondary) {
            auto area = path(0, count-1);
            area.lineTo(point(count-1).x(), baseline);
            area.lineTo(point(0).x(), baseline);
            area.closeSubpath();
            p.setOpacity(fade ? .35 : .12);
            if (fade) {
                QLinearGradient gradient(0, 0, 0, height);
                gradient.setColorAt(0, ink);
                gradient.setColorAt(1, Qt::transparent);
                p.fillPath(area, gradient);
            } else {
                p.fillPath(area, ink);
            }
            p.setOpacity(1);
        }
        if (count > 1 && stroke) {
            QPen pen(ink, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            if (dashed || secondary)
                pen.setDashPattern(dots ? QList<qreal>{1, 3} : QList<qreal>{5, 4});
            // Splitting opaque paths with round ends bounds the raster cost
            // of dense zig-zags. Keep dash phase and opacity continuous.
            const qsizetype batch = !colours.isEmpty() ? 1 : dashed || secondary ? count : 12;
            for (qsizetype i = 0; i < count-1; i += batch) {
                pen.setColor(colour(i+1));
                p.strokePath(path(i, std::min(i+batch, count-1)), pen);
            }
        }
        if (count == 1 || points) {
            p.setPen(Qt::NoPen);
            const auto radius = std::max(2., width);
            for (qsizetype i = 0; i < count; ++i) {
                p.setBrush(colour(i));
                p.drawEllipse(point(i), radius, radius);
            }
        }
    }
};
} // namespace

struct DesktopHistoryPlot::Frame {
    QSizeF size;
    qreal density = 1;
    QColor grid;
    QList<Segment> segments;

    void draw(QPromise<QImage> &promise) const {
        if (promise.isCanceled()) return;
        // A very large imported tile or a high-DPI screen must not
        // allocate an unbounded image. Scale the complete logical plot.
        const auto scale = std::min({density, 4096./size.width(), 4096./size.height(),
                                     std::sqrt(2097152. / (size.width()*size.height()))});
        QImage target(qCeil(size.width()*scale), qCeil(size.height()*scale), QImage::Format_ARGB32_Premultiplied);
        if (target.isNull()) return;
        target.fill(Qt::transparent);
        QPainter p(&target);
        p.scale(target.width()/size.width(), target.height()/size.height());
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(grid);
        for (const double y : {.25,.5,.75})
            p.drawLine(QLineF(0, y*size.height(), size.width(), y*size.height()));
        for (const auto &segment : segments) {
            if (promise.isCanceled()) return;
            segment.draw(p, size.height());
        }
        p.end();
        promise.addResult(std::move(target));
    }
};

DesktopHistoryPlot::DesktopHistoryPlot(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(this, &DesktopHistoryPlot::gridColorChanged, this, &DesktopHistoryPlot::requestPaint);
}

DesktopHistoryPlot::~DesktopHistoryPlot() {
    if (worker_) worker_->cancel();
}

void DesktopHistoryPlot::addSegment(const QJSValue &style, bool secondary, double baseline, const QColor &ink,
                                    const QList<double> &coordinates, const QStringList &colours) {
    if (!collecting_ || coordinates.isEmpty() || !ink.isValid() || !std::isfinite(baseline)) return;
    const auto flag = [&](const char *key) { return style.property(QLatin1String(key)).toBool(); };
    Segment row;
    row.bar = flag("bar");
    const auto stride = row.bar ? 3 : 2;
    if (coordinates.size()%stride || (!colours.isEmpty() && colours.size() != coordinates.size()/stride))
        return;
    row.coordinates = coordinates;
    for (auto &value : row.coordinates) {
        if (!std::isfinite(value)) return;
        value = std::clamp(value, -32767., 32767.);
    }
    for (const auto &colour : colours) row.colours.append(QColor::fromString(colour));
    row.ink = ink;
    row.secondary = secondary;
    row.baseline = baseline;
    row.width = style.property("width").toNumber();
    if (!std::isfinite(row.width) || row.width <= 0 || row.width > 14) return;
    row.fill = flag("fill");
    row.fade = style.property("fill").toString() == "fade";
    row.stroke = flag("stroke");
    row.points = flag("points");
    row.smooth = flag("smooth");
    row.stepped = flag("stepped");
    row.dashed = flag("dashed");
    row.dots = flag("dots");
    collecting_->segments.append(std::move(row));
}

void DesktopHistoryPlot::requestPaint() {
    pending_ = true;
    if (!worker_ && isVisible() && window()) polish();
}

void DesktopHistoryPlot::discard() {
    // Remove the current texture on the next scene sync. A late completion
    // from the retired job can no longer publish its image.
    pending_ = false;
    if (worker_) {
        worker_->cancel();
        worker_ = nullptr;
    }
    if (!image_.isNull()) {
        image_ = {};
        update();
    }
}

void DesktopHistoryPlot::geometryChange(const QRectF &now, const QRectF &before) {
    QQuickItem::geometryChange(now, before);
    if (now.size() != before.size()) requestPaint();
}

void DesktopHistoryPlot::itemChange(ItemChange change, const ItemChangeData &data) {
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged || change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        if (!isVisible() || !window()) discard();
        else requestPaint();
    }
}

void DesktopHistoryPlot::updatePolish() {
    if (!pending_ || worker_ || !isVisible() || !window()) return;
    pending_ = false;
    if (width() < 1 || height() < 1 || !std::isfinite(width()) || !std::isfinite(height())) {
        discard();
        return;
    }
    Frame frame{size(), window()->effectiveDevicePixelRatio(), gridColor_, {}};
    collecting_ = &frame;
    emit paint(boundingRect().toAlignedRect());
    collecting_ = nullptr;
    if (frame.segments.isEmpty()) {
        discard();
        emit painted();
        return;
    }
    auto *job = new QFutureWatcher<QImage>(this);
    worker_ = job;
    connect(job, &QFutureWatcher<QImage>::finished, this, [this, job] {
        job->deleteLater();
        if (worker_ != job) return;
        worker_ = nullptr;
        if (!job->isCanceled() && job->future().resultCount()) {
            image_ = job->result();
            upload_ = true;
            update();
            emit painted();
        }
        // Coalesce live updates while drawing. At most one active job and
        // one pending snapshot per visible plot, even during a resize.
        if (pending_) requestPaint();
    });
    job->setFuture(QtConcurrent::run(chartWorkers(), [frame=std::move(frame)](QPromise<QImage> &promise) {
        frame.draw(promise);
    }));
}

QSGNode *DesktopHistoryPlot::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QSGImageNode *>(oldNode);
    if (image_.isNull()) {
        delete node;
        return nullptr;
    }
    if (!node || upload_) {
        auto *texture = window()->createTextureFromImage(image_);
        if (!texture) {
            delete node;
            return nullptr;
        }
        if (!node) {
            node = window()->createImageNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
        }
        node->setTexture(texture);
        upload_ = false;
    }
    node->setRect(boundingRect());
    return node;
}
