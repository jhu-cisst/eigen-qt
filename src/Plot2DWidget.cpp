// SPDX-License-Identifier: MIT

/*
  Author(s):  Anton Deguet
  Created on: 2010-05-05

  (C) Copyright 2010-2026 Johns Hopkins University (JHU), All Rights Reserved.

*/

#include <EigenQt/Plot2DWidget.h>

#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QColor>
#include <QInputDialog>
#include <QWheelEvent>
#include <EigenQt/detail/Constants.h>
#include <cassert>
#include <cmath>
#include <algorithm>
#include <limits>

#include <EigenQt/OpenGLBaseWidget.h>

namespace EigenQt {

namespace {
QString formatDuration(double seconds)
{
    if (seconds < 1.0) {
        return QString::asprintf("%.0f ms", seconds * 1000.0);
    }
    if (seconds < 10.0) {
        return QString::asprintf("%.2f s", seconds);
    }
    return QString::asprintf(seconds < 100.0 ? "%.1f s" : "%.0f s", seconds);
}
} // namespace

Plot2DWidget::Plot2DWidget(QWidget *parent) : OpenGLBaseWidget(parent), Plot2DOpenGL()
{
    this->setFocusPolicy(Qt::StrongFocus);
    this->setToolTip(QString("Drag to move the view; wheel to zoom\n"
                             "'space' to pause/resume the view, 'r' to reset Y range; right click for menu"));
    // Context menu
    this->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, &Plot2DWidget::showContextMenu);
}

void Plot2DWidget::setDisplayYRangeScale(Plot2D::Scale *scale)
{
    if (scale) {
        DisplayYRangeScaleName = scale->name();
    } else {
        DisplayYRangeScaleName.reset();
    }
    update();
}

Plot2D::Scale *Plot2DWidget::displayYRangeScale() const
{
    if (!DisplayYRangeScaleName) {
        return nullptr;
    }
    const auto found = Scales.find(*DisplayYRangeScaleName);
    return found == Scales.end() ? nullptr : found->second.get();
}

bool Plot2DWidget::setHistoryDuration(double seconds, double samplesPerSecond)
{
    const double points = std::ceil(seconds * samplesPerSecond) + 1.0;
    if (!std::isfinite(seconds) || !std::isfinite(samplesPerSecond) || seconds <= 0.0
        || samplesPerSecond <= 0.0 || !std::isfinite(points) || points > 1000000.0) {
        return false;
    }
    setNumberOfPoints(static_cast<size_t>(points));
    HistoryDuration = seconds;
    HistorySampleRate = samplesPerSecond;
    update();
    return true;
}

bool Plot2DWidget::setLiveWindowDuration(double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0.0) {
        return false;
    }
    LiveWindowDuration = seconds;
    ConfiguredLiveWindowDuration = seconds;
    if (FollowingLive && seconds == 0.0) {
        setContinuousFitX(true);
    }
    update();
    return true;
}

void Plot2DWidget::updateLiveWindow()
{
    if (!FollowingLive || LiveWindowDuration <= 0.0) {
        return;
    }
    // One common X window keeps independently scaled traces aligned in time.
    double newest = std::numeric_limits<double>::lowest();
    bool hasData = false;
    for (const auto &entry : Scales) {
        double low, high;
        if (entry.second->computeDataRangeX(low, high) && std::isfinite(high)) {
            newest = std::max(newest, high);
            hasData = true;
        }
    }
    if (hasData) {
        for (auto &entry : Scales) {
            entry.second->setContinuousFitX(false);
            entry.second->fitX(newest - LiveWindowDuration, newest);
        }
    }
}

bool Plot2DWidget::historyBounds(double &low, double &high) const
{
    low = std::numeric_limits<double>::max();
    high = std::numeric_limits<double>::lowest();
    bool hasData = false;
    for (const auto &entry : Scales) {
        double scaleLow, scaleHigh;
        if (entry.second->computeDataRangeX(scaleLow, scaleHigh)
            && std::isfinite(scaleLow) && std::isfinite(scaleHigh)) {
            low = std::min(low, scaleLow);
            high = std::max(high, scaleHigh);
            hasData = true;
        }
    }
    return hasData;
}

void Plot2DWidget::clampHistoryWindow()
{
    double low, high;
    if (FollowingLive || width() <= 0 || !historyBounds(low, high)) {
        return;
    }
    for (auto &entry : Scales) {
        auto &scale = entry.second;
        const double left = scale->viewportToData(Eigen::Vector2d(0.0, 0.0)).x();
        const double right = scale->viewportToData(Eigen::Vector2d(width(), 0.0)).x();
        const double span = right - left;
        if (!std::isfinite(span) || span <= 0.0) {
            continue;
        }
        const double clamped = high - low <= span ? high - span : std::clamp(left, low, high - span);
        if (clamped != left) {
            scale->fitX(clamped, clamped + span);
        }
    }
}

void Plot2DWidget::saveFitSettings()
{
    // Keep the original automatic modes across repeated zooms and live returns.
    if (!SavedFitSettings.empty()) {
        return;
    }
    for (const auto &entry : Scales) {
        const auto &scale = entry.second;
        SavedFitSettings[entry.first] = {LiveWindowDuration > 0.0 || scale->continuousFitX(),
                                         scale->continuousFitY(), scale->continuousExpandY()};
    }
}

void Plot2DWidget::beginNavigation()
{
    if (FollowingLive) {
        saveFitSettings();
        FollowingLive = false;
    }
    // A paused view is a snapshot; samples keep being collected for when it resumes.
    setPaused(true);
    for (auto &entry : Scales) {
        entry.second->setContinuousFitX(false);
        entry.second->setContinuousFitY(false);
        entry.second->setContinuousExpandY(false);
    }
}

void Plot2DWidget::applyZoom(const QPointF &topLeft, const QPointF &bottomRight)
{
    if (width() <= 0 || height() <= 0 || topLeft.x() >= bottomRight.x()
        || topLeft.y() >= bottomRight.y()) {
        return;
    }
    double dataLowX = 0.0, dataHighX = 0.0;
    const bool hasHistory = historyBounds(dataLowX, dataHighX);
    // Zooming out stops once the data fits: keep the current window if it already does, else fit the data.
    const auto limitZoomOut = [](double &low, double &high, double currentLow, double currentHigh,
                                 double dataLow, double dataHigh, double maxSpan) {
        const double currentSpan = currentHigh - currentLow;
        if (high - low <= currentSpan || maxSpan <= 0.0) {
            return;
        }
        if (currentSpan >= maxSpan * (1.0 - 1e-6)) {
            low = currentLow;
            high = currentHigh;
        } else if (high - low > maxSpan) {
            low = 0.5 * (dataLow + dataHigh) - 0.5 * maxSpan;
            high = low + maxSpan;
        }
    };
    struct PlannedView { Scale *scale; Eigen::Vector2d low, high; double currentSpanX; };
    // Below a few samples a live window shows nothing useful.
    const double minLiveSpan = HistorySampleRate > 0.0 ? 10.0 / HistorySampleRate : 0.0;
    std::vector<PlannedView> planned;
    bool changed = false;
    for (auto &entry : Scales) {
        auto &scale = entry.second;
        const Eigen::Vector2d currentLow = scale->viewportToData(Eigen::Vector2d(0.0, 0.0));
        const Eigen::Vector2d currentHigh = scale->viewportToData(Eigen::Vector2d(width(), height()));
        const Eigen::Vector2d a = scale->viewportToData(Eigen::Vector2d(topLeft.x(), height() - topLeft.y()));
        const Eigen::Vector2d b = scale->viewportToData(Eigen::Vector2d(bottomRight.x(), height() - bottomRight.y()));
        if (!(a.allFinite() && b.allFinite() && currentLow.allFinite() && currentHigh.allFinite()
              && b.x() > a.x() && a.y() > b.y())) {
            continue;
        }
        Eigen::Vector2d low(a.x(), b.y()), high(b.x(), a.y());
        if (hasHistory) {
            limitZoomOut(low.x(), high.x(), currentLow.x(), currentHigh.x(), dataLowX, dataHighX,
                         dataHighX - dataLowX);
        }
        double dataLowY, dataHighY;
        if (FollowingLive && high.x() - low.x() < minLiveSpan) {
            low.x() = currentLow.x();
            high.x() = currentHigh.x();
        }
        if (scale->computeDataRangeY(dataLowY, dataHighY) && std::isfinite(dataLowY)
            && std::isfinite(dataHighY)) {
            // The extra 10% matches the margin of the automatic Y fit.
            limitZoomOut(low.y(), high.y(), currentLow.y(), currentHigh.y(), dataLowY, dataHighY,
                         1.1 * (dataHighY - dataLowY));
        }
        changed = changed || std::abs(high.x() - low.x() - (currentHigh.x() - currentLow.x())) > 1e-12
                  || std::abs(high.y() - low.y() - (currentHigh.y() - currentLow.y())) > 1e-12
                  || std::abs(low.x() - currentLow.x()) > 1e-12
                  || std::abs(low.y() - currentLow.y()) > 1e-12;
        planned.push_back({scale.get(), low, high, currentHigh.x() - currentLow.x()});
    }
    if (!changed) {
        return;
    }
    if (FollowingLive) {
        // Zooming resizes the live window and fixes Y, but keeps following the newest data.
        saveFitSettings();
        for (auto &entry : Scales) {
            entry.second->setContinuousFitY(false);
            entry.second->setContinuousExpandY(false);
        }
        const double spanX = planned.front().high.x() - planned.front().low.x();
        if (std::abs(spanX - planned.front().currentSpanX) > 1e-12) {
            LiveWindowDuration = spanX;
        }
        for (const auto &view : planned) {
            view.scale->fitY(view.low.y(), view.high.y(), 0.0);
        }
    } else {
        beginNavigation();
        for (const auto &view : planned) {
            view.scale->fitX(view.low.x(), view.high.x());
            view.scale->fitY(view.low.y(), view.high.y(), 0.0);
        }
    }
    ManualY = true;
    update();
}

void Plot2DWidget::panView(const QPoint &delta)
{
    if (width() <= 0 || height() <= 0 || delta.isNull()) {
        return;
    }
    double low = 0.0, high = 0.0;
    const bool hasHistory = historyBounds(low, high);
    beginNavigation();
    for (auto &entry : Scales) {
        auto &scale = entry.second;
        const Eigen::Vector2d bottomLeft = scale->viewportToData(Eigen::Vector2d(0.0, 0.0));
        const Eigen::Vector2d topRight = scale->viewportToData(Eigen::Vector2d(width(), height()));
        const double spanX = topRight.x() - bottomLeft.x();
        const double spanY = topRight.y() - bottomLeft.y();
        if (!bottomLeft.allFinite() || !topRight.allFinite() || spanX <= 0.0 || spanY <= 0.0) {
            continue;
        }
        // The data follows the pointer, so the view moves the opposite way.
        double newLeft = bottomLeft.x() - delta.x() * spanX / width();
        if (hasHistory) {
            // If the window exceeds the retained data, keep the full range visible.
            newLeft = high - low <= spanX ? high - spanX : std::clamp(newLeft, low, high - spanX);
        }
        double newBottom = bottomLeft.y() + delta.y() * spanY / height();
        scale->fitX(newLeft, newLeft + spanX);
        double dataLowY, dataHighY;
        if (delta.y() != 0 && scale->computeDataRangeY(dataLowY, dataHighY)
            && std::isfinite(dataLowY) && std::isfinite(dataHighY)) {
            // Data smaller than the view stays centered instead of being dragged away.
            newBottom = dataHighY - dataLowY <= spanY ? 0.5 * (dataLowY + dataHighY) - 0.5 * spanY
                                                      : std::clamp(newBottom, dataLowY, dataHighY - spanY);
            scale->fitY(newBottom, newBottom + spanY, 0.0);
        }
    }
    if (delta.y() != 0) {
        ManualY = true;
    }
    update();
}

void Plot2DWidget::initializeGL()
{
    Plot2DOpenGL::renderInitialize();
}

void Plot2DWidget::resizeGL(int width, int height)
{
    struct ManualView { Scale *scale; Eigen::Vector2d low, high; bool x, y; };
    std::vector<ManualView> views;
    if (Viewport.x() > 1.0 && Viewport.y() > 1.0) {
        for (auto &entry : Scales) {
            auto *scale = entry.second.get();
            views.push_back({scale, scale->viewportToData(Eigen::Vector2d::Zero()),
                             scale->viewportToData(Viewport), !scale->continuousFitX(),
                             !scale->continuousFitY() && !scale->continuousExpandY()});
        }
    }
    Plot2DOpenGL::renderResize(width, height);
    for (const auto &view : views) {
        if (view.x && view.low.allFinite() && view.high.allFinite() && view.high.x() > view.low.x()) {
            view.scale->fitX(view.low.x(), view.high.x());
        }
        if (view.y && view.low.allFinite() && view.high.allFinite() && view.high.y() > view.low.y()) {
            view.scale->fitY(view.low.y(), view.high.y(), 0.0);
        }
    }
    const qreal ratio = devicePixelRatioF();
    glViewport(0, 0, qRound(Viewport.x() * ratio), qRound(Viewport.y() * ratio));
}

void Plot2DWidget::paintGL()
{
    updateLiveWindow();
    clampHistoryWindow();
    Plot2DOpenGL::render();
    const auto *yScale = displayYRangeScale();
    double dataLow, dataHigh;
    const bool showSpan = HistorySampleRate > 0.0 && historyBounds(dataLow, dataHigh);
    if (yScale || showSpan) {
        const int font_size = 8;
        QPainter painter(this);
        painter.setFont(QFont("Helvetica", font_size));
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        if (yScale) {
            painter.setPen(palette().color(QPalette::Text));
            const Eigen::Vector2d range = yScale->viewingRangeY();
            painter.drawText(1, 1 + font_size, QString().asprintf("%0.2f", range.y()));
            painter.drawText(1, this->Viewport.y() - font_size, QString().asprintf("%0.2f", range.x()));
        }
        if (showSpan) {
            // Scales share the X window while live; the first one is representative.
            const Eigen::Vector2d rangeX = Scales.begin()->second->viewingRangeX();
            const QString label = QString("%1  %2").arg(formatDuration(rangeX.y() - rangeX.x()),
                                                          FollowingLive ? tr("LIVE") : tr("PAUSED"));
            painter.setPen(BackgroundColor.mean() < 0.5 ? QColor(220, 220, 220) : QColor(30, 30, 30));
            const int labelWidth = painter.fontMetrics().horizontalAdvance(label);
            painter.drawText(static_cast<int>(Viewport.x()) - labelWidth - 4,
                             static_cast<int>(Viewport.y()) - 4, label);
        }
        painter.end();
    }
}

void Plot2DWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
        OpenGLBaseWidget::mousePressEvent(event);
        return;
    }
    Panning = true;
    DragCurrent = event->pos();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void Plot2DWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!Panning) {
        OpenGLBaseWidget::mouseMoveEvent(event);
        return;
    }
    panView(event->pos() - DragCurrent);
    DragCurrent = event->pos();
    event->accept();
}

void Plot2DWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (!Panning || (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton)) {
        OpenGLBaseWidget::mouseReleaseEvent(event);
        return;
    }
    panView(event->pos() - DragCurrent);
    Panning = false;
    unsetCursor();
    event->accept();
}

void Plot2DWidget::wheelEvent(QWheelEvent *event)
{
    if (event->angleDelta().y() == 0) {
        event->ignore();
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    const QPointF center = event->position();
#else
    const QPointF center = event->posF();
#endif
    const double factor = std::pow(1.2, -event->angleDelta().y() / 120.0);
    applyZoom(QPointF(center.x() * (1.0 - factor), center.y() * (1.0 - factor)),
              QPointF(center.x() + (width() - center.x()) * factor,
                      center.y() + (height() - center.y()) * factor));
    event->accept();
}

void Plot2DWidget::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Space:
        this->pauseSlot(FollowingLive);
        break;
    case Qt::Key_R:
        this->setContinuousExpandYResetSlot();
        break;
    default:
        break;
    }
}

void Plot2DWidget::showContextMenu(const QPoint &pos)
{
    QPoint globalPos = this->mapToGlobal(pos);
    QMenu menu;

    QAction *pauseAction = new QAction(tr("Pause view"), &menu);
    pauseAction->setCheckable(true);
    pauseAction->setChecked(!FollowingLive);
    menu.addAction(pauseAction);
    connect(pauseAction, &QAction::toggled, this, &Plot2DWidget::pauseSlot);

    menu.addSeparator();

    QAction *returnToLive = menu.addAction(tr("Return to live"));
    returnToLive->setEnabled(!FollowingLive);
    connect(returnToLive, &QAction::triggered, this, &Plot2DWidget::returnToLiveSlot);
    QAction *resetView = menu.addAction(tr("Reset view"));
    connect(resetView, &QAction::triggered, this, &Plot2DWidget::resetViewSlot);
    if (HistorySampleRate > 0.0) {
        QAction *history = menu.addAction(tr("History duration..."));
        connect(history, &QAction::triggered, this, &Plot2DWidget::configureHistorySlot);
        QAction *window = menu.addAction(tr("Live window duration..."));
        connect(window, &QAction::triggered, this, &Plot2DWidget::configureLiveWindowSlot);
    }
    menu.addSeparator();

    QAction *fitXnow = new QAction("Fit X now", &menu);
    QAction *fitXalways = new QAction("Fit X always", &menu);
    fitXalways->setCheckable(true);
    fitXalways->setChecked(this->continuousFitX());
    menu.addAction(fitXnow);
    menu.addAction(fitXalways);
    connect(fitXnow, &QAction::triggered, this, &Plot2DWidget::fitXSlot);
    connect(fitXalways, &QAction::toggled, this, &Plot2DWidget::setContinuousFitXSlot);

    menu.addSeparator();

    QAction *fitYnow = new QAction("Fit Y now", &menu);
    QAction *fitYalways = new QAction("Fit Y always", &menu);
    QAction *expandYalways = new QAction("Expand Y always", &menu);
    QAction *expandYreset = new QAction("Expand Y reset", &menu);
    fitYalways->setCheckable(true);
    fitYalways->setChecked(this->continuousFitY());
    expandYalways->setCheckable(true);
    expandYalways->setChecked(this->continuousExpandY());
    menu.addAction(fitYnow);
    menu.addAction(fitYalways);
    menu.addAction(expandYalways);
    menu.addAction(expandYreset);
    connect(fitYnow, &QAction::triggered, this, &Plot2DWidget::fitYSlot);
    connect(fitYalways, &QAction::toggled, this, &Plot2DWidget::setContinuousFitYSlot);
    connect(expandYalways, &QAction::toggled, this, &Plot2DWidget::setContinuousExpandYSlot);
    connect(expandYreset, &QAction::triggered, this, &Plot2DWidget::setContinuousExpandYResetSlot);

    menu.exec(globalPos);
}

void Plot2DWidget::pauseSlot(bool checked)
{
    // Collection continues while paused, so resuming shows everything since.
    if (checked) {
        beginNavigation();
    } else {
        returnToLiveSlot();
    }
    this->update();
}

void Plot2DWidget::restoreLive(bool keepY)
{
    for (auto &entry : Scales) {
        const auto found = SavedFitSettings.find(entry.first);
        const bool hasSaved = found != SavedFitSettings.end();
        entry.second->setContinuousFitX(hasSaved ? found->second.x : true);
        if (keepY) {
            continue;
        }
        if (!hasSaved || found->second.expandY) {
            entry.second->setContinuousExpandY(true);
        } else {
            entry.second->setContinuousFitY(found->second.y);
        }
    }
    if (!keepY) {
        SavedFitSettings.clear();
        ManualY = false;
        LiveWindowDuration = ConfiguredLiveWindowDuration;
    }
    FollowingLive = true;
    setPaused(false);
}

void Plot2DWidget::returnToLiveSlot()
{
    // A Y range chosen by zoom stays fixed; only the time axis resumes following.
    restoreLive(ManualY);
    update();
}

void Plot2DWidget::resetViewSlot()
{
    restoreLive(false);
    update();
}

void Plot2DWidget::yModeChanged()
{
    const bool automatic = continuousFitY() || continuousExpandY();
    ManualY = !automatic;
    if (!automatic) {
        return;
    }
    for (auto &saved : SavedFitSettings) {
        const auto found = Scales.find(saved.first);
        if (found != Scales.end()) {
            saved.second.y = found->second->continuousFitY();
            saved.second.expandY = found->second->continuousExpandY();
        }
    }
}

void Plot2DWidget::configureHistorySlot()
{
    if (HistorySampleRate <= 0.0) {
        return;
    }
    bool accepted = false;
    const double maximum = std::min(86400.0, 999999.0 / HistorySampleRate);
    const double seconds = QInputDialog::getDouble(this, tr("History duration"),
        tr("Seconds to retain (approximate at %1 samples/s):").arg(HistorySampleRate),
        HistoryDuration, std::min(0.01, maximum), maximum, 2, &accepted);
    if (accepted) {
        setHistoryDuration(seconds, HistorySampleRate);
    }
}

void Plot2DWidget::configureLiveWindowSlot()
{
    bool accepted = false;
    const double seconds = QInputDialog::getDouble(this, tr("Live window duration"),
        tr("Visible seconds (0 fits all retained data):"), LiveWindowDuration,
        0.0, 86400.0, 2, &accepted);
    if (accepted) {
        setLiveWindowDuration(seconds);
    }
}

void Plot2DWidget::fitXSlot()
{
    this->setContinuousFitX(false);
    this->autoFitX();
    this->update();
}

void Plot2DWidget::fitYSlot()
{
    this->setContinuousFitY(false);
    this->autoFitY();
    this->yModeChanged();
    this->update();
}

void Plot2DWidget::setContinuousFitXSlot(bool checked)
{
    this->setContinuousFitX(checked);
    this->update();
}

void Plot2DWidget::setContinuousFitYSlot(bool checked)
{
    this->setContinuousFitY(checked);
    this->yModeChanged();
    this->update();
}

void Plot2DWidget::setContinuousExpandYSlot(bool checked)
{
    this->setContinuousExpandY(checked);
    this->yModeChanged();
    this->update();
}

void Plot2DWidget::setContinuousExpandYResetSlot()
{
    this->setContinuousExpandY(false);
    this->setContinuousExpandY(true);
    this->yModeChanged();
    this->update();
}

} // namespace EigenQt
