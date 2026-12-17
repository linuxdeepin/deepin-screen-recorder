// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "selectionoverlaygeometry.h"

#include <QtGlobal>

#include <limits>

namespace Dsr::Screenshot::SelectionOverlayGeometry {

namespace {

QRect normalizedNonEmpty(const QRect &rect)
{
    return rect.normalized();
}

} // namespace

Outline outlineForOutput(const QRect &globalSelection,
                         const QRect &outputGeometry)
{
    Outline outline;
    const QRect selection = normalizedNonEmpty(globalSelection);
    const QRect output = normalizedNonEmpty(outputGeometry);
    if (selection.isEmpty() || output.isEmpty())
        return outline;

    outline.localRect = selection.translated(-output.topLeft())
            .intersected(QRect(QPoint(0, 0), output.size()));
    if (outline.localRect.isEmpty())
        return outline;

    // Keep each output responsible only for the parts of the logical outline
    // that actually lie on it. In particular, a vertical or horizontal output
    // boundary inside the selection must not be painted as an internal edge.
    outline.top = selection.top() >= output.top()
            && selection.top() <= output.bottom();
    outline.bottom = selection.bottom() >= output.top()
            && selection.bottom() <= output.bottom();
    outline.left = selection.left() >= output.left()
            && selection.left() <= output.right();
    outline.right = selection.right() >= output.left()
            && selection.right() <= output.right();
    return outline;
}

QList<QLineF> strokedOutlineForOutput(const QRect &globalSelection,
                                      const QRect &outputGeometry,
                                      qreal strokeWidth)
{
    QList<QLineF> result;
    const Outline outline = outlineForOutput(globalSelection, outputGeometry);
    if (outline.localRect.isEmpty())
        return result;

    const qreal inset = qMax<qreal>(strokeWidth, 1.0) / 2.0;
    const qreal left = outline.localRect.left();
    const qreal top = outline.localRect.top();
    const qreal rightExclusive = outline.localRect.right() + 1.0;
    const qreal bottomExclusive = outline.localRect.bottom() + 1.0;
    const qreal horizontalStart = outline.left ? left + inset : left;
    const qreal horizontalEnd = outline.right ? rightExclusive - inset : rightExclusive;
    const qreal verticalStart = outline.top ? top + inset : top;
    const qreal verticalEnd = outline.bottom ? bottomExclusive - inset : bottomExclusive;

    if (outline.top) {
        result.append(QLineF(horizontalStart, top + inset,
                             horizontalEnd, top + inset));
    }
    if (outline.right) {
        result.append(QLineF(rightExclusive - inset, verticalStart,
                             rightExclusive - inset, verticalEnd));
    }
    if (outline.bottom) {
        result.append(QLineF(horizontalStart, bottomExclusive - inset,
                             horizontalEnd, bottomExclusive - inset));
    }
    if (outline.left) {
        result.append(QLineF(left + inset, verticalStart,
                             left + inset, verticalEnd));
    }
    return result;
}

QList<QLineF> dashedFrameForOutput(const QRect &globalSelection,
                                   const QRect &outputGeometry)
{
    QList<QLineF> result;
    const QRect selection = normalizedNonEmpty(globalSelection);
    const QRect output = normalizedNonEmpty(outputGeometry);
    if (selection.isEmpty() || output.isEmpty())
        return result;

    const Outline outline = outlineForOutput(selection, output);
    if (outline.localRect.isEmpty())
        return result;

    // Match X11 main_window.cpp: the 1 px dashed frame is drawn one pixel
    // outside the capture region and clamped to the output, so a selection
    // touching a screen edge keeps a visible border on that edge.
    const qreal left = qMax(selection.left() - 1, output.left()) - output.left();
    const qreal top = qMax(selection.top() - 1, output.top()) - output.top();
    const qreal right = qMin(selection.right() + 1, output.right()) - output.left();
    const qreal bottom = qMin(selection.bottom() + 1, output.bottom()) - output.top();

    if (outline.top)
        result.append(QLineF(left, top, right, top));
    if (outline.right)
        result.append(QLineF(right, top, right, bottom));
    if (outline.bottom)
        result.append(QLineF(left, bottom, right, bottom));
    if (outline.left)
        result.append(QLineF(left, top, left, bottom));
    return result;
}

QRect snapRegionForOutputs(const QRect &globalRegion,
                           const QList<QRect> &outputGeometries)
{
    const QRect region = normalizedNonEmpty(globalRegion);
    if (region.isEmpty() || outputGeometries.isEmpty())
        return region;

    QRect visibleRegion;
    for (const QRect &geometry : outputGeometries) {
        const QRect output = normalizedNonEmpty(geometry);
        const QRect intersection = region.intersected(output);
        if (intersection.isEmpty())
            continue;
        visibleRegion = visibleRegion.isNull()
                ? intersection
                : visibleRegion.united(intersection);
    }
    return visibleRegion.isNull() ? region : visibleRegion;
}

QList<QPoint> handlesForOutput(const QRect &globalSelection,
                               const QRect &outputGeometry)
{
    QList<QPoint> result;
    const QRect selection = normalizedNonEmpty(globalSelection);
    const QRect output = normalizedNonEmpty(outputGeometry);
    if (selection.isEmpty() || output.isEmpty())
        return result;

    const QPoint center = selection.center();
    const QList<QPoint> globalHandles = {
        selection.topLeft(),
        selection.topRight(),
        selection.bottomLeft(),
        selection.bottomRight(),
        QPoint(center.x(), selection.top()),
        QPoint(selection.right(), center.y()),
        QPoint(center.x(), selection.bottom()),
        QPoint(selection.left(), center.y())
    };
    for (const QPoint &globalHandle : globalHandles) {
        if (output.contains(globalHandle))
            result.append(globalHandle - output.topLeft());
    }
    return result;
}

qint64 selectionIntersectionArea(const QRect &globalSelection,
                                 const QRect &outputGeometry)
{
    const QRect intersection = normalizedNonEmpty(globalSelection)
            .intersected(normalizedNonEmpty(outputGeometry));
    if (intersection.isEmpty())
        return 0;
    return static_cast<qint64>(intersection.width()) * intersection.height();
}

int largestSelectionIntersectionIndex(const QRect &globalSelection,
                                      const QList<QRect> &outputGeometries)
{
    int bestIndex = -1;
    qint64 bestArea = -1;
    for (int index = 0; index < outputGeometries.size(); ++index) {
        const qint64 area = selectionIntersectionArea(globalSelection,
                                                       outputGeometries.at(index));
        if (area > bestArea) {
            bestIndex = index;
            bestArea = area;
        }
    }
    return bestIndex;
}

QRect toolbarRectAvoidingCornerGroup(const QRect &proposedToolbar,
                                     const QRect &selection,
                                     const QRect &cornerGroup,
                                     const QRect &screen,
                                     int gap)
{
    const QRect toolbar = normalizedNonEmpty(proposedToolbar);
    const QRect group = normalizedNonEmpty(cornerGroup);
    if (toolbar.isEmpty() || group.isEmpty() || !toolbar.intersects(group))
        return toolbar;
    if (screen.isEmpty())
        return toolbar;

    const QRect bounds = normalizedNonEmpty(screen);
    const QRect capture = normalizedNonEmpty(selection);
    const int spacing = qMax(0, gap);
    const QSize size = toolbar.size();

    // Try all four sides around the rounded-corner group. The old code only
    // moved the toolbar below the group and clamped it to the screen bottom;
    // for a short bottom-edge selection that pushed the toolbar back into the
    // capture area and left it overlapping the group.
    const QList<QRect> candidates = {
        QRect(QPoint(toolbar.x(), group.top() - size.height() - spacing), size),
        QRect(QPoint(toolbar.x(), group.bottom() + 1 + spacing), size),
        QRect(QPoint(group.left() - size.width() - spacing, toolbar.y()), size),
        QRect(QPoint(group.right() + 1 + spacing, toolbar.y()), size)
    };

    const bool preferAbove = !capture.isEmpty() && toolbar.bottom() < capture.top();
    const bool preferBelow = !capture.isEmpty() && toolbar.top() > capture.bottom();

    constexpr int InsideSelectionPenalty = 1000000;
    constexpr int OppositeSidePenalty = 100000;
    int bestScore = std::numeric_limits<int>::max();
    QRect best;
    for (const QRect &candidate : candidates) {
        if (!bounds.contains(candidate) || candidate.intersects(group))
            continue;

        int score = 0;
        if (!capture.isEmpty() && candidate.intersects(capture))
            score += InsideSelectionPenalty;
        if (preferAbove && candidate.bottom() >= capture.top())
            score += OppositeSidePenalty;
        if (preferBelow && candidate.top() <= capture.bottom())
            score += OppositeSidePenalty;
        score += qAbs(candidate.x() - toolbar.x())
                + qAbs(candidate.y() - toolbar.y());
        if (score < bestScore) {
            bestScore = score;
            best = candidate;
        }
    }
    return best.isValid() ? best : toolbar;
}

} // namespace Dsr::Screenshot::SelectionOverlayGeometry
