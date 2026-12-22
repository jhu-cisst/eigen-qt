// SPDX-License-Identifier: MIT

/*

  Author(s):  Anton Deguet
  Created on: 2010-05-05

  (C) Copyright 2010-2026 Johns Hopkins University (JHU), All Rights Reserved.

*/

#include <iostream>

#if defined(_WIN32)
#include <windows.h>
#endif

#if defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

#include <EigenQt/Plot2DOpenGL.h>
#include <EigenQt/detail/Constants.h>
#include <cassert>
#include <cmath>

namespace EigenQt {

Plot2DOpenGL::Plot2DOpenGL() : Plot2D() {}

void Plot2DOpenGL::renderInitialize()
{
    glMatrixMode(GL_MODELVIEW); // set the model view matrix
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST); // disable depth test
    glDisable(GL_LIGHTING);   // disable lighting
    glShadeModel(GL_SMOOTH);  // smooth render
    glClearColor(static_cast<GLclampf>(this->BackgroundColor[0]),
                 static_cast<GLclampf>(this->BackgroundColor[1]),
                 static_cast<GLclampf>(this->BackgroundColor[2]), static_cast<GLclampf>(1.0));
}

void Plot2DOpenGL::renderResize(double width, double height)
{
    const double w = width > 1.0 ? width : 1.0;
    const double h = height > 1.0 ? height : 1.0;
    Viewport = Eigen::Vector2d(w, h);

    for (auto &scale : Scales) {
        scale.second->Viewport.x() = w;
        scale.second->Viewport.y() = h;
    }

    glViewport(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h));
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, w, 0.0, h, -1.0, 1.0);
}

void Plot2DOpenGL::render()
{
    // see if translation and scale need to be updated
    this->continuousUpdate();
    // clear
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, Viewport.x(), 0.0, Viewport.y(), -1.0, 1.0);
    // plot all scales
    for (auto &scale : Scales) {
        this->render(scale.second.get());
    }
}

void Plot2DOpenGL::render(const Plot2D::VerticalLine *line)
{
    if (!line->Visible) {
        return;
    }
    double originX = 0.0;
    for (const auto &scale : Scales) {
        const auto found = scale.second->VerticalLines.find(line->Name);
        if (found != scale.second->VerticalLines.end() && found->second.get() == line) {
            originX = scale.second->ViewingRangeX.x();
            break;
        }
    }
    glColor3d(line->Color.x(), line->Color.y(), line->Color.z());
    glLineWidth(static_cast<GLfloat>(line->LineWidth));
    glBegin(GL_LINE_STRIP);
    glVertex2d(line->X - originX, this->Viewport.y());
    glVertex2d(line->X - originX, 0);
    glEnd();
}

void Plot2DOpenGL::render(const Plot2D::Signal *signal)
{
    if (!signal->Visible || signal->Empty) {
        return;
    }

    glColor3d(signal->Color.x(), signal->Color.y(), signal->Color.z());
    glLineWidth(static_cast<GLfloat>(signal->LineWidth));
    const auto *scale = signal->Parent;
    const Eigen::Vector2d origin = scale
        ? Eigen::Vector2d(scale->ViewingRangeX.x(), scale->ViewingRangeY.x())
        : Eigen::Vector2d::Zero().eval();
    const size_t count = signal->pointCount();
    // Reuse storage between draws without changing the public class layout.
    thread_local std::vector<std::array<double, 2>> vertices;
    vertices.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const auto &point = signal->data[(signal->IndexFirst + i) % signal->data.size()];
        vertices[i] = {point[0] - origin.x(), point[1] - origin.y()};
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_DOUBLE, 0, vertices.front().data());
    glDrawArrays(GL_LINE_STRIP, 0, static_cast<GLsizei>(count));
    glDisableClientState(GL_VERTEX_ARRAY);
}

void Plot2DOpenGL::render(const Plot2D::Scale *scale)
{
    // Fixed-function implementations can transform even GL_DOUBLE vertices
    // using floats. Subtract the scale origin on the CPU before submission so
    // large timestamps and offsets do not quantize the plotted coordinates.
    const Eigen::Vector2d origin(scale->ViewingRangeX.x(), scale->ViewingRangeY.x());
    const Eigen::Vector2d offset = scale->Translation + origin.cwiseProduct(scale->ScaleValue);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslated(offset.x(), offset.y(), 0.0);
    glScaled(scale->ScaleValue.x(), scale->ScaleValue.y(), 1.0);

    // signals
    {
        const Plot2D::Scale::SignalsType::const_iterator end = scale->Signals.end();
        Plot2D::Scale::SignalsType::const_iterator iter = scale->Signals.begin();
        for (; iter != end; ++iter) {
            render(iter->second.get());
        }
    }

    // lines
    {
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslated(offset.x(), 0.0, 0.0);
        glScaled(scale->ScaleValue.x(), 1.0, 1.0);
        const Plot2D::Scale::VerticalLinesType::const_iterator end = scale->VerticalLines.end();
        Plot2D::Scale::VerticalLinesType::const_iterator iter = scale->VerticalLines.begin();
        for (; iter != end; ++iter) {
            render(iter->second.get());
        }
    }
}

} // namespace EigenQt
