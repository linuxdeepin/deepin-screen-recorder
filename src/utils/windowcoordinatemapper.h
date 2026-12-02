// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WINDOWCOORDINATEMAPPER_H
#define WINDOWCOORDINATEMAPPER_H

#include <QList>
#include <QRect>
#include <QtMath>
#include <cmath>
#include <limits>

namespace WindowCoordinateMapper {
// Single-screen snapshot: 1 means already logical, dpr means confirmed physical,
// and 0 means unverified. A DPR/geometry mismatch must not trigger conversion.
inline qreal physicalScale(const QRect &desktop, const QRect &screen, qreal dpr)
{
    if (!desktop.isValid() || !screen.isValid() || !std::isfinite(dpr) || dpr <= 0)
        return 0;
    if (desktop == screen)
        return 1;
    const QRect physical(qRound(screen.x() * dpr), qRound(screen.y() * dpr),
                         qRound(screen.width() * dpr), qRound(screen.height() * dpr));
    return desktop == physical ? dpr : 0;
}

// Only confirmed physical coordinates are converted; 0/1 or invalid input keeps
// the original rectangle. Round exclusive edges to preserve shared boundaries.
inline QRect toLogical(const QRect &rect, qreal scale)
{
    if (!rect.isValid() || !std::isfinite(scale) || scale <= 0 || scale == 1)
        return rect;
    const int x = qRound(rect.x() / scale), y = qRound(rect.y() / scale);
    return QRect(x, y, qRound((qreal(rect.x()) + rect.width()) / scale) - x,
                 qRound((qreal(rect.y()) + rect.height()) / scale) - y);
}

struct Screen {
    QRect logical;
    qreal dpr;
};

struct Mapping {
    QRect source;
    QRect logical;
    qreal scale;
};

// Multi-output only. desktops must contain *all* non-minimized desktop anchors
// from the same snapshot. Return a bijection in Qt screen order, or no mappings.
inline QList<Mapping> calibrate(const QList<Screen> &screens, const QList<QRect> &desktops)
{
    if (screens.size() < 2 || desktops.size() != screens.size())
        return {};

    QList<Mapping> result;
    for (const Screen &screen : screens) {
        if (!screen.logical.isValid() || !std::isfinite(screen.dpr) || screen.dpr <= 0)
            return {};

        // Both inputs describe the already-rotated geometry. Scale the size,
        // never the global origin; swapping width/height would be a guess.
        const QRect *source = nullptr;
        for (const QRect &desktop : desktops) {
            if (desktop.topLeft() != screen.logical.topLeft())
                continue;
            if (source || !desktop.isValid()) // ambiguous anchor or invalid output
                return {};
            source = &desktop;
        }
        if (!source)
            return {};

        qreal scale = 1;
        if (*source != screen.logical) {
            const qreal w = screen.logical.width() * screen.dpr;
            const qreal h = screen.logical.height() * screen.dpr;
            const qreal limit = qreal(std::numeric_limits<int>::max()) + 0.5;
            if (w >= limit || h >= limit || qRound(w) != source->width() || qRound(h) != source->height())
                return {};
            scale = screen.dpr;
        }
        // Mirror/overlap makes ownership ambiguous in at least one coordinate
        // space. This also precludes reusing an anchor for a second Qt screen.
        for (const Mapping &previous : qAsConst(result)) {
            if (source->intersects(previous.source) || screen.logical.intersects(previous.logical))
                return {};
        }
        result.append({*source, screen.logical, scale});
    }
    return result;
}

// All positions are local to the screenshot overlay, including the output bounds.
inline QRect toolbarOutput(const QList<QRect> &outputs, const QPoint &candidate, const QPoint &selectionOrigin)
{
    QRect fallback;
    for (const QRect &output : outputs) {
        if (output.contains(candidate))
            return output;
        if (output.contains(selectionOrigin))
            fallback = output;
    }
    return fallback;
}

// Only pass mappings returned by calibrate(). Return visible fragments in Qt
// global logical coordinates. Gaps are not part of the window's hit region.
inline QList<QRect> toLogicalPieces(const QRect &rect, const QList<Mapping> &mappings)
{
    QList<QRect> pieces;
    if (!rect.isValid())
        return pieces;
    for (const Mapping &map : mappings) {
        const QRect clip = rect.intersected(map.source);
        if (clip.isEmpty())
            continue;
        const auto edge = [&map](int offset, int sourceExtent, int logicalExtent) {
            // A rounded physical size still represents the entire logical output.
            return offset == sourceExtent ? logicalExtent : qRound(offset / map.scale);
        };
        const int x = clip.x() - map.source.x(), y = clip.y() - map.source.y();
        const int left = edge(x, map.source.width(), map.logical.width());
        const int top = edge(y, map.source.height(), map.logical.height());
        const int right = edge(x + clip.width(), map.source.width(), map.logical.width());
        const int bottom = edge(y + clip.height(), map.source.height(), map.logical.height());
        if (left < right && top < bottom)
            pieces.append(QRect(map.logical.x() + left, map.logical.y() + top, right - left, bottom - top));
    }
    return pieces;
}
}

#endif
