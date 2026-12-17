// Copyright (C) 2020-2026 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolbar.h"
#include "normalizedfloatingblur.h"
#include "toolbarhost.h"
#include "../utils/baseutils.h"
#include "../utils/saveutils.h"
#include "../utils.h"
#include "../utils/configsettings.h"
#include "../accessibility/acTextDefine.h"
#include "../main_window.h"
#include "../utils/log.h"

#include <DIconButton>

#include <QPainter>
#include <QDebug>
#include <QApplication>
#include <QCursor>
#include <QGraphicsDropShadowEffect>
#include <QTimer>
#include <QSettings>
#include <QBitmap>
#include <QStyle>

#include <dgraphicsgloweffect.h>

DWIDGET_USE_NAMESPACE

namespace {
const int TOOLBAR_HEIGHT = 68;
const int TOOLBAR_WIDTH = 425;
}

ToolBarWidget::ToolBarWidget(ToolBarHost *host, DWidget *parent, bool hideToolBar)
    : DFloatingWidget(parent)
    , m_hideToolBar(hideToolBar)
    , m_host(host)
{
    Q_ASSERT(host);
    qCDebug(dsrApp) << "ToolBarWidget constructor called.";
    setBlurBackgroundEnabled(true);
    blurBackground()->setRadius(30);
    blurBackground()->setMode(DBlurEffectWidget::GaussianBlur);
    blurBackground()->setBlurEnabled(true);
    blurBackground()->setBlendMode(DBlurEffectWidget::InWidgetBlend);

    if (Utils::themeType == 1) {
        blurBackground()->setMaskColor(QColor(0xF7, 0xF7, 0xF7, 153));
    } else {
        blurBackground()->setMaskColor(QColor(0, 0, 0, 76));
    }
    Dsr::Widgets::installNormalizedFloatingBlur(this);

    m_hSeparatorLine = new DLabel(this);
    m_hSeparatorLine->setObjectName("HorSeparatorLine");
    m_hSeparatorLine->setFixedHeight(1);
    m_subTool = new SubToolWidget(host, this);
    // 关闭按钮
    m_closeButton = new ToolButton(this);
    m_closeButton->setObjectName("CloseButton");
    m_closeButton->setAccessibleName("CloseButton");
    m_closeButton->setCheckable(false);
    m_confirmButton = new ToolButton(this);
    m_confirmButton->setObjectName("ConfirmButton");
    m_confirmButton->setAccessibleName("ConfirmButton");
    m_confirmButton->setCheckable(false);

    m_closeButton->setIconSize(QSize(36, 36));
    m_confirmButton->setIconSize(QSize(36, 36));
    m_closeButton->setFixedSize(QSize(36, 36));
    m_confirmButton->setFixedSize(QSize(36, 36));
    m_closeButton->setIcon(QIcon::fromTheme("close"));
    m_confirmButton->setIcon(QIcon::fromTheme("confirm"));

    m_subTool->installTipHint(m_closeButton, tr("Close (Esc)"));
    m_subTool->installTipHint(m_confirmButton, tr("Copy to clipboard (Enter)"));

    Utils::setAccessibility(m_closeButton, AC_TOOLBARWIDGET_CLOSE_BUTTON_TOOL);
    Utils::setAccessibility(m_confirmButton, AC_TOOLBARWIDGET_CLOSE_BUTTON_TOOL);

    if (false)
        m_subTool->setVisible(false);

    setFixedHeight(TOOLBAR_HEIGHT);
    if (Utils::is3rdInterfaceStart) {
        qCDebug(dsrApp) << "Setting minimum width for 3rd interface mode";
        m_subTool->setMinimumWidth(TOOLBAR_WIDTH - 160);
    }
    qCWarning(dsrApp)<<"hideToolBar"<<m_hideToolBar;
    if (m_hideToolBar)
        m_subTool->hide();

    QHBoxLayout *hLayout = new QHBoxLayout();
    hLayout->setContentsMargins(0, 0, 0, 0);
    hLayout->setSpacing(0);
    hLayout->addWidget(m_subTool, 0, Qt::AlignCenter);
    hLayout->addSpacing(6);
    hLayout->addWidget(m_closeButton, 0, Qt::AlignCenter);
    hLayout->addWidget(m_confirmButton, 0, Qt::AlignCenter);
    hLayout->addSpacing(10);
    setLayout(hLayout);

    connect(m_confirmButton, &ToolButton::clicked, host, &ToolBarHost::confirm);
    connect(m_closeButton, &ToolButton::clicked, this, [this, host]() {
        host->close(m_hideToolBar);
    });
    connect(m_subTool, &SubToolWidget::changeShotToolFunc,
            this, &ToolBarWidget::changeShotToolEvent);
    connect(m_subTool, &SubToolWidget::keyBoardButtonClicked,
            host, &ToolBarHost::keyboardToggled);
    connect(m_subTool, &SubToolWidget::mouseBoardButtonClicked,
            host, &ToolBarHost::mouseToggled);
    connect(m_subTool, &SubToolWidget::shotOptionMenuShown,
            host, &ToolBarHost::optionMenuShown);
    connect(m_subTool, &SubToolWidget::cameraActionChecked,
            host, &ToolBarHost::cameraToggled);
}

void ToolBarWidget::setScrollShotDisabled(const bool state)
{
    qCDebug(dsrApp) << "ToolBarWidget::setScrollShotDisabled called with state:" << state;
    m_subTool->setScrollShotDisabled(state);
}

void ToolBarWidget::setPinScreenshotsEnable(const bool &state)
{
    qCDebug(dsrApp) << "ToolBarWidget::setPinScreenshotsEnable called with state:" << state;
    m_subTool->setPinScreenshotsEnable(state);

}

void ToolBarWidget::setOcrScreenshotsEnable(const bool &state)
{
    qCDebug(dsrApp) << "ToolBarWidget::setOcrScreenshotsEnable called with state:" << state;
    m_subTool->setOcrScreenshotEnable(state);
}

void ToolBarWidget::setTableScreenshotsEnable(const bool &state)
{
    qCDebug(dsrApp) << "ToolBarWidget::setTableScreenshotsEnable called with state:" << state;
    m_subTool->setTableScreenshotEnable(state);
}

void ToolBarWidget::setRecordingActive(bool active)
{
    if (active)
        m_subTool->switchContent(QStringLiteral("record"));
    m_subTool->setRecordingActive(active);

    if (active) {
        m_confirmButton->setIcon(QIcon::fromTheme(
                QStringLiteral("screen-recording"),
                QIcon::fromTheme(
                        QStringLiteral("media-playback-stop"),
                        QApplication::style()->standardIcon(QStyle::SP_MediaStop))));
        m_confirmButton->setAccessibleName(QStringLiteral("RecordingStopButton"));
        m_subTool->installTipHint(m_confirmButton, tr("Stop recording"));
    } else {
        m_confirmButton->setIcon(QIcon::fromTheme(QStringLiteral("confirm")));
        m_confirmButton->setAccessibleName(QStringLiteral("ConfirmButton"));
        m_subTool->installTipHint(m_confirmButton, tr("Copy to clipboard (Enter)"));
    }
    updateGeometry();
    adjustSize();
}

void ToolBarWidget::setScrollActive(bool active)
{
    if (active) {
        m_subTool->switchContent(QStringLiteral("scroll"));
    } else {
        m_subTool->switchContent(QStringLiteral("shot"));
    }

    // Match X11: the scroll toolbar keeps the normal confirm action. Enter
    // copies the stitched image to the clipboard; Ctrl+S stays on Save.
    m_confirmButton->setIcon(QIcon::fromTheme(QStringLiteral("confirm")));
    m_confirmButton->setAccessibleName(QStringLiteral("ConfirmButton"));
    m_subTool->installTipHint(m_confirmButton, tr("Copy to clipboard (Enter)"));
    updateGeometry();
    adjustSize();
}

void ToolBarWidget::setButEnableOnLockScreen(const bool &state)
{
    qCDebug(dsrApp) << "ToolBarWidget::setButEnableOnLockScreen called with state:" << state;
    m_subTool->setButEnableOnLockScreen(state);
}

int ToolBarWidget::getFuncSubToolX(QString &func)
{
    qCDebug(dsrApp) << "ToolBarWidget::getFuncSubToolX called for function:" << func;
    return m_subTool->getFuncSubToolX(func);
}


QRect ToolBarWidget::getAiButtonGlobalRect() const
{
    return m_subTool->getAiButtonGlobalRect();
}

QPoint ToolBarWidget::getAiButtonGlobalCenter() const
{
    return m_subTool->getAiButtonGlobalCenter();
}

void ToolBarWidget::setHideToolbar(bool hidetoolbar)
{
    m_hideToolBar = hidetoolbar;
}

void ToolBarWidget::setRecordLaunchFromMain(const unsigned int funType)
{
    qCDebug(dsrApp) << "ToolBarWidget::setRecordLaunchFromMain called with function type:" << funType;
    m_subTool->setRecordLaunchMode(funType);

}

void ToolBarWidget::setRecordButtonDisable()
{
    qCDebug(dsrApp) << "ToolBarWidget::setRecordButtonDisable called.";
    m_subTool->setRecordButtonDisable();
}

void ToolBarWidget::setVideoInitFromMain()
{
    qCDebug(dsrApp) << "ToolBarWidget::setVideoInitFromMain called.";
    m_subTool->setVideoButtonInitFromSub();
}

void ToolBarWidget::shapeClickedFromBar(QString shape)
{
    qCDebug(dsrApp) << "ToolBarWidget::shapeClickedFromBar called with shape:" << shape;
    m_subTool->shapeClickedFromWidget(shape);
}

void ToolBarWidget::setCameraDeviceEnable(bool status)
{
    qCDebug(dsrApp) << "ToolBarWidget::setCameraDeviceEnable called with status:" << status;
    m_subTool->setCameraDeviceEnable(status);
}

void ToolBarWidget::clearShotToolSelection()
{
    if (m_subTool) {
        m_subTool->clearShotToolSelection();
    }
}

void ToolBarWidget::changeShotToolEvent(const QString &func)
{
    if (!m_confirmButton || !m_subTool)
        return;

    qCWarning(dsrApp) << "===============func=============================" << func;
    if (func == "record")
        m_subTool->installTipHint(m_confirmButton, tr("OK (Enter)"));
    else if (func == "shot")
        m_subTool->installTipHint(m_confirmButton, tr("Copy to clipboard (Enter)"));
    // 空 func 表示再次点击当前工具，必须继续传给宿主以收起二级工具栏。
    m_host->toolChanged(func);
}
/*
void ToolBarWidget::setExpand(bool expand, QString shapeType)
{
    Q_UNUSED(expand);
//    m_subToolbar->switchContent(shapeType);
    m_subTool->switchContent(shapeType);
//    emit expandChanged(expand, shapeType);

//    if (expand) {
//        m_expanded = true;
//        setFixedSize(TOOLBAR_WIDGET_SIZE.width(),
//                                 TOOLBAR_WIDGET_SIZE.height()*2+1);
//        m_hSeparatorLine->show();
//        m_subToolbar->show();
//    }
    emit changeFunctionSignal(shapeType);
    update();
}
*/

QRect ToolBarWidget::getShotOptionRect(){
    qCDebug(dsrApp) << "ToolBarWidget::getShotOptionRect called.";
   return m_subTool->getShotOptionRect();
}

ToolBarWidget::~ToolBarWidget() {
    qCDebug(dsrApp) << "ToolBarWidget destructor called.";
}


ToolBar::ToolBar(DWidget *parent)
    : DLabel(parent)
{
    //setAttribute(Qt::WA_TranslucentBackground);
    //setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
    m_toolbarWidget = nullptr;
}

void ToolBar::paintEvent(QPaintEvent *e)
{
    DLabel::paintEvent(e);
}

QRect ToolBar::getInnerWidgetRect() const
{
    if (!m_toolbarWidget)
        return rect();
    // 返回 ToolBarWidget 的 contentsRect 在 ToolBar 坐标系下的位置
    QRect cr = m_toolbarWidget->contentsRect();
    return QRect(m_toolbarWidget->mapTo(const_cast<ToolBar *>(this), cr.topLeft()), cr.size());
}

#if (QT_VERSION_MAJOR == 5)
void ToolBar::enterEvent(QEvent *e)
{
    //    qApp->setOverrideCursor(Qt::ArrowCursor);
    QApplication::setOverrideCursor(Qt::OpenHandCursor);
    DLabel::enterEvent(e);
}
#elif (QT_VERSION_MAJOR == 6)
void ToolBar::enterEvent(QEnterEvent *e)
{
    //    qApp->setOverrideCursor(Qt::ArrowCursor);
    QApplication::setOverrideCursor(Qt::OpenHandCursor);
    DLabel::enterEvent(e);
}
#endif

void ToolBar::leaveEvent(QEvent *e)
{
    QApplication::restoreOverrideCursor();
    DLabel::leaveEvent(e);
}

bool ToolBar::eventFilter(QObject *obj, QEvent *event)
{
    return DLabel::eventFilter(obj, event);
}

void ToolBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        QApplication::setOverrideCursor(Qt::ClosedHandCursor);
        m_isPress = true;
        //获得鼠标的初始位置
        m_mouseStartPoint = event->globalPos();
        //获得窗口的初始位置
        m_windowStartPoint = this->frameGeometry().topLeft();
        if (m_host)
            m_host->sideBarStartPressPoint();
    }

}

void ToolBar::mouseMoveEvent(QMouseEvent *event)
{
    //判断是否在拖拽移动
    if (m_isPress) {
        m_isDrag = true;
        //获得鼠标移动的距离
        QPoint move_distance = event->globalPos() - m_mouseStartPoint;
        //改变窗口的位置
//        this->move(m_windowStartPoint + move_distance);
        if (!m_host || !m_host->moveToolBars(m_windowStartPoint, move_distance))
            move(m_windowStartPoint + move_distance);
    }
}

void ToolBar::mouseReleaseEvent(QMouseEvent *event)
{
    //放下左键即停止移动
    if (event->button() == Qt::LeftButton) {
        m_isPress = false;
        m_isDrag = false;
        QApplication::setOverrideCursor(Qt::OpenHandCursor);
    }
}

void ToolBar::clearShotToolSelection()
{
    if (m_toolbarWidget) {
        m_toolbarWidget->clearShotToolSelection();
    }
}

void ToolBar::setScrollShotDisabled(const bool state)
{
    if (!m_toolbarWidget) {
        return;
    }
    m_toolbarWidget->setScrollShotDisabled(state);
}

void ToolBar::setPinScreenshotsEnable(const bool &state)
{
    if (m_toolbarWidget)
        m_toolbarWidget->setPinScreenshotsEnable(state);
}

void ToolBar::setOcrScreenshotsEnable(const bool &state)
{
    if (m_toolbarWidget)
        m_toolbarWidget->setOcrScreenshotsEnable(state);
}

void ToolBar::setTableScreenshotsEnable(const bool &state)
{
    if (m_toolbarWidget) {
        m_toolbarWidget->setTableScreenshotsEnable(state);
    }
}

void ToolBar::setRecordingActive(bool active)
{
    if (m_toolbarWidget)
        m_toolbarWidget->setRecordingActive(active);
}

void ToolBar::setScrollActive(bool active)
{
    if (m_toolbarWidget)
        m_toolbarWidget->setScrollActive(active);
}

void ToolBar::setButEnableOnLockScreen(const bool &state)
{
    if (m_toolbarWidget)
        m_toolbarWidget->setButEnableOnLockScreen(state);
}

int ToolBar::getFuncSubToolX(QString &func)
{
    return m_toolbarWidget ? m_toolbarWidget->getFuncSubToolX(func) : 0;
}


QRect ToolBar::getAiButtonGlobalRect() const
{
    return m_toolbarWidget ? m_toolbarWidget->getAiButtonGlobalRect() : QRect();
}

QPoint ToolBar::getAiButtonGlobalCenter() const
{
    return m_toolbarWidget ? m_toolbarWidget->getAiButtonGlobalCenter() : QPoint();
}

bool ToolBar::isDraged()
{
    return m_isDrag;
}

bool ToolBar::isPressed()
{
    return m_isPress;
}

void ToolBar::showAt(QPoint pos)
{
    if (!isVisible())
        this->show();

    move(pos.x(), pos.y());
}


void ToolBar::currentFunctionMode(QString shapeType)
{       
    qCDebug(dsrApp) << "Setting current function mode:" << shapeType;
    DPalette pa;
    update();
    emit currentFunctionToMain(shapeType);
}

void ToolBar::initToolBar(MainWindow *pmainWindow, bool hideToolbar)
{
    m_host = new MainWindowToolBarHost(pmainWindow, this);
    m_host->setParent(this);
    initToolBar(m_host, hideToolbar);
}

void ToolBar::initToolBar(ToolBarHost *host, bool hideToolbar)
{
    m_host = host;
    setFixedHeight(TOOLBAR_HEIGHT);

    m_toolbarWidget = new ToolBarWidget(host, this, hideToolbar);
    QHBoxLayout *vLayout = new QHBoxLayout();
    vLayout->setSizeConstraint(QLayout::SetFixedSize);
    vLayout->setContentsMargins(0, 0, 0, 0);
    vLayout->addStretch();
    vLayout->addWidget(m_toolbarWidget);
    vLayout->addStretch();
    setLayout(vLayout);
    update();

    connect(m_toolbarWidget, &ToolBarWidget::changeFunctionSignal, this, &ToolBar::currentFunctionMode);
}

void ToolBar::showWidget(){
    if(m_toolbarWidget)
        m_toolbarWidget->show();
}

void ToolBar::hideWidget(){
    if(m_toolbarWidget)
        m_toolbarWidget->hide();
}

void ToolBar::setRecordButtonDisable()
{
    if (m_toolbarWidget)
        m_toolbarWidget->setRecordButtonDisable();
}

void ToolBar::setRecordLaunchMode(const unsigned int funType)
{
    qCDebug(dsrApp) << "Setting record launch mode:" << funType;
    if (m_toolbarWidget)
        m_toolbarWidget->setRecordLaunchFromMain(funType);
}

void ToolBar::setVideoButtonInit()
{
    if (m_toolbarWidget)
        m_toolbarWidget->setVideoInitFromMain();
}

void ToolBar::shapeClickedFromMain(QString shape)
{
    // 在工具栏显示之前，触发MainWindow::initShortcut()中的快捷键
    // R O L P T
    // 导致button没有初始化就执行click，导致崩溃。
    if (m_toolbarWidget) {
        m_toolbarWidget->shapeClickedFromBar(shape);
    }
}


void ToolBar::setCameraDeviceEnable(bool status)
{
    qCDebug(dsrApp) << "Setting camera device enable:" << status;
    if (m_toolbarWidget)
        m_toolbarWidget->setCameraDeviceEnable(status);
}

QRect ToolBar::getShotOptionRect(){
   return m_toolbarWidget ? m_toolbarWidget->getShotOptionRect() : QRect();
}
ToolBar::~ToolBar()
{
}
