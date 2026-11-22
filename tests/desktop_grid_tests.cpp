#define WHAT_DESKTOP_QML_URL "qrc:/qt/qml/WHAT/Desktop/"
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QTemporaryDir>
#include <QSettings>
#include <QFontDatabase>
#include "modules/desktop/DesktopBackend.h"
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QVector4D>
#include <rhi/qrhi.h>
#include <QtTest>

class GridRenderTests : public QObject
{
    Q_OBJECT
    QTemporaryDir settingsDirectory;
private slots:
    void initTestCase()
    {
        QQuickWindow::setSceneGraphBackend("rhi");
#ifdef Q_OS_WIN
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
#endif
        QVERIFY(settingsDirectory.isValid());
        QCoreApplication::setOrganizationName("WhatDesktopTests");
        QCoreApplication::setApplicationName("GridRenderTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
#ifdef Q_OS_WIN
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/seguisb.ttf");
#endif
    }

    void transparentBackgroundPreservesGridAndRetractingGlow_data()
    {
        QTest::addColumn<qreal>("dpr");
        QTest::newRow("100 percent") << 1.0;
        QTest::newRow("150 percent") << 1.5;
    }

    void transparentBackgroundPreservesGridAndRetractingGlow()
    {
        QFETCH(qreal, dpr);
        const QSize pixelSize = QSize(192, 192) * dpr;
        const auto point = [dpr](int x, int y) { return QPoint(qRound(x * dpr), qRound(y * dpr)); };
        // Render a synthetic grid into a private texture. No window is shown or captured.
        QQuickRenderControl renderer;
        QQuickWindow window(&renderer);
        window.setColor(Qt::transparent);
        window.resize(192, 192);
        window.contentItem()->setSize(QSizeF(192, 192));
        QVERIFY(renderer.initialize());
        auto *rhi = renderer.rhi();
        QVERIFY(rhi);
        std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, pixelSize, 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(texture->create());
        std::unique_ptr<QRhiRenderBuffer> depth(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, pixelSize, 1));
        QVERIFY(depth->create());
        QRhiTextureRenderTargetDescription description(QRhiColorAttachment(texture.get()));
        description.setDepthStencilBuffer(depth.get());
        std::unique_ptr<QRhiTextureRenderTarget> renderTarget(rhi->newTextureRenderTarget(description));
        std::unique_ptr<QRhiRenderPassDescriptor> renderPass(renderTarget->newCompatibleRenderPassDescriptor());
        renderTarget->setRenderPassDescriptor(renderPass.get());
        QVERIFY(renderTarget->create());
        auto target = QQuickRenderTarget::fromRhiRenderTarget(renderTarget.get());
        target.setDevicePixelRatio(dpr);
        window.setRenderTarget(target);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            ShaderEffect {
                width: 192; height: 192
                property real u_zoom: 1
                property real u_offsetX: 0
                property real u_offsetY: 0
                property real u_gridSize: 20
                property real u_dpr: 1
                property size u_viewSize: Qt.size(width, height)
                property vector4d u_bgColor: Qt.vector4d(0.1, 0.2, 0.3, 0)
                property vector4d u_minorColor: Qt.vector4d(0.3, 0.4, 0.5, 0.4)
                property vector4d u_majorColor: Qt.vector4d(0.5, 0.6, 0.7, 0.58)
                property vector4d u_dragRect: Qt.vector4d(64, 64, 64, 64)
                property vector4d u_dragLight: Qt.vector4d(0, 1, 0, 0)
                property real u_dragRadius: 0
                property vector4d u_menuRect: Qt.vector4d(64, 64, 64, 64)
                property vector4d u_menuLight: Qt.vector4d(0, 1, 0, 0)
                property real u_menuRadius: 0
                property vector4d u_panelRect: Qt.vector4d(64, 64, 64, 64)
                property vector4d u_panelLight: Qt.vector4d(0, 1, 0, 0)
                property real u_panelRadius: 0
                property vector4d u_windowRect: Qt.vector4d(64, 64, 64, 64)
                property vector4d u_promptRect: u_windowRect
                property vector4d u_dropdownRect: u_windowRect
                property vector2d u_promptGlow: Qt.vector2d(0, 0)
                property vector2d u_dropdownGlow: Qt.vector2d(0, 0)
                property vector4d u_windowLight: Qt.vector4d(0, 1, 0, 0)
                property real u_screenGlowRadius: u_gridSize * 1.5 * u_zoom
                property real u_edit: 0
                vertexShader: "qrc:/what/desktop/shaders/grid.vert.qsb"
                fragmentShader: "qrc:/what/desktop/shaders/grid.frag.qsb"
            }
        )", QUrl());
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *grid = qobject_cast<QQuickItem *>(object.get());
        QVERIFY(grid);
        grid->setProperty("u_dpr", dpr);
        grid->setParentItem(window.contentItem());
        auto render = [&]() {
            renderer.polishItems();
            renderer.beginFrame();
            renderer.sync();
            renderer.render();
            QRhiReadbackResult result;
            auto *readback = rhi->nextResourceUpdateBatch();
            readback->readBackTexture(texture.get(), &result);
            renderer.commandBuffer()->resourceUpdate(readback);
            renderer.endFrame();
            QImage pixels(reinterpret_cast<const uchar *>(result.data.constData()), result.pixelSize.width(),
                          result.pixelSize.height(), QImage::Format_RGBA8888_Premultiplied);
            return rhi->isYUpInFramebuffer() ? pixels.flipped() : pixels.copy();
        };
        const auto transparent = render();
        QCOMPARE(transparent.size(), pixelSize);
        QCOMPARE(transparent.pixelColor(point(10, 10)).alpha(), 0);
        QVERIFY(transparent.pixelColor(point(20, 10)).alpha() > 5);
        grid->setProperty("u_bgColor", QVariant::fromValue(QVector4D(0.1, 0.2, 0.3, 0.35)));
        const auto translucent = render();
        grid->setProperty("u_windowLight", QVariant::fromValue(QVector4D(0, 1, 0, 0.8)));
        const auto windowGlow = render();
        QVERIFY(windowGlow.pixelColor(point(60, 80)).green() > translucent.pixelColor(point(60, 80)).green());
        grid->setProperty("u_windowLight", QVariant::fromValue(QVector4D(0, 1, 0, 0)));
        QCOMPARE(render(), translucent);
        QVERIFY(qAbs(translucent.pixelColor(point(10, 10)).alphaF() - 0.35) < 0.01);
        grid->setProperty("u_bgColor", QVariant::fromValue(QVector4D(0.1, 0.2, 0.3, 1)));
        QCOMPARE(render().pixelColor(point(10, 10)).alpha(), 255);
        grid->setProperty("u_bgColor", QVariant::fromValue(QVector4D(0.1, 0.2, 0.3, 0)));
        grid->setProperty("u_dragLight", QVariant::fromValue(QVector4D(0, 1, 0, 1)));
        grid->setProperty("u_dragRadius", 60);
        const auto expanded = render();
        grid->setProperty("u_dragRadius", 6);
        const auto contracted = render();
        QVERIFY(expanded.pixelColor(point(140, 100)).green() > contracted.pixelColor(point(140, 100)).green() + 20);
        QCOMPARE(contracted.pixelColor(point(140, 100)), transparent.pixelColor(point(140, 100)));
        grid->setProperty("u_dragRadius", 0);
        grid->setProperty("u_dragLight", QVariant::fromValue(QVector4D(0, 1, 0, 0)));
        QCOMPARE(render(), transparent);
        for (const auto &prefix : {QByteArray("u_menu"), QByteArray("u_panel")}) {
            grid->setProperty((prefix + "Light").constData(), QVariant::fromValue(QVector4D(0, 1, 0, 1)));
            grid->setProperty((prefix + "Radius").constData(), 60);
            QVERIFY(render().pixelColor(point(140, 100)).green() > transparent.pixelColor(point(140, 100)).green() + 20);
            grid->setProperty((prefix + "Radius").constData(), 6);
            QCOMPARE(render().pixelColor(point(140, 100)), transparent.pixelColor(point(140, 100)));
            grid->setProperty((prefix + "Light").constData(), QVariant::fromValue(QVector4D(0, 1, 0, 0)));
            QCOMPARE(render(), transparent);
        }
        // Match a widget's world-space rectangle to the window's screen-space footprint.
        // Equal light intensity lets us compare the falloff at every edge and corner.
        const QVector4D light(0, 1, 0, 0.8f);
        const QVector4D dark(0, 1, 0, 0);
        grid->setProperty("u_offsetX", 12);
        grid->setProperty("u_offsetY", -8);
        for (const int cellSize : {16, 32}) {
            for (const float zoom : {0.5f, 1.0f, 2.0f}) {
                grid->setProperty("u_gridSize", cellSize);
                grid->setProperty("u_zoom", zoom);
                grid->setProperty("u_dragRect", QVariant::fromValue(QVector4D(76, 56, 64, 64) / zoom));
                grid->setProperty("u_dragRadius", cellSize * 1.5);
                const auto unlit = render();
                grid->setProperty("u_dragLight", QVariant::fromValue(light));
                const auto widget = render();
                QVERIFY(widget.pixelColor(point(62, 80)) != unlit.pixelColor(point(62, 80)));
                grid->setProperty("u_dragLight", QVariant::fromValue(dark));
                grid->setProperty("u_windowLight", QVariant::fromValue(light));
                QVERIFY2(render() == widget, qPrintable(QString("Window and widget glows differ at grid size %1, zoom %2")
                        .arg(cellSize).arg(zoom)));
                grid->setProperty("u_windowLight", QVariant::fromValue(dark));
                for (const char *glow : {"u_promptGlow", "u_dropdownGlow"}) {
                    grid->setProperty(glow, QVariant::fromValue(QVector2D(light.w(), cellSize * 1.5f * zoom)));
                    QVERIFY2(render() == widget, glow);
                    grid->setProperty(glow, QVariant::fromValue(QVector2D()));
                    QCOMPARE(render(), unlit);
                }
            }
        }
        window.setRenderTarget({});
        renderTarget.reset();
        renderPass.reset();
        depth.reset();
        texture.reset();
        renderer.invalidate();
    }
    void menuContentDistortsDuringMotionAndReturnsToExactPixels()
    {
        // Render a synthetic grid into a private texture. No window is shown or captured.
        QQuickRenderControl renderer;
        QQuickWindow window(&renderer);
        window.setColor(Qt::transparent);
        window.resize(192, 192);
        window.contentItem()->setSize(QSizeF(192, 192));
        QVERIFY(renderer.initialize());
        auto *rhi = renderer.rhi();
        QVERIFY(rhi);
        std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, QSize(192, 192), 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(texture->create());
        std::unique_ptr<QRhiRenderBuffer> depth(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, QSize(192, 192), 1));
        QVERIFY(depth->create());
        QRhiTextureRenderTargetDescription description(QRhiColorAttachment(texture.get()));
        description.setDepthStencilBuffer(depth.get());
        std::unique_ptr<QRhiTextureRenderTarget> renderTarget(rhi->newTextureRenderTarget(description));
        std::unique_ptr<QRhiRenderPassDescriptor> renderPass(renderTarget->newCompatibleRenderPassDescriptor());
        renderTarget->setRenderPassDescriptor(renderPass.get());
        QVERIFY(renderTarget->create());
        auto target = QQuickRenderTarget::fromRhiRenderTarget(renderTarget.get());
        target.setDevicePixelRatio(1);
        window.setRenderTarget(target);
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import "controls"
            Item {
                id: fixture
                width: 192; height: 192
                property real phase: 1
                Rectangle {
                    id: content
                    anchors.fill: parent
                    color: Qt.rgba(0.094, 0.137, 0.18, 1)
                    Repeater {
                        model: 11
                        Rectangle {
                            required property int index
                            x: index * 16 + 8; y: 10
                            width: 4; height: 172
                            color: Qt.rgba(0.118, 0.725, 0.91, 1)
                        }
                    }
                }
                MenuMotion {
                    objectName: "motion"
                    targetItem: content
                    reveal: fixture.phase
                }
            }
        )", QUrl(WHAT_DESKTOP_QML_URL "MenuRenderTest.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *grid = qobject_cast<QQuickItem *>(object.get());
        QVERIFY(grid);
        grid->setParentItem(window.contentItem());
        auto render = [&]() {
            renderer.polishItems();
            renderer.beginFrame();
            renderer.sync();
            renderer.render();
            QRhiReadbackResult result;
            auto *readback = rhi->nextResourceUpdateBatch();
            readback->readBackTexture(texture.get(), &result);
            renderer.commandBuffer()->resourceUpdate(readback);
            renderer.endFrame();
            QImage pixels(reinterpret_cast<const uchar *>(result.data.constData()), result.pixelSize.width(),
                          result.pixelSize.height(), QImage::Format_RGBA8888_Premultiplied);
            return rhi->isYUpInFramebuffer() ? pixels.flipped() : pixels.copy();
        };
        const auto baseline = render();
        auto *motion = object->findChild<QObject *>("motion");
        QVERIFY(motion);
        QVERIFY(!motion->property("active").toBool());
        grid->setProperty("phase", 0.5);
        const auto distorted = render();
        QVERIFY(motion->property("active").toBool());
        int changed = 0;
        for (int y = 0; y < 192; ++y)
            for (int x = 0; x < 192; ++x) {
                if (baseline.pixelColor(x, y) != distorted.pixelColor(x, y)) ++changed;
                QCOMPARE(distorted.pixelColor(x, y).alpha(), 255);
            }
        QVERIFY(changed > 1000);
        grid->setProperty("phase", 1.0);
        QCOMPARE(render(), baseline);
        QVERIFY(!motion->property("active").toBool());
        grid->setProperty("phase", 0.35);
        QVERIFY(render() != baseline);
        grid->setProperty("phase", 0.0);
        QCOMPARE(render(), baseline);
        QVERIFY(!motion->property("active").toBool());
        window.setRenderTarget({});
        renderTarget.reset();
        renderPass.reset();
        depth.reset();
        texture.reset();
        renderer.invalidate();
    }
    void realWidgetInspectorDistortsWhileItsContentIsVisible()
    {
        // Render a synthetic grid into a private texture. No window is shown or captured.
        QQuickRenderControl renderer;
        QQuickWindow window(&renderer);
        window.setColor(Qt::transparent);
        window.resize(800, 600);
        window.contentItem()->setSize(QSizeF(800, 600));
        QVERIFY(renderer.initialize());
        auto *rhi = renderer.rhi();
        QVERIFY(rhi);
        std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA8, QSize(800, 600), 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        QVERIFY(texture->create());
        std::unique_ptr<QRhiRenderBuffer> depth(rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, QSize(800, 600), 1));
        QVERIFY(depth->create());
        QRhiTextureRenderTargetDescription description(QRhiColorAttachment(texture.get()));
        description.setDepthStencilBuffer(depth.get());
        std::unique_ptr<QRhiTextureRenderTarget> renderTarget(rhi->newTextureRenderTarget(description));
        std::unique_ptr<QRhiRenderPassDescriptor> renderPass(renderTarget->newCompatibleRenderPassDescriptor());
        renderTarget->setRenderPassDescriptor(renderPass.get());
        QVERIFY(renderTarget->create());
        auto target = QQuickRenderTarget::fromRhiRenderTarget(renderTarget.get());
        target.setDevicePixelRatio(1);
        window.setRenderTarget(target);
        QTemporaryDir directory;
        DesktopBackend backend(nullptr, directory.path());
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("backendManager", &backend);
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            Item {
                id: fixture
                width: 800; height: 600
                clip: true
                property alias workspaceBoard: board
                WidgetBoard { id: board; anchors.fill: parent; deferInitialLoad: true }
                BoardInspector {
                    id: inspector
                    board: fixture.workspaceBoard
                    width: 344; height: parent.height
                    x: parent.width - width * reveal
                }
                Component.onCompleted: {
                    const id = board.addWidget("Performance");
                    board.updateWidgetTitle(id, "Widget inspector preview");
                    board.openInspector("widget", id);
                }
            }
        )", QUrl(WHAT_DESKTOP_QML_URL "InspectorRenderTest.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *grid = qobject_cast<QQuickItem *>(object.get());
        QVERIFY(grid);
        grid->setParentItem(window.contentItem());
        auto render = [&]() {
            renderer.polishItems();
            renderer.beginFrame();
            renderer.sync();
            renderer.render();
            QRhiReadbackResult result;
            auto *readback = rhi->nextResourceUpdateBatch();
            readback->readBackTexture(texture.get(), &result);
            renderer.commandBuffer()->resourceUpdate(readback);
            renderer.endFrame();
            QImage pixels(reinterpret_cast<const uchar *>(result.data.constData()), result.pixelSize.width(),
                          result.pixelSize.height(), QImage::Format_RGBA8888_Premultiplied);
            return rhi->isYUpInFramebuffer() ? pixels.flipped() : pixels.copy();
        };
        render();
        auto *panel = object->findChild<QQuickItem *>("boardInspector");
        auto *board = object->findChild<QObject *>("widgetBoard");
        QVERIFY(panel && board);
        auto *motion = panel->findChild<QObject *>("panelMotion");
        QVERIFY(motion);
        for (auto *child : panel->findChildren<QObject *>()) {
            if (child->inherits("QQuickBehavior")) child->setProperty("enabled", false);
        }
        const auto intensity = motion->property("intensity");
        for (bool opening : {true, false}) {
            board->setProperty("inspectorOpen", opening);
            for (double phase : (opening ? QList<double>{0.65, 0.85, 0.95} : QList<double>{0.95, 0.85, 0.65})) {
                panel->setProperty("reveal", phase);
                motion->setProperty("intensity", 0.0);
                const auto plain = render();
                motion->setProperty("intensity", intensity);
                const auto warped = render();
                QVERIFY2(motion->property("active").toBool(), qPrintable(QString("reveal=%1, visible=%2")
                    .arg(panel->property("reveal").toDouble()).arg(panel->isVisible())));
                int changed = 0;
                for (int y = 16; y < 584; ++y)
                    for (int x = qCeil(panel->x()) + 16; x < 800; ++x)
                        if (plain.pixelColor(x, y) != warped.pixelColor(x, y)) ++changed;
                qInfo() << "Inspector" << (opening ? "opening" : "closing") << phase << "visible changed pixels" << changed;
                QVERIFY(changed > 1200);
            }
        }
        panel->setProperty("reveal", 0.0);
        render();
        QVERIFY(!motion->property("active").toBool());
        QVERIFY(!panel->isVisible());
        board->setProperty("inspectorOpen", true);
        panel->setProperty("reveal", 1.0);
        const auto settled = render();
        const QRect panelBounds = panel->mapRectToScene(panel->boundingRect()).toAlignedRect();
        const auto background = panel->property("color").value<QColor>().rgba();
        const auto accent = board->property("accentColor").value<QColor>().rgba();
        QCOMPARE(settled.pixelColor(panelBounds.left(), panelBounds.center().y()).rgba(), accent);
        QCOMPARE(settled.pixelColor(panelBounds.right(), panelBounds.center().y()).rgba(), background);
        QCOMPARE(settled.pixelColor(panelBounds.center().x(), panelBounds.top()).rgba(), background);
        QCOMPARE(settled.pixelColor(panelBounds.center().x(), panelBounds.bottom()).rgba(), background);
        motion->setProperty("intensity", 0.0);
        QCOMPARE(render(), settled);
        QVERIFY(!motion->property("active").toBool());
        window.setRenderTarget({});
        renderTarget.reset();
        renderPass.reset();
        depth.reset();
        texture.reset();
        renderer.invalidate();
    }
};

QTEST_MAIN(GridRenderTests)
#include "desktop_grid_tests.moc"

