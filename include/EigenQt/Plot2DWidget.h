// SPDX-License-Identifier: MIT

/*
  Author(s):  Anton Deguet
  Created on: 2010-05-05

  (C) Copyright 2010-2026 Johns Hopkins University (JHU), All Rights Reserved.

*/

#ifndef EIGENQT_PLOT2DOPENGLQTWIDGET_H
#define EIGENQT_PLOT2DOPENGLQTWIDGET_H

#include <EigenQt/ForwardDeclarations.h>
#include <EigenQt/Plot2DOpenGL.h>

#include <EigenQt/plot_export.h>

#include <EigenQt/OpenGLBaseWidget.h>

#include <utility>
#include <optional>
#include <QPoint>

namespace EigenQt {

class EIGENQT_PLOT_EXPORT Plot2DWidget : public OpenGLBaseWidget, public Plot2DOpenGL
{
    Q_OBJECT

public:
    Plot2DWidget(QWidget *parent = 0);
    ~Plot2DWidget(){};

    void setDisplayYRangeScale(Plot2D::Scale *scale);
    Plot2D::Scale *displayYRangeScale() const;

    /*! Configure retained time-series history using an expected sample rate.
        Returns false for invalid values or more than one million points per signal.
        X values must be timestamps in seconds. Resizing preserves recent samples. */
    bool setHistoryDuration(double seconds, double samplesPerSecond);
    double historyDuration() const { return HistoryDuration; }
    double historySampleRate() const { return HistorySampleRate; }

    /*! Set the live time window in seconds; zero restores normal automatic X fit. */
    bool setLiveWindowDuration(double seconds);
    double liveWindowDuration() const { return LiveWindowDuration; }
    bool isFollowingLive() const { return FollowingLive; }

protected:
    /*! Methods required for Qt */
    //@{
    virtual void initializeGL();
    virtual void resizeGL(int w, int h);
    virtual void paintGL();
    virtual void keyPressEvent(QKeyEvent *event);
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    //@}

public slots:
    void showContextMenu(const QPoint &pos);
    void pauseSlot(bool);
    void fitXSlot();
    void fitYSlot();
    void setContinuousFitXSlot(bool);
    void setContinuousFitYSlot(bool);
    void setContinuousExpandYSlot(bool);
    void setContinuousExpandYResetSlot();
    void returnToLiveSlot();
    void resetViewSlot();
    void configureHistorySlot();
    void configureLiveWindowSlot();

protected:
    // Resolve the selection on each paint instead of retaining a borrowed pointer.
    std::optional<std::string> DisplayYRangeScaleName;

private:
    struct FitSettings { bool x, y, expandY; };
    void beginNavigation();
    void saveFitSettings();
    void restoreLive(bool keepY);
    void yModeChanged();
    void applyZoom(const QPointF &topLeft, const QPointF &bottomRight);
    void panView(const QPoint &deltaInPixels);
    void updateLiveWindow();
    bool historyBounds(double &low, double &high) const;
    void clampHistoryWindow();
    std::map<std::string, FitSettings> SavedFitSettings;
    bool FollowingLive = true;
    bool ManualY = false;
    double HistoryDuration = 0.0;
    double HistorySampleRate = 0.0;
    double LiveWindowDuration = 0.0;
    double ConfiguredLiveWindowDuration = 0.0;
    bool Panning = false;
    QPoint DragCurrent;
};

} // namespace EigenQt

#endif // EIGENQT_PLOT2DOPENGLQTWIDGET_H
