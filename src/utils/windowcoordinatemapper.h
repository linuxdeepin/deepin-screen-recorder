// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WINDOWCOORDINATEMAPPER_H
#define WINDOWCOORDINATEMAPPER_H

#include <QMap>
#include <QRect>
#include <QString>
#include <QtMath>
#include <cmath>

namespace WindowCoordinateMapper {
// Legacy XSettings uses ALL; named outputs use independent scaling even at equal factors.
inline bool hasLegacyGlobalScale(const QMap<QString, double> &factors)
{
    return factors.size() == 1 && factors.value(QStringLiteral("ALL")) > 1.0;
}
// In ALL mode Qt keeps native output origins but reports sizes in logical units.
inline QRect legacyNativeOutput(const QRect &geometry, qreal scale)
{
    return QRect(geometry.topLeft(), QSize(int(geometry.width() * scale), int(geometry.height() * scale)));
}

inline QPoint legacyCursor(const QPoint &pos, const QPoint &screenOrigin, const QPoint &desktopOrigin, qreal scale)
{
    return pos - screenOrigin + (screenOrigin - desktopOrigin) / scale;
}

// The selection is already image-local; map half-open edges and keep the final pixel.
inline QRect legacyImageRect(const QRect &region, const QSize &frameSize, qreal scale)
{
    const QRect desktop(QPoint(), frameSize / scale);
    const QRect clipped = region.intersected(desktop);
    if (clipped.isEmpty())
        return {};
    const QPoint start = clipped.topLeft() * scale;
    const QPoint end = clipped.bottomRight() + QPoint(1, 1);
    const int right = end.x() == desktop.width() ? frameSize.width() : qRound(end.x() * scale);
    const int bottom = end.y() == desktop.height() ? frameSize.height() : qRound(end.y() * scale);
    return QRect(start, QSize(right - start.x(), bottom - start.y()));
}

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
