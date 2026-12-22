.. SPDX-License-Identifier: MIT
.. SPDX-FileCopyrightText: 2026 EigenQt contributors

Streaming plots
===============

``EigenQt::Plot2DWidget`` displays samples grouped into named scales. Each scale has
its own data-to-viewport transformation and can contain multiple signals and
vertical reference lines. Link ``EigenQt::Plot`` and include
``<EigenQt/Plot2DWidget>``.

.. figure:: images/plot-widget.png
   :alt: Two colored streaming signals and a vertical reference line
   :width: 100%

   Signals on the same scale share viewing ranges and fitting behavior.

Create a plot
-------------

.. code-block:: cpp

   #include <EigenQt/Plot2DWidget>

   auto *plot = new EigenQt::Plot2DWidget(parent);
   plot->setNumberOfPoints(1000);
   auto *scale = plot->addScale("position");
   auto *signal = scale->addSignal("joint-1");
   signal->setColor(Eigen::Vector3d(0.1, 0.4, 0.8));
   plot->setDisplayYRangeScale(scale);

   signal->appendPoint(Eigen::Vector2d(time, position));
   plot->update();

Append samples and request a repaint from the GUI thread. For a batch, use
``appendPoints(first, last)``; each iterator value must support ``point[0]`` and
``point[1]``. Sample storage is an STL circular buffer. Eigen supplies the
coordinate transformations and the single-point API.

Adding a duplicate scale, signal, or reference-line name returns ``nullptr``.
Use ``findScale(name)`` to retrieve an existing scale and ``signalMap()`` to
inspect its signals. Returned pointers are borrowed: removing their owning scale
or signal invalidates them.

Buffer and sample operations
----------------------------

``setNumberOfPoints(n)`` sets the capacity of existing and future signals, with a
minimum of three. An individual signal can use ``setSize(n)`` to clear and resize
its buffer, or ``resize(n, trimOlder)`` to retain samples. The default
``trimOlder=true`` preserves the most recent samples when shrinking.

``pointCount()`` reports the number of samples and ``capacity()`` reports storage
capacity. ``pointAt(index)`` and ``setPointAt(index, point)`` use chronological
indices, starting with the oldest sample. Out-of-range access throws
``std::runtime_error``.

For time-series signals with timestamps in seconds, call
``setHistoryDuration(seconds, samplesPerSecond)`` to set capacity from an
expected sample rate. This is an approximate duration when the rate varies;
existing recent samples are preserved. The method returns false for invalid
arguments or a capacity over one million points per signal. It also enables the
history-duration control in the context menu. Call
``setLiveWindowDuration(seconds)`` to show a shorter moving time window while
retaining more history; zero fits all retained data instead.

The live window uses a common X range across scales, so their timestamps must
share a clock and units. Navigation is limited to retained visible signals;
when old samples are overwritten, the view is moved to the available range.

Fitting, visibility and reference lines
---------------------------------------

``setContinuousFitX(true)``, ``setContinuousFitY(true)``, and
``setContinuousExpandY(true)`` control automatic fitting. Fit-Y and expand-Y modes
are mutually exclusive. Expand-Y retains the largest observed range until reset.
Scale methods provide the same controls independently for each scale.

Use ``autoFitX()`` and ``autoFitY()`` for a one-time fit, or ``fitX(min, max)`` and
``fitY(min, max)`` for explicit viewing ranges. Scale methods also provide
``autoFitXY()`` and ``fitXY()``. The optional padding argument leaves space around
the plotted data.

.. code-block:: cpp

   scale->setContinuousFitX(true);
   scale->setContinuousExpandY(true);
   auto *event = scale->addVerticalLine("event");
   event->setX(2.5);
   event->setColor(Eigen::Vector3d(0.5, 0.5, 0.5));
   signal->setVisible(false);

Hidden signals are excluded from automatic data ranges. While ``setPaused(true)``
is in effect a signal keeps displaying the points it had; new samples are still
collected and appear on ``setPaused(false)``. Pausing can be applied to an
individual signal, a scale, or the plot.

``setDisplayYRangeScale(scale)`` selects the scale whose Y limits appear as text.
The selection is stored by name: removing that scale hides the labels, and
recreating its name selects the new scale. Pass ``nullptr`` to disable labels.

Keyboard and mouse
------------------

* **Space** pauses the view; press again to return to live.
* **R** resets continuous Y expansion.
* **Left or middle drag** moves the view horizontally through history and
  vertically through values.
* **Mouse wheel** zooms both axes around the pointer; a live view stays live.
* **Right click** opens fitting, **Pause view**, history, **Return to live**, and
  **Reset view** controls.

Time-series plots with history show the visible time span and LIVE/PAUSED state
in the lower right corner.

Dragging or pausing the view stops following the live view and shows a snapshot
of the data; samples keep being collected and appear on **Return to live**.
The mouse wheel keeps a live view live: it resizes the live window (anchored at
the newest sample) and fixes the Y range. Zooming out stops once all data fits.
**Return to live** resumes following the newest data; a Y range chosen by
zooming is kept. **Reset view** also restores the previous automatic Y fitting
and live window.

Rendering requirements
----------------------

The renderer uses legacy desktop OpenGL commands. It requires a compatible
desktop context and does not support OpenGL ES or an OpenGL core-only context.
This also applies to the 3D and positions widgets in :doc:`geometry`.
Configure the application's ``QSurfaceFormat`` before constructing its widgets
when a platform or application otherwise requests a core profile.
