// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RECORDINGLAYOUT_H
#define RECORDINGLAYOUT_H

#include <QImage>
#include <QList>
#include <QPainter>

class RecordingLayout
{
public:
    RecordingLayout() = default;

    RecordingLayout(const QList<QRect> &outputs, qreal scale, bool legacyGlobalScale)
    {
        if (legacyGlobalScale || outputs.size() != 2 || scale <= 0
                || outputs[0].isEmpty() || outputs[1].isEmpty()
                || outputs[0].topLeft() == outputs[1].topLeft())
            return;

        const QRect desktop = outputs[0].united(outputs[1]);
        m_size = QSize(int(desktop.width() * scale), int(desktop.height() * scale));
        for (const QRect &output : outputs) {
            const QPoint pos = output.topLeft() - desktop.topLeft();
            // Scale shared edges, not individual widths, so fractional scales cannot split a seam.
            const QPoint start(qRound(pos.x() * scale), qRound(pos.y() * scale));
            const QPoint end(qMin(m_size.width(), qRound((pos.x() + output.width()) * scale)),
                             qMin(m_size.height(), qRound((pos.y() + output.height()) * scale)));
            m_origins.append(output.topLeft());
            m_targets.append(QRect(start, QSize(end.x() - start.x(), end.y() - start.y())));
        }
    }

    bool isActive() const { return !m_targets.isEmpty(); }
    QSize size() const { return m_size; }
    int outputIndex(const QPoint &origin) const { return m_origins.indexOf(origin); }
    QRect target(int index) const { return m_targets.value(index); }

    void draw(QPainter &painter, const QRect &output, const QImage &frame) const
    {
        if (!isActive()) {
            painter.drawImage(output.topLeft(), frame);
            return;
        }
        const QRect rect = target(outputIndex(output.topLeft()));
        if (!rect.isEmpty())
            painter.drawImage(rect, frame);
    }

private:
    QList<QPoint> m_origins;
    QList<QRect> m_targets;
    QSize m_size;
};

#endif
