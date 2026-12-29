#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QtQml/qqmlregistration.h>

// One atomic page-local rectangle for a pan or zoom. The same object also
// exposes bounds to the row virtualizer and the editor's layout bindings.
class DesktopPageViewport : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QRectF bounds READ bounds WRITE setBounds NOTIFY boundsChanged FINAL)
public:
    using QObject::QObject;
    QRectF bounds() const { return bounds_; }
    void setBounds(const QRectF &value) {
        if (value == bounds_) return;
        bounds_ = value;
        emit boundsChanged();
    }
signals:
    void boundsChanged();
private:
    QRectF bounds_;
};

// Only an edge crossing needs to wake the card's QML bindings. A page
// movement commonly leaves every currently visible card on the same side.
class DesktopCardItem : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(DesktopPageViewport *pageViewport READ pageViewport WRITE setPageViewport NOTIFY pageViewportChanged FINAL)
    Q_PROPERTY(QPointF pageOrigin READ pageOrigin WRITE setPageOrigin NOTIFY pageOriginChanged FINAL)
    Q_PROPERTY(bool intersectsPage READ intersectsPage NOTIFY intersectsPageChanged FINAL)
public:
    using QQuickItem::QQuickItem;
    DesktopPageViewport *pageViewport() const { return viewport_.data(); }
    QPointF pageOrigin() const { return origin_; }
    bool intersectsPage() const { return intersects_; }
    void setPageOrigin(QPointF value) {
        if (value == origin_) return;
        origin_ = value;
        updateIntersection();
        emit pageOriginChanged();
    }
    void setPageViewport(DesktopPageViewport *value) {
        if (viewport_ == value) return;
        disconnect(boundsConnection_);
        disconnect(destroyConnection_);
        viewport_ = value;
        if (value) {
            boundsConnection_ = connect(value, &DesktopPageViewport::boundsChanged,
                                        this, &DesktopCardItem::updateIntersection);
            destroyConnection_ = connect(value, &QObject::destroyed, this, [this] {
                viewport_.clear();
                updateIntersection();
                emit pageViewportChanged();
            });
        }
        updateIntersection();
        emit pageViewportChanged();
    }
signals:
    void pageOriginChanged();
    void pageViewportChanged();
    void intersectsPageChanged();
protected:
    void geometryChange(const QRectF &current, const QRectF &old) override {
        QQuickItem::geometryChange(current, old);
        if (current.size() != old.size()) updateIntersection();
    }
private:
    void updateIntersection() {
        const QRectF area = viewport_ ? viewport_->bounds() : QRectF{};
        const bool inside = viewport_ && origin_.y() < area.bottom() && origin_.x() < area.right()
            && origin_.y() + qMax(1., height()) > area.top()
            && origin_.x() + qMax(1., width()) > area.left();
        if (inside == intersects_) return;
        intersects_ = inside;
        emit intersectsPageChanged();
    }
    QPointer<DesktopPageViewport> viewport_;
    QMetaObject::Connection boundsConnection_;
    QMetaObject::Connection destroyConnection_;
    QPointF origin_;
    bool intersects_ = false;
};
