// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WINDOWSCREENMAPPER_H
#define WINDOWSCREENMAPPER_H

#include <QList>
#include <QRect>
#include <QtMath>
#include <cmath>

namespace WindowScreenMapper {
struct Screen {
    QRect logical;
    qreal dpr;
};
struct Mapping {
    QRect source;
    QRect logical;
    qreal scale;
};

// Each screen needs exactly one full-desktop anchor from the same snapshot.
inline QList<Mapping> calibrate(const QList<Screen> &screens, const QList<QRect> &desktops)
{
    QList<Mapping> result;
    QList<int> used;
    for (const Screen &screen : screens) {
        if (!screen.logical.isValid() || !std::isfinite(screen.dpr) || screen.dpr <= 0)
            return {};
        const QRect physical(screen.logical.topLeft(),
                             QSize(qRound(screen.logical.width() * screen.dpr),
                                   qRound(screen.logical.height() * screen.dpr)));
        int match = -1;
        for (int i = 0; i < desktops.size(); ++i) {
            if (desktops[i] != screen.logical && desktops[i] != physical)
                continue;
            if (match >= 0 || used.contains(i))
                return {};
            match = i;
        }
        if (match < 0)
            return {};
        used << match;
        result << Mapping{desktops[match], screen.logical,
                          desktops[match] == screen.logical ? qreal(1) : screen.dpr};
    }
    for (int i = 0; i < result.size(); ++i)
        for (int j = i + 1; j < result.size(); ++j)
            if (result[i].source.intersects(result[j].source))
                return {};
    return result;
}

// A spanning window is accepted only when all intersected outputs share one affine map.
inline QRect toLogical(const QRect &rect, const QList<Mapping> &mappings)
{
    if (!rect.isValid())
        return {};
    const Mapping *selected = nullptr;
    for (const Mapping &mapping : mappings) {
        if (!mapping.source.intersects(rect))
            continue;
        if (!std::isfinite(mapping.scale) || mapping.scale <= 0)
            return {};
        if (selected) {
            const qreal dx = mapping.logical.x() - mapping.source.x() / mapping.scale;
            const qreal dy = mapping.logical.y() - mapping.source.y() / mapping.scale;
            const qreal sx = selected->logical.x() - selected->source.x() / selected->scale;
            const qreal sy = selected->logical.y() - selected->source.y() / selected->scale;
            if (!qFuzzyCompare(mapping.scale, selected->scale)
                    || qAbs(dx - sx) > 0.001 || qAbs(dy - sy) > 0.001)
                return {};
        }
        selected = &mapping;
    }
    if (!selected)
        return {};
    const qreal scale = selected->scale;
    const qreal dx = selected->logical.x() - selected->source.x() / scale;
    const qreal dy = selected->logical.y() - selected->source.y() / scale;
    const int left = qRound(rect.x() / scale + dx);
    const int top = qRound(rect.y() / scale + dy);
    return QRect(left, top, qRound((qreal(rect.x()) + rect.width()) / scale + dx) - left,
                 qRound((qreal(rect.y()) + rect.height()) / scale + dy) - top);
}
}

#endif
