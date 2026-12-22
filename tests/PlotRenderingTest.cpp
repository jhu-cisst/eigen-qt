// SPDX-License-Identifier: MIT
#include <EigenQt/Plot2DWidget.h>
#include <QApplication>
#include <QImage>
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