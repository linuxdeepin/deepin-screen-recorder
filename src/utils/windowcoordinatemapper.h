// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WINDOWCOORDINATEMAPPER_H
#define WINDOWCOORDINATEMAPPER_H

#include <QRect>
#include <QtMath>
#include <cmath>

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
}

#endif
