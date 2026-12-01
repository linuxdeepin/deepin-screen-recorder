// Copyright (C) 2020 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SHAPESWIDGET_H
#define SHAPESWIDGET_H

#include "../utils/shapesutils.h"
#include "../utils/baseutils.h"
#include "../widgets/textedit.h"
#include "../widgets/sidebar.h"
#include "../menucontroller/menucontroller.h"

#include <DFrame>
#include <QGestureEvent>
#include <QMouseEvent>
#include <QHash>
#include <QLineEdit>
#include <QColor>
#include <QRectF>

class ToolTips;

namespace Direction {
    const QString LEFT = "Left";
    const QString RIGHT = "Right";
    const QString UP = "Up";
    const QString DOWN = "Down";
    const QString CTRL_LEFT = "Ctrl+Left";
    const QString CTRL_RIGHT = "Ctrl+Right";
    const QString CTRL_UP = "Ctrl+Up";
    const QString CTRL_DOWN = "Ctrl+Down";
    const QString CTRL_SHIFT_LEFT = "Ctrl+Shift+Left";
    const QString CTRL_SHIFT_RIGHT = "Ctrl+Shift+Right";
    const QString CTRL_SHIFT_UP = "Ctrl+Shift+Up";
    const QString CTRL_SHIFT_DOWN = "Ctrl+Shift+Down";
}

class ShapesWidget : public DFrame
{
    Q_OBJECT
public:
    enum class InteractionKind {
        None,
        Move,
        Resize,
        Rotate,
        TextEditor
    };

    enum class InteractionHandle {
        None,
        TopLeft,
        BottomLeft,
        TopRight,
        BottomRight,
        Left,
        Top,
        Right,
        Bottom
    };

    struct InteractionHit {
        InteractionKind kind = InteractionKind::None;
        InteractionHandle handle = InteractionHandle::None;

        bool isValid() const
        {
            return kind != InteractionKind::None;
        }
    };

    enum class InteractionPlatform {
        X11,
        TreeLand
    };

    enum class InlineEditKind {
        Text,
        Sequence
    };

    struct InlineEditRequest {
        InlineEditKind kind = InlineEditKind::Text;
        int shapeIndex = -1;
        QRectF localRect;
        QString text;
        QColor foregroundColor;
        int fontSize = 14;
        int minValue = 1;
        int maxValue = 99;
        bool selectAll = false;
        bool isNew = false;
    };

    explicit ShapesWidget(DWidget *parent = 0);
    ~ShapesWidget();

    enum ShapeBlurStatus {
        Drawing,
        Selected,
        Hovered,
        Normal,
    };
    enum ClickedKey {
        Unknow = -1,
        First,
        Second,
        Third,
        Fourth,
        Fifth,
        Sixth,
        Seventh,
        Eighth,
    };


signals:
    void reloadEffectImg(QString effect, int radius);
    void requestScreenshot();
    void shapePressed(QString shape);
    void saveBtnPressed(SaveAction action);
    void requestExit();
    void menuNoFocus();
    void saveFromMenu();
    void closeFromMenu();
    //选中某个形状后对应工具栏切换
    void shapeClicked(QString shape);
    void setShapesUndo(bool status);
    // Committed annotation geometry changed. Adapters use this to refresh
    // selection constraints without depending on ShapesWidget internals.
    void shapesChanged();

public slots:
    /**
     * @brief updateSelectedShape: 更新选中的形状
     * @param group:
     * @param key:
     * @param index:
     */
    void updateSelectedShape(const QString &group, const QString &key, int index);
    void setCurrentShape(QString shapeType);
    /**
     * Provide the frozen desktop image used by blur/mosaic annotations.
     *
     * TreeLand owns the frozen frame rather than the legacy MainWindow, so its
     * annotations cannot rely on TempFile's process-global effect cache.
     */
    void setEffectSourceImage(const QImage &image);
    //void updatePenColor();
    //void setPenColor(QColor color);
    /**
     * @brief 清除选择
     */
    void clearSelected();
    /**
     * @brief 设置所有的文本编辑框为只读状态
     */
    void setAllTextEditReadOnly();
    /**
     * @brief 设置移除没有输入的文本框
     */
    void setNoChangedTextEditRemove();
    void saveActionTriggered();

    void handleDrag(QPointF oldPoint, QPointF newPoint);
    void handleRotate(QPointF pos);
    void handleResize(QPointF pos, int key);

    /**
     * @brief clickedOnShapes 图形是否被点击，发射点击信号
     * @param pos
     * @return 被点击：true 未被点击：false
     */
    bool clickedOnShapes(QPointF pos, bool includeClosedShapeInterior = false);

    /**
     * @brief clickedOnRect: 矩形是否被点击
     * @param rectPoints: 矩形的四个点
     * @param pos: 当前鼠标的位置
     * @param isBlurMosaic: 是否有模糊效果或者马赛克效果
     * @return
     */
    bool clickedOnRect(FourPoints rectPoints, QPointF pos, bool isBlurMosaic = false);

    /**
     * @brief clickedOnEllipse: 圆形是否被点击
     * @param mainPoints: 圆形的主要点
     * @param pos: 当前鼠标的位置
     * @param isBlurMosaic: 是否有模糊效果或者马赛克效果
     * @return
     */
    bool clickedOnEllipse(FourPoints mainPoints, QPointF pos, bool isBlurMosaic = false);

    /**
     * @brief clickedOnArrow: 箭头是否被点击
     * @param points: 箭头的主要点
     * @param pos: 当前鼠标的位置
     * @return
     */
    bool clickedOnArrow(QList<QPointF> points, QPointF pos);

    /**
     * @brief clickedOnLine: 画出的线是否被点击
     * @param mainPoints: 画笔线的主要点
     * @param points:
     * @param pos: 当前鼠标的位置
     * @return
     */
    bool clickedOnLine(FourPoints mainPoints, QList<QPointF> points, QPointF pos);

    /**
     * @brief clickedOnText: 文本框是否被点击
     * @param mainPoints: 文本框的主要点
     * @param pos: 当前鼠标的位置
     * @return
     */
    bool clickedOnText(FourPoints mainPoints, QPointF pos);
    bool rotateOnPoint(FourPoints mainPoints, QPointF pos);

    bool hoverOnShapes(Toolshape toolShape, QPointF pos);
    bool hoverOnRect(FourPoints rectPoints, QPointF pos, bool isTextBorder = false);
    bool hoverOnEllipse(FourPoints mainPoints, QPointF pos);
    bool hoverOnArrow(QList<QPointF> points, QPointF pos);
    bool hoverOnLine(FourPoints mainPoints, QList<QPointF> points, QPointF pos);
    bool hoverOnText(int textIndex, FourPoints mainPoints, QPointF pos);

    bool hoverOnRotatePoint(FourPoints mainPoints, QPointF pos);
    bool textEditIsReadOnly();

    void undoDrawShapes();
    void undoAllDrawShapes();
    /**
     * @brief isInUndoBtn 光标是否在撤销按钮内？在离开撤销按钮之后，再更新光标样式
     */
    void isInUndoBtn(bool isUndo);
    void deleteCurrentShape();
    //QString  getCurrentType();
    void microAdjust(QString direction);
    /**
     * @brief hasSelectedShape: 当前是否存在选中的标注
     * 编辑态下用于区分 Ctrl+方向键等快捷键的作用对象（标注 / 截图区域）。
     */
    bool hasSelectedShape() const;
    /**
     * @brief isPressed: 当前是否正在拖拽/绘制标注
     */
    bool isPressed() const;
    /**
     * @brief translateAllShapes: 整体平移所有标注，保持其在屏幕上的绝对位置不变
     * @param delta 平移量（标注局部坐标系）
     */
    void translateAllShapes(const QPointF &delta);
    void setShiftKeyPressed(bool isShift);
    void setInteractionPlatform(InteractionPlatform platform);
    bool isTreeLandMode() const;
    void setCursorManagementEnabled(bool enabled);
    void setTextSelectionFrameEnabled(bool enabled);
    void updateCursorShape();
    void menuSaveSlot();
    void menuCloseSlot();
    //void updateSideBarPosition();
    void setGlobalRect(QRect rect);

    /**
     * Side-effect-free hit testing for input arbitration.
     */
    InteractionHit interactionAt(const QPointF &pos) const;
    bool beginInteraction(const QPointF &pos);
    void updateInteraction(const QPointF &pos);
    void endInteraction();
    void cancelInteraction();
    bool takePendingInlineEdit(InlineEditRequest *request);
    bool beginInlineEditAt(const QPointF &pos, InlineEditRequest *request);
    void updateInlineText(int shapeIndex, const QString &text, const QRectF &localRect);
    void finishInlineText(int shapeIndex);
    bool updateInlineSequence(int shapeIndex, int sequenceNumber);
    void setInlineEditingShape(int shapeIndex);

    /**
     * Bounds of committed content, excluding all editing decorations.
     */
    QRectF contentBounds() const;
    /**
     * Paint committed content only. Used for the final screenshot image.
     */
    void paintContent(QPainter &painter) const;
    void paintContent(QPainter &painter, int excludedShapeIndex,
                      bool skipLiveTextEdits = false) const;
    /**
     * Paint committed content plus the shape currently being drawn.
     *
     * This is the content-only live path. Editing decorations such as hover
     * frames, selection handles and rotation controls are excluded.
     */
    void paintLiveContent(QPainter &painter) const;
    /**
     * Paint the complete interactive editor state.
     *
     * Platform-owned live views use this entry point so selection frames,
     * resize handles and rotation controls remain owned by ShapesWidget.
     * Final image export must continue to use paintContent().
     */
    void paintEditingContent(QPainter &painter) const;

    /**
     * @brief paintImage: 绘制图片
     * 将编辑的内容绘制到图片上
     */
    void paintImage(QImage &image);
    /**
     * @brief isExistsText: 是否存在文字图形，
     * @return
     */
    bool isExistsText();
protected:
    bool event(QEvent *event);
    bool eventFilter(QObject *watched, QEvent *event);
    /**
     * @brief mousePressEvent: 重写鼠标按压事件
     * @param e
     */
    void mousePressEvent(QMouseEvent *e);
    void mouseReleaseEvent(QMouseEvent *e);
    void mouseMoveEvent(QMouseEvent *e);
    void mouseDoubleClickEvent(QMouseEvent *e);
    /**
     * @brief 可通过w/a/s/d及方向键改变标注内容位置及大小
     * @param e
     */
    void keyPressEvent(QKeyEvent *e);
    void paintEvent(QPaintEvent *);
    /**
     * @brief handlePaint:执行绘制操作
     * @param painter:画笔
     */
    void handlePaint(QPainter &painter);
    void enterEvent(QEvent *e);

    /**
     * @brief clickeShapes:只是用来判断是否选中图形,不是真实鼠标事件会触发（触摸屏）
     * @param pos:坐标
     * @return
     */
    bool clickedShapes(QPointF pos);
    /**
     * @brief pinchTriggered:捏合手势事件处理
     * @param pinch:捏合手势
     */
    void pinchTriggered(QPinchGesture *pinch);
    /**
     * @brief tapTriggered:单击手势事件处理
     * @param tap:单击手势
     */
    void tapTriggered(QTapGesture *tap);

private:
    // refreshCursor=false 用于工具切换：此时鼠标通常仍停在工具栏按钮上，
    // 光标应由工具栏继续保持为箭头，等进入标注画布后再由 enterEvent 更新。
    void clearSelectedState(bool refreshCursor);
    void resetForTextToolSwitch();
    void clampSelectedShapeToCanvas();
    void paintInProgressShape(QPainter &painter) const;
    void applyOverrideCursor(const QCursor &cursor);

    QPointF m_pos1 = QPointF(0, 0);
    QPointF m_pos2 = QPointF(0, 0);
    QPointF m_pos3, m_pos4;

    /**
     * @brief m_pressedPoint: 当前鼠标按下的位置
     */
    QPointF m_pressedPoint;
    QPointF m_movingPoint;
    qreal   m_lastAngle;

    bool m_isRecording = false;
    bool m_isMoving = false;
    bool m_isSelected = false;
    bool m_isPressed = false;
    bool m_isHovered = false;
    bool m_isRotated = false;
    bool m_isArrowRotated = false;
    bool m_isResize = false;
    bool m_isShiftPressed = false;
    bool m_editing = false;

    /**
     * @brief m_isSelectedText: 是否选中文本框
     */
    bool m_isSelectedText = false;
    ResizeDirection m_resizeDirection;
    ClickedKey m_clickedKey;

    int m_shapesIndex;
    /**
     * @brief m_selectedIndex 被选中图形的索引号
     */
    int m_selectedIndex;
    int m_currentIndex;
    int m_hoveredIndex;
    int m_selectedOrder;
    //bool m_blurEffectExist = false;
    //bool m_mosaicEffectExist = false;
    /**
        * @brief m_lastEditMapKey 记录最后一个textedit在Map中的key值
        */
    int m_lastEditMapKey = -1;

    /**
     * @brief m_currentType: 当前的图形类型
     * 现阶段存在5种图形：
     * line: 通过画笔画出的线条
     * arrow: 箭头
     * rectangle: 矩形
     * oval: 圆形
     * text: 文本
     */
    QString m_currentType = "rectangle";
    QColor m_penColor;
    bool m_clearAllTextBorder = false;
    bool m_sideBarInit = false;

    /**
     * @brief m_currentShape:当前正在绘制的图形
     */
    Toolshape m_currentShape;
    /**
     * @brief m_selectedShape:当前选中的图形
     */
    Toolshape m_selectedShape;
    /**
     * @brief m_hoveredShape:当前悬停的图形
     */
    Toolshape m_hoveredShape;

    QMap<int, TextEdit *> m_editMap;
    void updateTextRect(TextEdit *edit, QRectF newRect);
    /**
     * @brief m_shapes:所有形状
     */
    Toolshapes m_shapes;
    MenuController *m_menuController;
    //SideBar *m_sideBar;

    QRect m_globalRect;
    /**
     * @brief 当前光标的位置
     */
    QPoint m_currentCursor;

    void paintImgPoint(QPainter &painter, QPointF pos, QPixmap img, bool isResize = true) const;
    //void paintImgPointArrow(QPainter &painter, QPointF pos, QPixmap img);
    void paintRect(QPainter &painter, FourPoints rectFPoints, int index,
                   ShapeBlurStatus  rectStatus = Normal, bool isBlur = false, bool isMosaic = false, int radius = 10) const;
    void paintEllipse(QPainter &painter, FourPoints ellipseFPoints, int index,
                      ShapeBlurStatus  ovalStatus = Normal, bool isBlur = false, bool isMosaic = false, int radius = 10) const;
    void paintArrow(QPainter &painter, QList<QPointF> lineFPoints,
                    int lineWidth, bool isStraight = false) const;
    void paintLine(QPainter &painter, QList<QPointF> lineFPoints) const;
    void paintEffectLine(QPainter &painter, QList<QPointF> lineFPoints, bool isMosaic, int radius, int lineWidth) const;
    QPixmap effectPixmap(bool blur, int radius) const;
    void paintText(QPainter &painter, FourPoints rectFPoints) const;
    void paintText(QPainter &painter, FourPoints rectFPoints, const QString &text, int fontsize) const;
    void paintSequence(QPainter &painter, FourPoints mainFPoints, int sequenceNumber, int colorIndex) const;

    bool m_interactionActive = false;
    int m_interactionOrder = -1;
    QPointF m_interactionStartPos;
    QPointF m_interactionLastPos;
    Toolshape m_interactionBackup;
    InlineEditRequest m_pendingInlineEdit;
    bool m_hasPendingInlineEdit = false;

    bool m_isUnDo = false;
    InteractionPlatform m_interactionPlatform = InteractionPlatform::X11;
    bool m_cursorManagementEnabled = true;
    bool m_textSelectionFrameEnabled = false;
    int m_inlineEditingShape = -1;

    QImage m_effectSourceImage;
    mutable QHash<int, QPixmap> m_blurEffectPixmaps;
    mutable QHash<int, QPixmap> m_mosaicEffectPixmaps;

    // 序号标注相关
    QWidget *m_sequencePreview = nullptr; // 下一编号超过 99 时跟随光标的禁用角标（自绘）
    QLineEdit *m_sequenceEdit = nullptr; // 双击就地编辑序号的输入框
    int m_sequenceEditOrder = -1; // 当前编辑的序号在序列中的顺序号（hitOrder）
    ToolTips *m_sequenceLimitTips = nullptr; // 超出最大编号范围时的提示（复用工程内的 DTK 工具提示）
    QTimer *m_sequenceLimitTipsTimer = nullptr; // 超限气泡限时隐藏定时器（角标继续跟随）
    int sequenceCount();
    int sequenceOrderForIndex(int shapeIndex) const;
    int sequenceNumberBeforeOrder(int order);
    int sequenceNextNumber();
    bool placeSequenceAt(const QPointF &pos);
    void renumberSequenceFrom(int startOrder, int firstNumber);
    void resizeSelectedSequence(int lineWidthIndex);
    bool m_sequenceToolEntry = false; // 进入序号工具时抑制恢复面板触发的误缩放
    bool isLightSequenceColor(int colorIndex) const;
    void updateSequencePreview(const QPointF &pos);
    void moveSequenceLimitTips(const QPointF &pos);
    void updateSequenceLimitTips(const QPointF &pos);
    void showSequenceLimitTips(const QPointF &pos);
    void hideSequenceLimitTips();
    void commitSequenceEdit();
    void cancelSequenceEdit();
};
#endif // SHAPESWIDGET_H
