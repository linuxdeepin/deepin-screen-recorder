// Copyright (C) 2020 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef UTILS_H
#define UTILS_H
//#include <dwindowmanager.h>
#include <DPushButton>
#include <DImageButton>

#include <QObject>
#include <QPainter>
#include <QAction>
#include <QString>
#include <QList>
#include <QScreen>

DWIDGET_USE_NAMESPACE
DCORE_USE_NAMESPACE

class Utils : public QObject
{
    Q_OBJECT
public:
    struct ScreenInfo {
        int x;          // 逻辑坐标（QScreen::geometry().x()）
        int y;          // 逻辑坐标（QScreen::geometry().y()）
        int width;      // 逻辑坐标（QScreen::geometry().width()）
        int height;     // 逻辑坐标（QScreen::geometry().height()）
        QString name;
        /**
         * @brief 该屏自身的缩放比。需要物理尺寸时按 width*scaleFactor / height*scaleFactor 换算。
         *        多屏混缩放（如内屏 150% + 外屏 100%）时各屏不同。
         */
        qreal scaleFactor = 1.0;
        ~ScreenInfo() {}
        QString toString()
        {
            return QString("ScreenName: %1 ,width: %2 ,height: %3 ,x: %4 ,y: %5 ,scaleFactor: %6").arg(name).arg(width).arg(height).arg(x).arg(y).arg(scaleFactor);
        }
    };
public:
    static QSize getRenderSize(int fontSize, QString string);
    static QString getQrcPath(QString imageName);
//    static void blurRect(DWindowManager *windowManager, int widgetId, QRectF rect);
//    static void blurRects(DWindowManager *windowManager, int widgetId, QList<QRectF> rects);
//    static void clearBlur(DWindowManager *windowManager, int widgetId);
    static void drawTooltipBackground(QPainter &painter, QRect rect, QString textColor, qreal opacity = 0.4);
    static void drawTooltipText(QPainter &painter, QString text, QString textColor, int textSize, QRectF rect);
    static void passInputEvent(int wid);
    static void setFontSize(QPainter &painter, int textSize);
//    static void warnNoComposite();
//    static void notSupportWarn();
//    static QString getRecordingSaveDirectory();
    static void setAccessibility(DPushButton *button, const QString name);
    static void setAccessibility(DImageButton *button, const QString name);
    static void setAccessibility(QAction *action, const QString name);
    static bool is3rdInterfaceStart;
    static bool isTabletEnvironment;
    static bool isWaylandMode;
    /**
     * @brief 本机是否存在ffmpeg相关库 true:存在 false:不存在
     */
    static bool isFFmpegEnv;
    static bool isRootUser;
    static int themeType;
    /**
     * @brief specialRecordingScreenMode
     * -1:表示dconfig识别出现异常
     * 0:表示不启用特殊录屏模式
     * >0:表示启用特殊录屏模式
     */
    static int specialRecordingScreenMode;
    /**
     * @brief waylandFrameInterpolation
     * 0:表示不启用Wayland插帧
     * 1:表示启用Wayland插帧
     */
    static int waylandFrameInterpolation;
    /**
     * @brief ffmpegFilterString
     * FFmpeg滤镜字符串，用于视频处理
     */
    static QString ffmpegFilterString;
    /**
     * @brief 不支持截图录屏时的警告
     */
    static void notSupportWarn();


    /**
     * @brief 传入屏幕上理论未经缩放的点，获取缩放后实际的点
     * @param 理论未经缩放的点
     * @return 缩放后实际的点
     */
    static QPoint getPosWithScreen(QPoint pos);

    /**
     * @brief 获取主屏的缩放比例（优先会话 DBus，失败回落 QScreen::devicePixelRatio()）
     * @return qreal 主屏缩放比例
     */
    static qreal devicePixelRatioF();

    /**
     * @brief 获取指定屏幕自身的缩放比例
     *        多屏混缩放（各屏缩放比不一致）时，坐标换算必须用所在屏自己的
     *        缩放比，不能统一用主屏的 devicePixelRatioF()
     *        优先级与会话 DBus 与 devicePixelRatioF() 一致，仅按屏名取各自的值
     * @param screen 目标屏幕，nullptr 时返回 1.0
     * @return qreal 该屏幕的缩放比例
     */
    static qreal screenFactor(const QScreen *screen);
    static bool usesGlobalWaylandScale();

    /**
     * @brief 传入屏幕上已经缩放后的点，获取理论上实际的点
     * @param 缩放后实际的点
     * @return 理论未经缩放的点
     */
    static QPoint getPosWithScreenP(QPoint pos);

    /**
     * @brief 传入屏幕上已经缩放后的点，获取理论上实际的点
     * @param 缩放后实际的点
     * @return 理论未经缩放的点
     */
    static QList<ScreenInfo> getScreensInfo();
    /**
     * @brief 对目标区域做穿透处理
     * @param 窗口id
     * @param 区域位置x坐标
     * @param 区域位置y坐标
     * @param 区域宽
     * @param 区域高
     */
    static void getInputEvent(const int wid, const short x, const short y, const unsigned short width, const unsigned short height);
    /**
     * @brief 取消对目标区域的穿透处理
     * @param wid  窗口id
     * @param x  区域位置x坐标
     * @param y  区域位置y坐标
     * @param width  区域宽
     * @param height  区域高
     */
    static void cancelInputEvent(const int wid, const short x, const short y, const unsigned short width, const unsigned short height);

    /**
     * @brief 取消对目标区域的穿透处理
     * @param wid  窗口id
     * @param x  区域位置x坐标
     * @param y  区域位置y坐标
     * @param width  区域宽
     * @param height  区域高
     */
    static void cancelInputEvent1(const int wid, const short x, const short y, const unsigned short width, const unsigned short height);

    /**
     * @brief isSysHighVersion1040 判断当前系统版本是否高于1040
     * @return
     */
    static bool isSysHighVersion1040();

    /**
     * @brief showCurrentSys 显示
     */
    static void showCurrentSys();
    
    /**
     * @brief isRunningInVirtualMachine Detect whether running in a virtual machine
     * @param forceVirtualMachine If true, force treat as virtual machine; if false, auto-detect
     * @return true: running in a virtual machine; false: not running in a virtual machine
     */
    static bool isRunningInVirtualMachine(bool forceVirtualMachine = false);
    
    /**
     * @brief 使能XGrabButton抓取所有的鼠标点击事件
     */
    static void enableXGrabButton();

    /**
     * @brief 失能XGrabButton抓取所有的鼠标点击事件
     */
    static void disableXGrabButton();

    static void getAllWindowInfo(const quint32 winId, const int width, const int height, QList<QRect> &windowRects, QList<QString> &windowNames);
    static bool checkCpuIsZhaoxin();

    /**
     * @brief 获取处理器名称
     * @return 处理器名称
     */
    static QString getCpuModelName();


};

#endif //UTILS_H
