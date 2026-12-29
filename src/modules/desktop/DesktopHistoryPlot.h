#pragma once

#include <QColor>
#include <QFutureWatcher>
#include <QImage>
#include <QJSValue>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

// Graph.js owns axes, sampling, units and permissions. Only numeric drawing
// instructions and colours leave the GUI thread.
class DesktopHistoryPlot : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QColor gridColor MEMBER gridColor_ NOTIFY gridColorChanged FINAL)
public:
    explicit DesktopHistoryPlot(QQuickItem *parent = nullptr);
    ~DesktopHistoryPlot() override;

    Q_INVOKABLE void requestPaint();
    Q_INVOKABLE void discard();
    Q_INVOKABLE void addSegment(const QJSValue &style, bool secondary, double baseline, const QColor &ink,
                                const QList<double> &coordinates, const QStringList &colours);

signals:
    void gridColorChanged();
    void paint(QRect region);
    void painted();

protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;

private:
    struct Frame;
    Frame *collecting_ = nullptr;
    QFutureWatcher<QImage> *worker_ = nullptr;
    QImage image_;
    QColor gridColor_;
    bool pending_ = false;
    bool upload_ = false;
};
