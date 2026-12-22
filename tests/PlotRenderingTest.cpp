// SPDX-License-Identifier: MIT
#include <EigenQt/Plot2DWidget.h>
#include <QApplication>
#include <QImage>
#include <QWheelEvent>
#include <QtTest>

class PlotRenderingTest : public QObject
{
    Q_OBJECT
private:
    QImage renderPlot(double originX, double originY, bool automatic)
    {
        EigenQt::Plot2DWidget plot;
        plot.resize(400, 240);
        plot.setNumberOfPoints(8);
        auto *scale = plot.addScale("scale");
        auto *signal = scale->addSignal("signal");
        // Wrap the circular buffer; every retained point is part of the curve.
        for (int i = 0; i < 10; ++i) {
            signal->appendPoint(Eigen::Vector2d(originX + i * 0.25,
                                                 originY + (i % 3) * 0.5));
        }
        scale->addVerticalLine("marker")->setX(originX + 1.25);
        if (!automatic) {
            scale->setContinuousFitX(false);
            scale->setContinuousFitY(false);
            scale->fitX(originX, originX + 2.5, 0.1);
            scale->fitY(originY - 1.0, originY + 2.0, 0.1);
        }
        plot.show();
        if (!QTest::qWaitForWindowExposed(&plot)) {
            return {};
        }
        QTest::qWait(50);
        return plot.grabFramebuffer();
    }

private slots:
    void historyNavigation()
    {
        EigenQt::Plot2DWidget plot;
        plot.resize(400, 240);
        QVERIFY(!plot.setHistoryDuration(-1, 10));
        QVERIFY(!plot.setHistoryDuration(10000000, 10));
        QVERIFY(!plot.setLiveWindowDuration(-1));
        QVERIFY(plot.setHistoryDuration(20, 10));
        QVERIFY(plot.setLiveWindowDuration(5));
        auto *scale = plot.addScale("positions");
        auto *signal = scale->addSignal("measured");
        auto *other = plot.addScale("effort");
        auto *otherSignal = other->addSignal("measured");
        QCOMPARE(signal->capacity(), size_t(201));
        for (int i = 0; i <= 200; ++i) {
            signal->appendPoint(Eigen::Vector2d(i * 0.1, i % 10));
            otherSignal->appendPoint(Eigen::Vector2d(i * 0.1, 100 + i % 10));
        }
        plot.show();
        if (!QTest::qWaitForWindowExposed(&plot) || plot.grabFramebuffer().isNull()) {
            QSKIP("An OpenGL-capable display is required");
        }
        QCOMPARE(scale->viewingRangeX().x(), 15.0);
        QCOMPARE(scale->viewingRangeX().y(), 20.0);
        QCOMPARE(other->viewingRangeX(), scale->viewingRangeX());

        // Dragging moves the view back in time and stops following live data.
        QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
        QTest::mouseMove(&plot, QPoint(200, 100));
        QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(200, 100));
        QVERIFY(!plot.isFollowingLive());
        QVERIFY(plot.isPaused());
        QVERIFY(std::abs(scale->viewingRangeX().x() - 13.75) < 1e-6);
        QVERIFY(std::abs(scale->viewingRangeX().y() - 18.75) < 1e-6);
        const double beforePan = scale->viewingRangeX().x();
        QTest::mousePress(&plot, Qt::MiddleButton, Qt::NoModifier, QPoint(100, 100));
        QTest::mouseMove(&plot, QPoint(200, 100));
        QTest::mouseRelease(&plot, Qt::MiddleButton, Qt::NoModifier, QPoint(200, 100));
        QVERIFY(scale->viewingRangeX().x() < beforePan);
        const double afterPan = scale->viewingRangeX().x();
        // Data shorter than the view stays centered when dragging vertically.
        QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
        QTest::mouseMove(&plot, QPoint(100, 130));
        QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(100, 130));
        QVERIFY(std::abs(0.5 * (scale->viewingRangeY().x() + scale->viewingRangeY().y()) - 4.5) < 1e-6);
        QVERIFY(std::abs(scale->viewingRangeX().x() - afterPan) < 1e-9);

        // Samples collected while paused are not shown, so the view stays put.
        signal->appendPoint(Eigen::Vector2d(20.1, 0));
        otherSignal->appendPoint(Eigen::Vector2d(20.1, 100));
        QCOMPARE(signal->pointCount(), size_t(201));
        QCOMPARE(signal->pointAt(200).x(), 20.0);
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY(std::abs(scale->viewingRangeX().x() - afterPan) < 1e-9);

        const double beforeWheel = scale->viewingRangeX().y() - scale->viewingRangeX().x();
        QWheelEvent wheel(QPointF(200, 120), plot.mapToGlobal(QPoint(200, 120)),
                          QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(&plot, &wheel);
        QVERIFY(scale->viewingRangeX().y() - scale->viewingRangeX().x() < beforeWheel);
        // Dragging stops at the data limits on both axes.
        for (const int dy : {500, -1000}) {
            QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(200, 200));
            QTest::mouseMove(&plot, QPoint(200, 200 + dy));
            QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(200, 200 + dy));
            QVERIFY(scale->viewingRangeY().x() >= -1e-9);
            QVERIFY(scale->viewingRangeY().y() <= 9.0 + 1e-9);
        }
        QTest::mousePress(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(10, 100));
        QTest::mouseMove(&plot, QPoint(10000, 100));
        QTest::mouseRelease(&plot, Qt::LeftButton, Qt::NoModifier, QPoint(10000, 100));
        QVERIFY(scale->viewingRangeX().x() >= -1e-9);
        const Eigen::Vector2d xBeforeResize = scale->viewingRangeX();
        const Eigen::Vector2d yBeforeResize = scale->viewingRangeY();
        plot.resize(600, 300);
        QTest::qWait(50);
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY((scale->viewingRangeX() - xBeforeResize).norm() < 1e-8);
        QVERIFY((scale->viewingRangeY() - yBeforeResize).norm() < 1e-8);

        const Eigen::Vector2d zoomedY = scale->viewingRangeY();
        plot.returnToLiveSlot();
        QVERIFY(plot.isFollowingLive());
        QVERIFY(!plot.isPaused());
        for (int i = 201; i <= 400; ++i) {
            signal->appendPoint(Eigen::Vector2d(i * 0.1, i % 10));
            otherSignal->appendPoint(Eigen::Vector2d(i * 0.1, 100 + i % 10));
        }
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY(std::abs(scale->viewingRangeX().y() - 40.0) < 1e-9);
        QVERIFY(std::abs(scale->viewingRangeX().x() - 35.0) < 1e-9);
        // The height selected while zooming is kept when going live.
        QVERIFY(!scale->continuousExpandY());
        QVERIFY(!scale->continuousFitY());
        QVERIFY((scale->viewingRangeY() - zoomedY).norm() < 1e-8);

        // Pausing holds the view and the displayed data; resuming shows what arrived meanwhile.
        const size_t countBeforePause = signal->pointCount();
        const Eigen::Vector2d lastPoint = signal->pointAt(countBeforePause - 1);
        QTest::keyClick(&plot, Qt::Key_Space);
        QVERIFY(!plot.isFollowingLive());
        signal->appendPoint(Eigen::Vector2d(40.1, 0));
        otherSignal->appendPoint(Eigen::Vector2d(40.1, 100));
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY(std::abs(scale->viewingRangeX().y() - 40.0) < 1e-9);
        QCOMPARE(signal->pointCount(), countBeforePause);
        QCOMPARE(signal->pointAt(countBeforePause - 1), lastPoint);
        QTest::keyClick(&plot, Qt::Key_Space);
        QVERIFY(plot.isFollowingLive());
        QCOMPARE(signal->pointCount(), countBeforePause);
        signal->appendPoint(Eigen::Vector2d(40.1, 0));
        otherSignal->appendPoint(Eigen::Vector2d(40.1, 100));
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY(std::abs(scale->viewingRangeX().y() - 40.1) < 1e-9);

        plot.resetViewSlot();
        QVERIFY(scale->continuousExpandY());

        QVERIFY(plot.setHistoryDuration(5, 10));
        QCOMPARE(signal->capacity(), size_t(51));
        QCOMPARE(signal->pointAt(50).x(), 40.1);
    }

    void liveWindowFitsVisibleY()
    {
        EigenQt::Plot2DWidget plot;
        plot.resize(400, 240);
        QVERIFY(plot.setHistoryDuration(20, 10));
        QVERIFY(plot.setLiveWindowDuration(5));
        auto *scale = plot.addScale("scale");
        auto *signal = scale->addSignal("signal");
        // Large values only in the part of the history that has scrolled out of view.
        for (int i = 0; i <= 200; ++i) {
            signal->appendPoint(Eigen::Vector2d(i * 0.1, i < 100 ? 1000.0 : 1.0 + (i % 2)));
        }
        plot.show();
        if (!QTest::qWaitForWindowExposed(&plot) || plot.grabFramebuffer().isNull()) {
            QSKIP("An OpenGL-capable display is required");
        }
        QVERIFY(scale->viewingRangeY().y() < 10.0);
    }

    void zoomOutStopsWhenDataFits()
    {
        EigenQt::Plot2DWidget plot;
        plot.resize(400, 240);
        QVERIFY(plot.setHistoryDuration(20, 10));
        QVERIFY(plot.setLiveWindowDuration(5));
        auto *scale = plot.addScale("scale");
        auto *signal = scale->addSignal("signal");
        for (int i = 0; i <= 200; ++i) {
            signal->appendPoint(Eigen::Vector2d(i * 0.1, i % 10));
        }
        plot.show();
        if (!QTest::qWaitForWindowExposed(&plot) || plot.grabFramebuffer().isNull()) {
            QSKIP("An OpenGL-capable display is required");
        }
        const auto zoomOut = [&plot]() {
            QWheelEvent wheel(QPointF(200, 120), plot.mapToGlobal(QPoint(200, 120)),
                              QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(&plot, &wheel);
            plot.grabFramebuffer();
        };
        for (int i = 0; i < 30; ++i) {
            zoomOut();
        }
        QVERIFY(plot.isFollowingLive());
        QVERIFY(!plot.isPaused());
        QVERIFY(std::abs(scale->viewingRangeX().x()) < 1e-6);
        QVERIFY(std::abs(scale->viewingRangeX().y() - 20.0) < 1e-6);
        QVERIFY(scale->viewingRangeY().y() - scale->viewingRangeY().x() <= 1.1 * 9.0 + 1e-6);
        const Eigen::Vector2d rangeX = scale->viewingRangeX();
        const Eigen::Vector2d rangeY = scale->viewingRangeY();
        zoomOut();
        QCOMPARE(scale->viewingRangeX(), rangeX);
        QCOMPARE(scale->viewingRangeY(), rangeY);

        // Zooming leaves the view live: the window keeps its width and follows new data.
        signal->appendPoint(Eigen::Vector2d(20.1, 0));
        QVERIFY(!plot.grabFramebuffer().isNull());
        QVERIFY(std::abs(scale->viewingRangeX().y() - 20.1) < 1e-6);
        QVERIFY(std::abs(scale->viewingRangeX().y() - scale->viewingRangeX().x() - 20.0) < 1e-6);
    }

    void largeCoordinates_data()
    {
        QTest::addColumn<bool>("automatic");
        QTest::addColumn<double>("originX");
        QTest::addColumn<double>("originY");
        QTest::newRow("automatic-positive") << true << 1e9 << 1e9;
        QTest::newRow("manual-positive") << false << 1e9 << 1e9;
        QTest::newRow("automatic-negative") << true << -1e9 << -1e9;
        QTest::newRow("manual-x-only") << false << 349000.0 << 0.0;
        QTest::newRow("manual-y-only") << false << 0.0 << 1e9;
    }

    void largeCoordinates()
    {
        QFETCH(bool, automatic);
        QFETCH(double, originX);
        QFETCH(double, originY);
        const QImage reference = renderPlot(0.0, 0.0, automatic);
        if (reference.isNull()) {
            QSKIP("An OpenGL-capable display is required");
        }
        const QImage shifted = renderPlot(originX, originY, automatic);
        QVERIFY(!shifted.isNull());
        QCOMPARE(shifted.size(), reference.size());
        int different = 0;
        int drawn = 0;
        const QRgb background = reference.pixel(0, 0);
        for (int y = 0; y < reference.height(); ++y) {
            for (int x = 0; x < reference.width(); ++x) {
                drawn += reference.pixel(x, y) != background;
                different += reference.pixel(x, y) != shifted.pixel(x, y);
            }
        }
        QVERIFY(drawn > 100);
        QVERIFY2(different < 20, qPrintable(QString("%1 pixels differ").arg(different)));
    }
};

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
        && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        return 77;
    }
    QApplication app(argc, argv);
    PlotRenderingTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "PlotRenderingTest.moc"