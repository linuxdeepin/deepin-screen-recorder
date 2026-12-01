// Copyright (C) 2020 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SLIDER_H
#define SLIDER_H

#include <DSlider>
#include <DWidget>

#include <QApplication>

DWIDGET_USE_NAMESPACE

class Slider : public DSlider
{
    Q_OBJECT
public:
    explicit Slider(DWidget *parent = 0)
    {
    }
    explicit Slider(Qt::Orientation orientation = Qt::Horizontal, QWidget *parent = nullptr)
        : DSlider(orientation, parent)
    {
    }

    ~Slider() override
    {
        restoreSafeCursor();
    }

protected:
    void enterEvent(QEnterEvent *e) override
    {
        // Never retain a pointer into QApplication's override-cursor stack:
        // sibling widgets can replace or clear it while the slider is hovered.
        if (!m_cursorOverridden && qApp) {
            qApp->setOverrideCursor(Qt::ArrowCursor);
            m_cursorOverridden = true;
        }
        DSlider::enterEvent(e);
    }

    void leaveEvent(QEvent *e) override
    {
        restoreSafeCursor();
        DSlider::leaveEvent(e);
    }

private:
    void restoreSafeCursor()
    {
        if (m_cursorOverridden && qApp) {
            qApp->restoreOverrideCursor();
            m_cursorOverridden = false;
        }
    }

    bool m_isMousePress = false;
    bool m_cursorOverridden = false;
};
#endif // SLIDER_H
