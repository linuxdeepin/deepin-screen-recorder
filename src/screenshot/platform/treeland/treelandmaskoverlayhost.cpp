// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "treelandmaskoverlayhost.h"

#include "treelandannotationeditor.h"
#include "treelandmaskwindow.h"
#include "../../../countdown_tooltip.h"
#include "widgets/sidebar.h"
#include "widgets/toolbar.h"
#include "widgets/toolbarhost.h"
#include "widgets/fineadjusttips.h"
#include "widgets/roundedcornerwidget.h"
#include "widgets/scrollshottip.h"
#include "widgets/zoomIndicator.h"
#include "widgets/previewwidget.h"
#include "widgets/camerawidget.h"
#include "camera/devnummonitor.h"
extern "C" {
#include "load_libs.h"
}
#include "../../export/screenshotexportservice.h"
#include "../../core/coordinatemapper.h"
#include "../../core/inputregiongeometry.h"
#include "../../core/selectionoverlaygeometry.h"
#include "../../core/scrolltipposition.h"
#include "../../ports/iwindowtagger.h"
#include "../../../utils/configsettings.h"
#include "../../../utils/log.h"
#include "../../../utils/shortcut.h"
#include "../../../utils/tempfile.h"
#include "../../../utils.h"

#include <DGuiApplicationHelper>
#include <QDBusInterface>
#include <QPixmap>
#include <QDir>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QProcess>
#include <QRegion>
#include <QScreen>
#include <QTimer>
#include <QVersionNumber>
#include <QWindow>
#include <QtMath>

#include <algorithm>

namespace Dsr::Screenshot {

namespace {

constexpr int ToolBarMargin = 8;
constexpr int ToolBarGap = 8;
constexpr int SideBarSpacing = -2;
constexpr int MagnifierOffset = 12;
constexpr int InputReadyCheckIntervalMs = 8;
constexpr int InputReadyMaxChecks = 250;
constexpr int CameraWidgetMaxWidth = 320;
constexpr int CameraWidgetMaxHeight = 180;
constexpr int CameraWidgetMinHeight = 45;

QSize cameraWidgetSizeForSelection(const QRect &selection)
{
    if (selection.isEmpty())
        return QSize();

    int width = selection.width() * 2 / 5;
    width = qMin(width, CameraWidgetMaxWidth);

    int height = selection.height() / 4;
    height = qMin(height, CameraWidgetMaxHeight);

    const int heightFromWidth = width * 9 / 16;
    const int widthFromHeight = height * 16 / 9;
    if (heightFromWidth <= CameraWidgetMaxHeight
            && heightFromWidth >= CameraWidgetMinHeight
            && heightFromWidth <= selection.height()) {
        height = heightFromWidth;
    } else {
        width = widthFromHeight;
    }

    width = qBound(1, width, qMin(selection.width(), CameraWidgetMaxWidth));
    height = qBound(1, height, qMin(selection.height(), CameraWidgetMaxHeight));
    return QSize(width, height);
}

QVersionNumber libraryVersionSuffix(const QString &fileName, const QString &libraryName)
{
    QString suffix = fileName.mid(libraryName.size());
    while (suffix.startsWith(QLatin1Char('.')))
        suffix.remove(0, 1);
    return QVersionNumber::fromString(suffix);
}

QByteArray libraryPath(const QString &libraryName)
{
    QDir directory(QLibraryInfo::location(QLibraryInfo::LibrariesPath));
    QStringList candidates = directory.entryList(
            QStringList() << (libraryName + QStringLiteral("*")),
            QDir::NoDotAndDotDot | QDir::Files);
    if (candidates.contains(libraryName))
        return libraryName.toLatin1();
    if (candidates.isEmpty())
        return libraryName.toLatin1();
    std::sort(candidates.begin(), candidates.end(),
              [&libraryName](const QString &left, const QString &right) {
        const QVersionNumber leftVersion = libraryVersionSuffix(left, libraryName);
        const QVersionNumber rightVersion = libraryVersionSuffix(right, libraryName);
        if (leftVersion == rightVersion)
            return left < right;
        return leftVersion < rightVersion;
    });
    return candidates.last().toLatin1();
}

void initializeCameraLibraries()
{
    QByteArray avcodec = libraryPath(QStringLiteral("libavcodec.so"));
    QByteArray avformat = libraryPath(QStringLiteral("libavformat.so"));
    QByteArray avutil = libraryPath(QStringLiteral("libavutil.so"));
    QByteArray udev = libraryPath(QStringLiteral("libudev.so"));
    QByteArray usb = libraryPath(QStringLiteral("libusb-1.0.so"));
    QByteArray v4l2 = libraryPath(QStringLiteral("libv4l2.so"));
    QByteArray swscale = libraryPath(QStringLiteral("libswscale.so"));
    QByteArray swresample = libraryPath(QStringLiteral("libswresample.so"));

    LoadLibNames names{};
    names.chAvcodec = avcodec.data();
    names.chAvformat = avformat.data();
    names.chAvutil = avutil.data();
    names.chUdev = udev.data();
    names.chUsb = usb.data();
    names.chV4l2 = v4l2.data();
    names.chSwscale = swscale.data();
    names.chSwresample = swresample.data();
    setLibNames(names);
}

bool isTreeLandAnnotationTool(const QString &tool)
{
    return tool == QStringLiteral("gio")
            || tool == QStringLiteral("rectangle")
            || tool == QStringLiteral("oval")
            || tool == QStringLiteral("line")
            || tool == QStringLiteral("arrow")
            || tool == QStringLiteral("pen")
            || tool == QStringLiteral("effect")
            || tool == QStringLiteral("sequence")
            || tool == QStringLiteral("text");
}

TipType tipTypeFor(ScrollTipKind kind)
{
    switch (kind) {
    case ScrollTipKind::Start:
        return TipType::StartScrollShotTip;
    case ScrollTipKind::End:
        return TipType::EndScrollShotTip;
    case ScrollTipKind::MaxLength:
        return TipType::MaxLengthScrollShotTip;
    case ScrollTipKind::QuickScroll:
        return TipType::QuickScrollShotTip;
    case ScrollTipKind::InvalidArea:
        return TipType::InvalidAreaShotTip;
    case ScrollTipKind::Error:
    case ScrollTipKind::None:
        break;
    }
    return TipType::ErrorScrollShotTip;
}

} // namespace

class TreelandToolBarHost final : public ToolBarHost
{
public:
    explicit TreelandToolBarHost(TreelandMaskOverlayHost *overlay, QWidget *anchor)
        : ToolBarHost(anchor)
        , m_overlay(overlay)
    {
    }

    void confirm() override
    {
        if (m_overlay->isScrollActive())
            emit m_overlay->copyRequested();
        else if (m_overlay->isRecordingActive())
            emit m_overlay->recordStopRequested();
        else if (m_recordMode)
            emit m_overlay->recordStartRequested();
        else
            emit m_overlay->copyRequested();
    }

    void close(bool) override
    {
        emit m_overlay->cancelRequested();
    }

    void save() override
    {
        emit m_overlay->confirmRequested();
    }

    void undo() override
    {
        m_overlay->undoAnnotation();
    }

    void undoHover(bool) override
    {
    }

    void toolChanged(const QString &tool) override
    {
        if (tool == QStringLiteral("scrollShot")) {
            emit m_overlay->scrollStartRequested();
            return;
        }
        if (tool == QStringLiteral("pinScreenshots")) {
            emit m_overlay->pinRequested();
            return;
        }
        if (tool == QStringLiteral("ocr")) {
            emit m_overlay->ocrRequested();
            return;
        }
        if (tool == QStringLiteral("tableRecogn")) {
            emit m_overlay->tableRecognizeRequested();
            return;
        }
        m_overlay->handleToolChanged(tool);
    }

    void optionMenuShown() override
    {
    }

    void keyboardToggled(bool) override
    {
    }

    void mouseToggled(bool) override
    {
    }

    void cameraToggled(bool enabled) override
    {
        m_overlay->toggleCamera(enabled);
    }

    void aiAssistantSelected(int function) override
    {
        emit m_overlay->aiAssistantRequested(function);
    }

    void toolBarPointRequested() override
    {
    }

    void switchToShotUI() override
    {
        if (m_overlay->isRecordingActive())
            return;
        if (!m_recordMode)
            return;
        if (m_overlay->m_toolBar)
            m_overlay->m_toolBar->setVideoButtonInit();
        m_recordMode = false;
        emit m_overlay->recordModeChanged(false);
    }

    void switchToRecordUI() override
    {
        if (m_overlay->isRecordingActive() || m_recordMode)
            return;
        m_recordMode = true;
        emit m_overlay->recordModeChanged(true);
    }

    QPoint sideBarStartPressPoint() const override
    {
        rememberToolBarPositions();
        return m_sideBarStartPoint;
    }

    QPoint toolBarStartPressPoint() const override
    {
        rememberToolBarPositions();
        return m_toolBarStartPoint;
    }

    bool moveToolBars(const QPoint &, const QPoint &delta) override
    {
        if (!m_overlay || !m_overlay->m_toolBar || !m_dragPositionsValid)
            return false;

        QWidget *toolBar = m_overlay->m_toolBar;
        QWidget *sideBar = m_overlay->m_sideBar;

        QWidget *anchor = anchorWidget();
        if (!anchor)
            return false;

        const QRect available = anchor->rect();
        const int minDx = -m_groupStartRect.left();
        const int maxDx = available.width() - m_groupStartRect.right() - 1;
        const int minDy = -m_groupStartRect.top();
        const int maxDy = available.height() - m_groupStartRect.bottom() - 1;
        const QPoint boundedDelta(clampToRange(delta.x(), minDx, maxDx),
                                  clampToRange(delta.y(), minDy, maxDy));

        // Match MainWindow::moveToolBars(): once the user has positioned the
        // toolbar manually, later selection changes must not pull it back to
        // the automatic position.
        m_overlay->m_toolBarManuallyMoved = true;
        toolBar->move(m_toolBarStartPoint + boundedDelta);
        if (sideBar && m_sideBarVisibleAtDragStart)
            sideBar->move(m_sideBarStartPoint + boundedDelta);
        toolBar->raise();
        if (sideBar && m_sideBarVisibleAtDragStart)
            sideBar->raise();
        if (m_overlay->isScrollActive())
            m_overlay->applyScrollInputRegions();
        return true;
    }

private:
    static int clampToRange(int value, int minimum, int maximum)
    {
        return maximum < minimum ? minimum : qBound(minimum, value, maximum);
    }

    void rememberToolBarPositions() const
    {
        if (!m_overlay || !m_overlay->m_toolBar)
            return;
        m_toolBarStartPoint = m_overlay->m_toolBar->pos();
        m_sideBarStartPoint = m_overlay->m_sideBar ? m_overlay->m_sideBar->pos()
                                                   : QPoint();
        m_sideBarVisibleAtDragStart = m_overlay->m_sideBar
                && m_overlay->m_sideBar->isVisible();
        m_groupStartRect = m_overlay->m_toolBar->geometry();
        if (m_sideBarVisibleAtDragStart)
            m_groupStartRect = m_groupStartRect.united(m_overlay->m_sideBar->geometry());
        m_dragPositionsValid = true;
    }

    TreelandMaskOverlayHost *m_overlay = nullptr;
    mutable QPoint m_toolBarStartPoint;
    mutable QPoint m_sideBarStartPoint;
    mutable QRect m_groupStartRect;
    mutable bool m_sideBarVisibleAtDragStart = false;
    mutable bool m_dragPositionsValid = false;
    bool m_recordMode = false;
};

TreelandMaskOverlayHost::TreelandMaskOverlayHost(IWindowTagger *windowTagger,
                                                 QObject *parent)
    : IScreenshotOverlayHost(parent)
    , m_annotationEditor(new TreelandAnnotationEditor(this))
    , m_windowTagger(windowTagger)
{
    connect(m_annotationEditor, &TreelandAnnotationEditor::shapeSelected,
            this, [this](const QString &shape) {
        if (m_toolBar && !shape.isEmpty())
            m_toolBar->shapeClickedFromMain(shape);
    });
    connect(m_annotationEditor, &IAnnotationEditor::contentBoundsChanged,
            this, [this](const QRectF &bounds) {
        if (m_toolBarHost)
            emit m_toolBarHost->undoAvailabilityChanged(!bounds.isEmpty());
    });
    connect(m_annotationEditor, &IAnnotationEditor::contentChanged,
            this, [this] {
        if (m_toolBarHost) {
            emit m_toolBarHost->undoAvailabilityChanged(
                    !m_annotationEditor->contentBoundsGlobal().isEmpty());
        }
    });
}

TreelandMaskOverlayHost::~TreelandMaskOverlayHost()
{
    destroyWindows();
}

bool TreelandMaskOverlayHost::create(const QList<OutputDescriptor> &outputs)
{
    if (outputs.isEmpty())
        return false;

    destroyWindows();
    m_annotationEditor->clearViews();

    QRect desktopBounds;
    for (const OutputDescriptor &output : outputs) {
        desktopBounds = desktopBounds.isNull()
                ? output.logicalGeometry
                : desktopBounds.united(output.logicalGeometry);
    }
    m_annotationEditor->setDesktopBounds(desktopBounds);

    for (const OutputDescriptor &output : outputs) {
        auto *window = new TreelandMaskWindow(output);
        QWidget *annotationView = m_annotationEditor->createView(window, output.logicalGeometry);
        window->setAnnotationView(annotationView);

        connect(window, &TreelandMaskWindow::pointerPressed,
                this, &IScreenshotOverlayHost::pointerPressed);
        connect(window, &TreelandMaskWindow::pointerMoved,
                this, &IScreenshotOverlayHost::pointerMoved);
        connect(window, &TreelandMaskWindow::pointerReleased,
                this, &IScreenshotOverlayHost::pointerReleased);
        connect(window, &TreelandMaskWindow::drawingModifiersChanged,
                this, [this](Qt::KeyboardModifiers modifiers) {
            m_annotationEditor->setShiftPressed(modifiers.testFlag(Qt::ShiftModifier));
        });
        connect(window, &TreelandMaskWindow::pointerDoubleClicked,
                this, [this](const QPoint &globalPos) {
            if (m_annotationEditor && m_selection.contains(globalPos))
                m_annotationEditor->beginInlineEdit(globalPos);
        });
        connect(window, &TreelandMaskWindow::selectionMoveRequested,
                this, [this](const QPoint &delta) {
            if (m_annotationToolActive || m_recordModeActive || m_scrollActive)
                return;
            emit selectionMoveRequested(delta);
        });
        connect(window, &TreelandMaskWindow::arrowShortcutRequested,
                this, &TreelandMaskOverlayHost::handleArrowShortcut);
        connect(window, &TreelandMaskWindow::enterRequested, this, [this] {
            if (m_recordModeActive) {
                if (m_finalized && !m_recordingActive && !m_recordingCountdownActive)
                    emit recordStartRequested();
            } else {
                emit copyRequested();
            }
        });
        connect(window, &TreelandMaskWindow::confirmRequested, this, [this] {
            if (!m_recordModeActive)
                emit confirmRequested();
        });
        connect(window, &TreelandMaskWindow::copyRequested, this, [this] {
            if (!m_recordModeActive)
                emit copyRequested();
        });
        connect(window, &TreelandMaskWindow::toolShortcutRequested,
                this, &TreelandMaskOverlayHost::handleToolShortcut);
        connect(window, &TreelandMaskWindow::cancelRequested,
                this, &IScreenshotOverlayHost::cancelRequested);
        connect(window, &TreelandMaskWindow::undoRequested, this, [this] {
            if (!m_recordModeActive && !m_scrollActive)
                undoAnnotation();
        });
        connect(window, &TreelandMaskWindow::undoAllRequested, this, [this] {
            if (!m_recordModeActive && !m_scrollActive)
                m_annotationEditor->undoAll();
        });
        connect(window, &TreelandMaskWindow::deleteAnnotationRequested, this, [this] {
            if (!m_recordModeActive && !m_scrollActive)
                m_annotationEditor->deleteSelected();
        });
        connect(window, &TreelandMaskWindow::helpRequested,
                this, &TreelandMaskOverlayHost::showHelp);
        connect(window, &TreelandMaskWindow::shortcutPanelRequested,
                this, &TreelandMaskOverlayHost::showShortcutPanel);
        connect(window, &TreelandMaskWindow::stopRecordingRequested,
                this, &IScreenshotOverlayHost::recordStopRequested);
        connect(window,
                &TreelandMaskWindow::windowRoleCreated,
                this,
                &IScreenshotOverlayHost::maskWindowRoleCreated,
                Qt::DirectConnection);
        m_windows.append(window);
    }

    ensureToolBar();
    ensureSelectionWidgets();
    return true;
}

IAnnotationEditor *TreelandMaskOverlayHost::annotationEditor() const
{
    return m_annotationEditor;
}

QList<QWindow *> TreelandMaskOverlayHost::maskWindows() const
{
    QList<QWindow *> result;
    for (TreelandMaskWindow *window : m_windows) {
        if (window && window->windowHandle())
            result.append(window->windowHandle());
    }
    return result;
}

void TreelandMaskOverlayHost::setFrozenFrames(const FrozenFrameSet &frames)
{
    m_frozenFrames = frames;
    m_effectSourceReady = false;

    for (const OutputFrame &frame : frames.outputs) {
        for (TreelandMaskWindow *window : m_windows) {
            if (window && window->output().outputId == frame.output.outputId) {
                window->setFrozenFrame(frame.image);
                break;
            }
        }
    }
    updateMagnifier();
}

bool TreelandMaskOverlayHost::prepare()
{
    if (m_windows.isEmpty())
        return false;

    for (TreelandMaskWindow *window : m_windows) {
        if (!window)
            return false;
        if (!window->prepareWindow())
            return false;
    }

    m_prepared = true;
    return true;
}

void TreelandMaskOverlayHost::show()
{
    if (m_windows.isEmpty()) {
        emit inputFailed(QStringLiteral("截图覆盖窗口未创建"));
        return;
    }

    if (!m_prepared && !prepare()) {
        emit inputFailed(QStringLiteral("截图覆盖窗口未能创建原生窗口"));
        return;
    }

    for (TreelandMaskWindow *window : m_windows) {
        window->showWindow();
    }
    updateToolBar();

    // xdg_toplevel and the compositor-side mask configuration become usable
    // only after every per-output surface has been exposed. Starting snap from
    // a single deferred callback can race the slower output in a multi-screen
    // session, so wait for all windows explicitly.
    m_inputReadyPending = true;
    m_inputReadyChecks = 0;
    QTimer::singleShot(0, this, &TreelandMaskOverlayHost::checkInputReady);
}

void TreelandMaskOverlayHost::checkInputReady()
{
    if (!m_inputReadyPending)
        return;

    for (TreelandMaskWindow *window : m_windows) {
        if (!window || !window->windowHandle()
                || !window->windowHandle()->isExposed()) {
            if (++m_inputReadyChecks >= InputReadyMaxChecks) {
                m_inputReadyPending = false;
                emit inputFailed(QStringLiteral("截图覆盖窗口未能在超时前完成映射"));
                return;
            }
            QTimer::singleShot(InputReadyCheckIntervalMs,
                               this,
                               &TreelandMaskOverlayHost::checkInputReady);
            return;
        }
    }

    m_inputReadyPending = false;
    emit inputReady();
}

void TreelandMaskOverlayHost::setSelection(const QRect &globalSelection)
{
    m_selection = globalSelection.normalized();
    for (TreelandMaskWindow *window : m_windows) {
        if (!window)
            continue;
        window->setSelection(m_selection);
    }
    updateCameraWidgetGeometry();
    updateRoundedCornerWidget();
    updateToolBar();
    updateFineAdjustTips();
    updateMagnifier();
}

void TreelandMaskOverlayHost::setSnapHint(const QRect &globalRegion)
{
    for (TreelandMaskWindow *window : m_windows) {
        if (window)
            window->setSnapHint(globalRegion);
    }
}

void TreelandMaskOverlayHost::setSelectionFinalized(bool finalized)
{
    if (m_finalized == finalized)
        return;
    m_finalized = finalized;
    for (TreelandMaskWindow *window : m_windows) {
        if (window)
            window->setSelectionFinalized(finalized);
    }
    updateCameraWidgetGeometry();
    updateRoundedCornerWidget();
    updateToolBar();
    updateFineAdjustTips();
    updateMagnifier();
}

void TreelandMaskOverlayHost::setCursorIntent(CursorIntent intent)
{
    for (TreelandMaskWindow *window : m_windows) {
        if (window)
            window->setCursorIntent(intent);
    }
}

void TreelandMaskOverlayHost::setSelectionHints(bool visible,
                                                bool selectionMode,
                                                const QPoint &globalCursor,
                                                bool hasGlobalCursor)
{
    m_hintsVisible = visible;
    m_hintsSelectionMode = selectionMode;
    m_globalCursor = globalCursor;
    m_hasGlobalCursor = hasGlobalCursor;
    updateFineAdjustTips();
    updateMagnifier();
}

void TreelandMaskOverlayHost::setRecordModeActive(bool active)
{
    if (m_recordModeActive == active)
        return;
    m_recordModeActive = active;
    if (active) {
        ensureCameraMonitor();
        hideScrollTip();
        m_annotationToolActive = false;
        m_aiToolActive = false;
        if (m_annotationEditor)
            m_annotationEditor->setTool(AnnotationTool::Pointer);
        if (m_sideBar)
            m_sideBar->hide();
    } else {
        stopCamera();
    }
    updateRoundedCornerWidget();
    updateFineAdjustTips();
    updateMagnifier();
}

void TreelandMaskOverlayHost::setInitialMode(Mode mode)
{
    if (mode != Mode::Record && mode != Mode::RecordFullScreen)
        return;

    // MainWindow::status::record is the existing toolbar contract. The
    // TreeLand host owns its own toolbar and does not have a MainWindow
    // instance, so switch the toolbar content and its host state together.
    constexpr unsigned int RecordFunctionType = 0;
    if (m_toolBar)
        m_toolBar->setRecordLaunchMode(RecordFunctionType);
    if (m_toolBarHost)
        m_toolBarHost->switchToRecordUI();
    setRecordModeActive(true);
}

QString TreelandMaskOverlayHost::magnifierColorHex() const
{
    if (!m_magnifier || !m_magnifier->isVisible())
        return {};
    return m_magnifier->currentColorHex();
}

bool TreelandMaskOverlayHost::startRecordingCountdown(const QRect &globalSelection)
{
    destroyRecordingCountdown();

    const QRect selection = globalSelection.normalized();
    if (selection.isEmpty() || m_frozenFrames.isEmpty())
        return false;

    TreelandMaskWindow *owner = selectionOwnerWindow();
    if (!owner)
        return false;

    // Match MainWindow::startRecord(): a selection inside one output shows the
    // countdown in that output's center; a cross-output selection prefers the
    // toolbar output, then the primary output.
    TreelandMaskWindow *selectionOutput = nullptr;
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (window && window->output().logicalGeometry.normalized().contains(selection)) {
            selectionOutput = window;
            break;
        }
    }

    if (!selectionOutput && m_toolBar) {
        TreelandMaskWindow *toolbarOutput = qobject_cast<TreelandMaskWindow *>(
                m_toolBar->parentWidget());
        if (toolbarOutput
                && toolbarOutput->output().logicalGeometry.normalized().contains(
                        QRect(toolbarOutput->output().logicalGeometry.topLeft()
                                      + m_toolBar->pos(),
                              m_toolBar->size()))) {
            owner = toolbarOutput;
        } else {
            owner = nullptr;
        }
    }

    if (!selectionOutput && !owner) {
        const QString primaryName = QGuiApplication::primaryScreen()
                ? QGuiApplication::primaryScreen()->name()
                : QString();
        for (TreelandMaskWindow *window : std::as_const(m_windows)) {
            if (window && window->output().outputId == primaryName) {
                owner = window;
                break;
            }
        }
    }
    if (!owner)
        owner = m_windows.value(0);
    if (!owner)
        return false;

    ScreenshotExportService exportService;
    const Result desktop = exportService.render(m_frozenFrames,
                                                m_frozenFrames.virtualDesktopRect,
                                                nullptr);
    QPixmap background;
    if (desktop.isValid()) {
        background = QPixmap::fromImage(desktop.image);
        TempFile::instance()->setFullScreenPixmap(background);
    }

    m_countdown = new CountdownTooltip(owner);
    // Match X11 MainWindow::startCountdown(): hide the recording UI as soon as
    // the user confirms, instead of waiting for the capture to start.
    m_recordingCountdownActive = true;
    if (m_toolBar) {
        m_toolBar->hide();
        m_toolBar->setEnabled(false);
    }
    if (m_sideBar)
        m_sideBar->hide();
    if (m_roundedCornerWidget)
        m_roundedCornerWidget->hide();
    if (m_fineAdjustTips)
        m_fineAdjustTips->hide();
    hideMagnifier();
    hideScrollTip();
    if (!background.isNull()) {
        m_countdown->setBackgroundPixmap(background,
                                         m_frozenFrames.virtualDesktopRect.topLeft());
    }

    const QPoint centerLocal = selectionOutput
            ? selection.center() - owner->output().logicalGeometry.topLeft()
            : owner->rect().center();
    m_countdown->move(centerLocal.x() - m_countdown->width() / 2,
                      centerLocal.y() - m_countdown->height() / 2);
    connect(m_countdown, &CountdownTooltip::finished,
            this, &IScreenshotOverlayHost::recordingCountdownFinished,
            Qt::UniqueConnection);
    m_countdown->start();
    m_countdown->show();
    m_countdown->raise();
    return true;
}

void TreelandMaskOverlayHost::stopRecordingCountdown()
{
    destroyRecordingCountdown();
}

void TreelandMaskOverlayHost::destroyRecordingCountdown()
{
    m_recordingCountdownActive = false;
    if (!m_countdown)
        return;
    disconnect(m_countdown, nullptr, this, nullptr);
    m_countdown->hide();
    m_countdown->deleteLater();
    m_countdown = nullptr;
}

bool TreelandMaskOverlayHost::beginRecording(const QRect &globalSelection)
{
    if (m_recordingActive || globalSelection.isEmpty())
        return m_recordingActive;

    if (m_sideBar)
        m_sideBar->hide();
    if (m_roundedCornerWidget)
        m_roundedCornerWidget->hide();
    if (m_fineAdjustTips)
        m_fineAdjustTips->hide();
    if (m_toolBar) {
        m_toolBar->hide();
        m_toolBar->setEnabled(false);
    }
    hideScrollTip();

    const QRect selection = globalSelection.normalized();

    if (m_cameraWidget) {
        m_cameraWidget->setCameraWidgetImmovable(true);
        updateCameraWidgetGeometry();
    }

    // X11 uses the tray recording plugin as the stop entry. Keep the TreeLand
    // recording frame and input pass-through, but do not create a second
    // in-overlay recording toolbar.
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (!window)
            continue;
        window->setRecordingMode(true, selection, true);
        window->clearMask();
        window->show();
        window->raise();
        window->setInputRegion(QRegion());
    }

    m_recordingActive = true;
    applyRoundedCornerRadiusToWindows();
    return true;
}

bool TreelandMaskOverlayHost::beginScroll(const QRect &globalSelection)
{
    if (m_scrollActive || m_recordingActive || globalSelection.isEmpty())
        return false;

    stopCamera();

    if (!m_toolBar || !m_sideBar)
        return false;

    if (m_roundedCornerWidget)
        m_roundedCornerWidget->hide();
    if (m_fineAdjustTips)
        m_fineAdjustTips->hide();
    hideMagnifier();
    hideScrollTip();

    const QRect selection = globalSelection.normalized();
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (!window)
            continue;
        window->setScrollMode(true, selection);
        window->clearMask();
        window->show();
        window->raise();
    }

    m_scrollSelection = selection;
    // 复用 X11 的滚动截图工具栏：切换到 scroll 子工具栏，确认键复制长图，
    // 保存键保存长图。工具栏和选区同样保留输入，选区内部则通过 input
    // region 挖空，让滚轮落到下面的页面。
    m_scrollActive = true;
    m_aiToolActive = false;
    m_toolBar->setEnabled(true);
    m_toolBar->setScrollActive(true);
    m_sideBar->hide();
    updateToolBar();
    applyScrollInputRegions();
    ensureScrollPreview();
    applyRoundedCornerRadiusToWindows();
    return true;
}

void TreelandMaskOverlayHost::setScrollPreview(const QImage &image)
{
    if (!m_scrollActive || image.isNull())
        return;
    if (!m_scrollPreview)
        ensureScrollPreview();
    if (!m_scrollPreview)
        return;

    m_scrollPreview->updateImage(image);
    if (m_scrollFrameCaptureInProgress)
        return;
    m_scrollPreview->show();
    m_scrollPreview->lower();
    if (m_toolBar && m_toolBar->isVisible())
        m_toolBar->raise();
}

void TreelandMaskOverlayHost::ensureScrollPreview()
{
    destroyScrollPreview();
    if (!m_scrollActive || m_scrollSelection.isEmpty())
        return;

    TreelandMaskWindow *owner = selectionOwnerWindow();
    if (!owner)
        return;

    const QRect localSelection =
            CoordinateMapper::globalToOutputLocal(m_scrollSelection, owner->output());
    const QSize defaultLimit(qMax(1, owner->width() / 4),
                             qMax(1, owner->height() * 7 / 10));

    m_scrollPreview = new PreviewWidget(localSelection, owner);
    m_scrollPreview->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_scrollPreview->setMaxPreviewSize(defaultLimit);
    m_scrollPreview->setScreenInfo(owner->width(), selectionPixelScale());
    m_scrollPreview->initPreviewWidget();
    m_scrollPreview->hide();
}

QRect TreelandMaskOverlayHost::widgetGlobalRect(QWidget *widget) const
{
    if (!widget)
        return {};
    QWidget *parent = widget->parentWidget();
    for (TreelandMaskWindow *window : m_windows) {
        if (window == parent) {
            return QRect(window->output().logicalGeometry.topLeft() + widget->pos(),
                         widget->size());
        }
    }
    return {};
}

void TreelandMaskOverlayHost::beginScrollFrameCapture()
{
    if (!m_scrollActive || m_scrollFrameCaptureInProgress)
        return;
    m_scrollFrameCaptureInProgress = true;
    m_scrollPreviewHiddenForCapture = false;
    m_scrollTipHiddenForCapture = false;
    m_scrollToolBarHiddenForCapture = false;

    if (m_scrollPreview && m_scrollPreview->isVisible()) {
        const QRect previewRect = widgetGlobalRect(m_scrollPreview);
        if (previewRect.intersects(m_scrollSelection)) {
            m_scrollPreview->hide();
            m_scrollPreviewHiddenForCapture = true;
        }
    }

    if (m_toolBar && m_toolBar->isVisible()) {
        const QRect toolBarRect = widgetGlobalRect(m_toolBar);
        if (toolBarRect.intersects(m_scrollSelection)) {
            m_toolBar->hide();
            m_scrollToolBarHiddenForCapture = true;
        }
    }

    if (m_scrollTip && m_scrollTip->isVisible()) {
        const QRect tipRect = widgetGlobalRect(m_scrollTip);
        if (tipRect.intersects(m_scrollSelection)) {
            m_scrollTip->hide();
            m_scrollTipHiddenForCapture = true;
        }
    }
}

void TreelandMaskOverlayHost::endScrollFrameCapture()
{
    if (!m_scrollFrameCaptureInProgress)
        return;
    m_scrollFrameCaptureInProgress = false;

    if (m_scrollPreviewHiddenForCapture && m_scrollPreview) {
        m_scrollPreview->show();
        m_scrollPreview->lower();
        m_scrollPreviewHiddenForCapture = false;
    }
    if (m_scrollToolBarHiddenForCapture && m_toolBar) {
        m_toolBar->show();
        m_toolBar->raise();
        m_scrollToolBarHiddenForCapture = false;
    }
    if (m_scrollTipHiddenForCapture && m_scrollTip) {
        m_scrollTip->show();
        m_scrollTip->raise();
        m_scrollTipHiddenForCapture = false;
    }
    if (m_scrollActive)
        applyScrollInputRegions();
}

void TreelandMaskOverlayHost::destroyScrollPreview()
{
    if (!m_scrollPreview)
        return;
    m_scrollPreview->hide();
    m_scrollPreview->deleteLater();
    m_scrollPreview = nullptr;
}

void TreelandMaskOverlayHost::ensureScrollTip()
{
    if (m_scrollTip)
        return;
    // Parent is assigned when the prompt is shown on its output window.
    m_scrollTip = new ScrollShotTip(nullptr);
    m_scrollTip->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_scrollTip->hide();
}

void TreelandMaskOverlayHost::destroyScrollTip()
{
    if (!m_scrollTip)
        return;
    m_scrollTip->hide();
    m_scrollTip->deleteLater();
    m_scrollTip = nullptr;
    m_scrollTipHiddenForCapture = false;
}

QPoint TreelandMaskOverlayHost::scrollTipPosition(const QSize &tipSize,
                                                   TreelandMaskWindow *owner) const
{
    if (!owner || tipSize.isEmpty())
        return {};
    const QRect selection = (m_scrollSelection.isEmpty() ? m_selection : m_scrollSelection)
            .normalized();
    const QRect toolbarRect = m_toolBar ? m_toolBar->geometry() : QRect();
    return Dsr::Screenshot::scrollTipPosition(owner->size(),
                                             selection,
                                             owner->output().logicalGeometry,
                                             toolbarRect,
                                             tipSize,
                                             selectionPixelScale());
}

void TreelandMaskOverlayHost::showScrollTip(ScrollTipKind kind)
{
    if (kind == ScrollTipKind::None) {
        hideScrollTip();
        return;
    }

    const QRect selection = (m_scrollSelection.isEmpty() ? m_selection : m_scrollSelection)
            .normalized();
    TreelandMaskWindow *owner = windowForGlobalPoint(selection.center());
    if (!owner)
        owner = selectionOwnerWindow();
    if (!owner)
        return;

    ensureScrollTip();
    if (!m_scrollTip)
        return;
    if (m_scrollTip->parentWidget() != owner)
        m_scrollTip->setParent(owner);

    m_scrollTip->showTip(tipTypeFor(kind));

    QPixmap background;
    for (const OutputFrame &frame : m_frozenFrames.outputs) {
        if (frame.output.outputId != owner->output().outputId || frame.image.isNull())
            continue;
        const QImage scaled = frame.image.scaled(owner->size(),
                                                 Qt::IgnoreAspectRatio,
                                                 Qt::SmoothTransformation);
        background = QPixmap::fromImage(scaled);
        break;
    }
    if (background.isNull()) {
        background = QPixmap(owner->size());
        background.fill(QColor(0, 0, 0, 160));
    }
    m_scrollTip->setBackgroundPixmap(background, m_frozenFrames.virtualDesktopRect.topLeft());
    m_scrollTip->move(scrollTipPosition(m_scrollTip->size(), owner));
    m_scrollTip->show();
    m_scrollTip->raise();
    m_scrollTipHiddenForCapture = false;
    if (m_scrollActive)
        applyScrollInputRegions();
}

void TreelandMaskOverlayHost::hideScrollTip()
{
    if (m_scrollTip)
        m_scrollTip->hide();
    m_scrollTipHiddenForCapture = false;
    if (m_scrollActive)
        applyScrollInputRegions();
}

void TreelandMaskOverlayHost::finishScroll(bool restoreSelectionUi)
{
    destroyScrollPreview();
    destroyScrollTip();
    m_scrollFrameCaptureInProgress = false;
    m_scrollPreviewHiddenForCapture = false;
    m_scrollTipHiddenForCapture = false;
    m_scrollToolBarHiddenForCapture = false;
    if (!m_scrollActive) {
        m_scrollSelection = QRect();
        return;
    }

    m_scrollActive = false;
    m_aiToolActive = false;
    if (m_toolBar) {
        m_toolBar->setScrollActive(false);
        m_toolBar->hide();
        m_toolBar->setEnabled(false);
    }
    if (m_sideBar)
        m_sideBar->hide();
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (!window)
            continue;
        if (restoreSelectionUi) {
            window->setScrollMode(false);
        } else {
            // The save path keeps the live desktop dimmed under the result
            // preview but drops the dashed frame, matching X11's
            // m_isSaveScrollShot behavior. Re-entering the screenshot mask
            // here would flash the frozen frame and rounded corners.
            window->setScrollMode(true, m_scrollSelection, false);
        }
        window->resetInputRegion();
    }
    m_scrollSelection = QRect();
    if (restoreSelectionUi)
        updateRoundedCornerWidget();
}

bool TreelandMaskOverlayHost::isScrollActive() const
{
    return m_scrollActive;
}

void TreelandMaskOverlayHost::applyScrollInputRegions()
{
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (!window)
            continue;
        const QRect localSelection =
                CoordinateMapper::globalToOutputLocal(m_scrollSelection,
                                                      window->output())
                        .intersected(window->rect());
        if (localSelection.isEmpty()) {
            window->setInputRegion(QRegion());
            continue;
        }
        QList<QRect> interactiveRects;
        const auto appendInteractiveWidget = [&interactiveRects, window](QWidget *widget) {
            if (!widget || !widget->isVisible() || widget->parentWidget() != window)
                return;
            interactiveRects.append(QRect(window->output().logicalGeometry.topLeft()
                                                  + widget->pos(),
                                          widget->size()));
        };
        appendInteractiveWidget(m_toolBar);
        appendInteractiveWidget(m_sideBar);
        appendInteractiveWidget(m_scrollTip);
        window->setInputRegion(scrollInputRegion(window->rect(),
                                                 window->output(),
                                                 m_scrollSelection,
                                                 interactiveRects));
    }
}

void TreelandMaskOverlayHost::finishRecording()
{
    stopRecordingCountdown();
    stopCamera();
    if (!m_recordingActive)
        return;
    m_recordingActive = false;
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (!window)
            continue;
        window->setRecordingMode(false);
        window->resetInputRegion();
        window->clearMask();
        window->hide();
    }
    setRecordingControlsActive(false);
    if (m_toolBar) {
        m_toolBar->hide();
        m_toolBar->setEnabled(false);
    }
    updateRoundedCornerWidget();
    updateFineAdjustTips();
}

bool TreelandMaskOverlayHost::isRecordingActive() const
{
    return m_recordingActive;
}

void TreelandMaskOverlayHost::setRecordingControlsActive(bool active)
{
    if (m_toolBar)
        m_toolBar->setRecordingActive(active);
}

void TreelandMaskOverlayHost::close()
{
    destroyCamera();
    stopRecordingCountdown();
    finishScroll();
    finishRecording();
    hideMagnifier();
    // Mask windows are destroyed asynchronously below. Release the magnifier
    // now so it cannot outlive its parent and leave m_magnifier dangling.
    delete m_magnifier;
    m_magnifier = nullptr;
    m_inputReadyPending = false;
    m_prepared = false;
    // close() can run from a toolbar button's clicked handler (Save, Cancel,
    // Confirm).  Destroying the toolbar host synchronously invalidates the
    // object currently executing that handler and can crash in the remaining
    // button-release dispatch.  Hide and disarm the UI immediately, then let
    // the event loop delete the window/host objects once the signal stack has
    // unwound.
    ToolBar *toolBar = m_toolBar;
    SideBar *sideBar = m_sideBar;
    ToolBarHost *toolBarHost = m_toolBarHost;
    m_toolBar = nullptr;
    m_sideBar = nullptr;
    m_toolBarHost = nullptr;

    if (toolBar) {
        toolBar->hide();
        toolBar->setEnabled(false);
        if (!toolBar->parent())
            toolBar->deleteLater();
    }
    if (sideBar) {
        sideBar->hide();
        sideBar->setEnabled(false);
    }
    if (toolBarHost) {
        disconnect(toolBarHost, nullptr, this, nullptr);
        toolBarHost->deleteLater();
    }
    if (m_roundedCornerWidget) {
        m_roundedCornerWidget->hide();
        m_roundedCornerWidget->deleteLater();
        m_roundedCornerWidget = nullptr;
    }
    if (m_fineAdjustTips) {
        m_fineAdjustTips->hide();
        m_fineAdjustTips->deleteLater();
        m_fineAdjustTips = nullptr;
    }
    for (TreelandMaskWindow *window : m_windows) {
        if (!window)
            continue;
        window->closeSilently();
        window->deleteLater();
    }
    m_windows.clear();
    m_annotationEditor->clearViews();
    m_selection = QRect();
    m_finalized = false;
    m_recordModeActive = false;
    m_hintsVisible = false;
    m_toolBarManuallyMoved = false;
    m_prepared = false;
}

TreelandMaskWindow *TreelandMaskOverlayHost::selectionOwnerWindow() const
{
    QList<QRect> outputGeometries;
    outputGeometries.reserve(m_windows.size());
    for (TreelandMaskWindow *window : m_windows) {
        outputGeometries.append(window ? window->output().logicalGeometry : QRect());
    }
    const int ownerIndex = SelectionOverlayGeometry::largestSelectionIntersectionIndex(
            m_selection, outputGeometries);
    return ownerIndex >= 0 ? m_windows.value(ownerIndex) : nullptr;
}

void TreelandMaskOverlayHost::ensureCameraMonitor()
{
    if (m_cameraMonitor)
        return;

    static bool v4l2CoreInitialized = false;
    if (!v4l2CoreInitialized) {
        initializeCameraLibraries();
        v4l2core_init();
        v4l2CoreInitialized = true;
    }

    m_cameraMonitor = new DevNumMonitor();
    m_cameraMonitor->setParent(this);
    connect(m_cameraMonitor, &DevNumMonitor::existDevice,
            this, [this](bool available) {
        if (!available) {
            if (m_cameraSelected)
                stopCamera();
        } else if (m_cameraSelected && m_cameraWidget) {
            if (!m_cameraDeviceName.isEmpty()
                    && m_cameraMonitor
                    && !m_cameraMonitor->isDevicePresent(m_cameraDeviceName)) {
                qCWarning(dsrApp) << "TreeLand recording: selected camera removed:"
                                  << m_cameraDeviceName;
                stopCamera();
            } else {
                const QString availableDevice = m_cameraMonitor
                        ? m_cameraMonitor->availableCamera()
                        : QString();
                if (!availableDevice.isEmpty()
                        && availableDevice != m_cameraDeviceName) {
                    m_cameraDeviceName = availableDevice;
                    m_cameraWidget->setDevcieName(availableDevice);
                }
                if (!m_cameraDeviceName.isEmpty()
                        && !m_cameraWidget->getCameraStatus()) {
                    if (m_cameraMonitor)
                        m_cameraMonitor->setCanUse(false);
                    updateCameraWidgetGeometry(true);
                }
            }
        }
        if (m_toolBar)
            m_toolBar->setCameraDeviceEnable(available);
    });
    m_cameraMonitor->setWatch(true);
}

void TreelandMaskOverlayHost::toggleCamera(bool enabled)
{
    if (m_cameraSelected == enabled) {
        if (enabled)
            updateCameraWidgetGeometry(true);
        return;
    }

    if (!enabled) {
        stopCamera();
        return;
    }

    // Match X11: the camera can be enabled before the region is selected.
    // Keep the button selected and let later selection updates place the
    // preview once a usable capture region exists.
    if (!m_recordModeActive || m_windows.isEmpty()) {
        stopCamera();
        return;
    }

    ensureCameraMonitor();
    if (!m_cameraWidget) {
        m_cameraWidget = new CameraWidget();
        m_cameraWidget->initUI();
    }

    const QString deviceName = m_cameraMonitor
            ? m_cameraMonitor->availableCamera()
            : QString();
    m_cameraDeviceName = deviceName;
    m_cameraWidget->setDevcieName(deviceName);
    m_cameraWidget->setCameraWidgetImmovable(false);
    m_cameraSelected = true;
    if (m_cameraMonitor && !m_cameraDeviceName.isEmpty())
        m_cameraMonitor->setCanUse(false);

    updateCameraWidgetGeometry(true);
}

bool TreelandMaskOverlayHost::updateCameraWidgetGeometry(bool resetPosition)
{
    if (!m_cameraSelected || !m_cameraWidget)
        return false;

    if (m_selection.isEmpty() || m_windows.isEmpty()) {
        m_cameraWidget->hide();
        return false;
    }

    TreelandMaskWindow *owner = selectionOwnerWindow();
    if (!owner) {
        m_cameraWidget->hide();
        return false;
    }

    const QRect outputGeometry = owner->output().logicalGeometry.normalized();
    const QRect cameraRegion = m_selection.normalized().intersected(outputGeometry);
    if (cameraRegion.isEmpty()) {
        m_cameraWidget->hide();
        return false;
    }

    const QPoint outputOrigin = outputGeometry.topLeft();
    const QRect previousRegion(m_cameraWidget->getRecordX(),
                               m_cameraWidget->getRecordY(),
                               m_cameraWidget->getRecordWidth(),
                               m_cameraWidget->getRecordHeight());
    const CameraWidget::Position position = previousRegion.size().isEmpty()
            ? CameraWidget::Position::rightBottom
            : m_cameraWidget->postion();
    const bool reparented = m_cameraWidget->parentWidget() != owner;
    if (reparented)
        m_cameraWidget->setParent(owner);
    m_cameraWidget->setParentGlobalOffset(outputOrigin);

    const QSize targetSize = cameraWidgetSizeForSelection(cameraRegion);
    const bool reanchor = resetPosition || reparented
            || previousRegion.size() != cameraRegion.size();

    int globalX = 0;
    int globalY = 0;
    if (reanchor) {
        switch (position) {
        case CameraWidget::Position::leftTop:
            globalX = cameraRegion.left();
            globalY = cameraRegion.top();
            break;
        case CameraWidget::Position::leftBottom:
            globalX = cameraRegion.left();
            globalY = cameraRegion.bottom() - targetSize.height() + 1;
            break;
        case CameraWidget::Position::rightTop:
            globalX = cameraRegion.right() - targetSize.width() + 1;
            globalY = cameraRegion.top();
            break;
        case CameraWidget::Position::rightBottom:
            globalX = cameraRegion.right() - targetSize.width() + 1;
            globalY = cameraRegion.bottom() - targetSize.height() + 1;
            break;
        }
    } else {
        const QPoint currentGlobal = m_cameraWidget->mapToGlobal(QPoint(0, 0));
        const QPoint delta = cameraRegion.topLeft() - previousRegion.topLeft();
        globalX = currentGlobal.x() + delta.x();
        globalY = currentGlobal.y() + delta.y();
    }

    globalX = qBound(cameraRegion.left(),
                     globalX,
                     qMax(cameraRegion.left(), cameraRegion.right() - targetSize.width() + 1));
    globalY = qBound(cameraRegion.top(),
                     globalY,
                     qMax(cameraRegion.top(), cameraRegion.bottom() - targetSize.height() + 1));

    m_cameraWidget->resize(targetSize);
    m_cameraWidget->setRecordRect(cameraRegion.x(),
                                  cameraRegion.y(),
                                  cameraRegion.width(),
                                  cameraRegion.height());
    m_cameraWidget->showAt(QPoint(globalX - outputOrigin.x(), globalY - outputOrigin.y()));
    m_cameraWidget->lower();
    if (!m_cameraWidget->getCameraStatus() && !m_cameraDeviceName.isEmpty())
        m_cameraWidget->cameraStart();
    return true;
}

void TreelandMaskOverlayHost::stopCamera()
{
    if (m_cameraWidget) {
        if (m_cameraWidget->getCameraStatus())
            m_cameraWidget->cameraStop();
        m_cameraWidget->hide();
        m_cameraWidget->setCameraWidgetImmovable(false);
    }
    m_cameraDeviceName.clear();
    m_cameraSelected = false;
    if (m_cameraMonitor)
        m_cameraMonitor->setCanUse(true);
    if (m_toolBar)
        m_toolBar->setVideoButtonInit();
}

void TreelandMaskOverlayHost::destroyCamera()
{
    stopCamera();
    delete m_cameraWidget;
    m_cameraWidget = nullptr;
    if (m_cameraMonitor) {
        m_cameraMonitor->setWatch(false);
        delete m_cameraMonitor;
        m_cameraMonitor = nullptr;
    }
}

void TreelandMaskOverlayHost::ensureToolBar()
{
    if (m_windows.isEmpty() || m_toolBar)
        return;

    QWidget *anchor = m_windows.first();
    m_toolBar = new ToolBar(anchor);
    m_sideBar = new SideBar(anchor);
    m_toolBarHost = new TreelandToolBarHost(this, anchor);

    m_toolBar->initToolBar(m_toolBarHost);
    m_sideBar->initSideBar(m_toolBarHost);
    m_toolBar->hide();
    m_sideBar->hide();
}

void TreelandMaskOverlayHost::ensureSelectionWidgets()
{
    if (m_windows.isEmpty() || (m_roundedCornerWidget && m_fineAdjustTips))
        return;

    QWidget *anchor = m_windows.first();
    if (!m_roundedCornerWidget) {
        m_roundedCornerWidget = new RoundedCornerWidget(anchor);
        connect(m_roundedCornerWidget, &RoundedCornerWidget::radiusChanged,
                this, [this](int radius) {
            applyRoundedCornerRadiusToWindows();
            emit roundedCornerRadiusChanged(radius);
            updateFineAdjustTips();
        });
        connect(m_roundedCornerWidget, &RoundedCornerWidget::selectionSizeChanged,
                this, [this](int width, int height) {
            emit selectionSizeChangeRequested(width, height, selectionPixelScale());
        });
        connect(m_roundedCornerWidget, &RoundedCornerWidget::ratioChanged,
                this, [this](int width, int height) {
            emit selectionRatioChangeRequested(width, height);
        });
        connect(m_roundedCornerWidget, &RoundedCornerWidget::panelExpandedChanged,
                this, [this](bool) {
            updateToolBar();
            updateFineAdjustTips();
        });
        connect(m_roundedCornerWidget, &RoundedCornerWidget::groupMoved,
                this, [this] {
            updateToolBar();
            updateFineAdjustTips();
        });
        applyRoundedCornerRadiusToWindows();
        emit roundedCornerRadiusChanged(m_roundedCornerWidget->radius());
        m_roundedCornerWidget->hide();
    }

    if (!m_fineAdjustTips) {
        m_fineAdjustTips = new FineAdjustTips(anchor);
        m_fineAdjustTips->hide();
    }
}

TreelandMaskWindow *TreelandMaskOverlayHost::windowForGlobalPoint(
        const QPoint &globalPos) const
{
    for (TreelandMaskWindow *window : m_windows) {
        if (window && window->output().logicalGeometry.contains(globalPos))
            return window;
    }

    const QString primaryName = QGuiApplication::primaryScreen()
            ? QGuiApplication::primaryScreen()->name()
            : QString();
    for (TreelandMaskWindow *window : m_windows) {
        if (window && window->output().outputId == primaryName)
            return window;
    }
    return m_windows.value(0);
}

qreal TreelandMaskOverlayHost::selectionPixelScale() const
{
    qreal scale = 1.0;
    for (const OutputFrame &frame : m_frozenFrames.outputs) {
        if (frame.pixelScale <= 0.0)
            continue;
        if (m_selection.isEmpty()
                || m_selection.intersects(frame.output.logicalGeometry)) {
            scale = qMax(scale, frame.pixelScale);
        }
    }
    return scale;
}

void TreelandMaskOverlayHost::updateRoundedCornerWidget()
{
    applyRoundedCornerRadiusToWindows();
    if (!m_roundedCornerWidget)
        return;

    // Record mode and scroll mode use a rectangular capture area. Clearing the
    // radius here makes the transition immediate; waiting for the first
    // recording frame leaves rounded corners visible on screen.
    applyRoundedCornerRadiusToWindows();

    if (!m_finalized || m_selection.isEmpty()
            || m_recordingActive || m_recordModeActive || m_scrollActive) {
        m_roundedCornerWidget->hide();
        return;
    }

    TreelandMaskWindow *active = selectionOwnerWindow();
    if (!active) {
        m_roundedCornerWidget->hide();
        return;
    }

    if (m_roundedCornerWidget->parentWidget() != active)
        m_roundedCornerWidget->setParent(active);

    const QRect localSelection =
            m_selection.translated(-active->output().logicalGeometry.topLeft());
    const qreal scale = selectionPixelScale();
    m_roundedCornerWidget->setSelectionSize(
            qMax(1, qRound(localSelection.width() * scale)),
            qMax(1, qRound(localSelection.height() * scale)));
    m_roundedCornerWidget->followSelection(localSelection, active->rect());
    m_roundedCornerWidget->show();
    m_roundedCornerWidget->raise();
}

void TreelandMaskOverlayHost::applyRoundedCornerRadiusToWindows()
{
    // Recording always uses a rectangular region. Hide the corner editor when
    // record mode is selected, but also clear the radius painted by every mask
    // window so the region becomes rectangular before the countdown starts.
    // Scroll capture uses the same rectangular contract for its preview.
    const int radius = (m_recordingActive || m_recordModeActive || m_scrollActive
                        || !m_roundedCornerWidget)
            ? 0
            : m_roundedCornerWidget->radius();
    for (TreelandMaskWindow *window : std::as_const(m_windows)) {
        if (window)
            window->setRoundedCornerRadius(radius);
    }
}

void TreelandMaskOverlayHost::updateFineAdjustTips()
{
    if (!m_fineAdjustTips)
        return;

    if (!m_hintsVisible || m_recordingActive || m_recordModeActive
            || m_annotationToolActive) {
        m_fineAdjustTips->hide();
        return;
    }

    TreelandMaskWindow *owner = m_hintsSelectionMode
            ? selectionOwnerWindow()
            : windowForGlobalPoint(m_globalCursor);
    if (!owner) {
        m_fineAdjustTips->hide();
        return;
    }

    if (m_fineAdjustTips->parentWidget() != owner)
        m_fineAdjustTips->setParent(owner);

    m_fineAdjustTips->setMode(m_hintsSelectionMode ? FineAdjustTips::SelectionMode
                                                   : FineAdjustTips::CursorMode);
    m_fineAdjustTips->setResizeEnabled(
            !(m_roundedCornerWidget && m_roundedCornerWidget->isRatioLocked()));
    m_fineAdjustTips->dockToBottomLeft();

    const QRect tipsRect(m_fineAdjustTips->pos(), m_fineAdjustTips->size());
    const QRect localSelection =
            m_selection.translated(-owner->output().logicalGeometry.topLeft());
    QRect blockedRect;
    // Match MainWindow::updateFineAdjustTips(): during the first drag the
    // selection is not finalized yet, but the growing selection rectangle
    // must already hide the hint as soon as it reaches the panel.
    const bool selectionDrag = !m_finalized && !m_selection.isEmpty();
    if ((m_hintsSelectionMode || selectionDrag) && !m_selection.isEmpty()) {
        blockedRect = localSelection;
    } else if (m_globalCursor.x() >= 0 && m_globalCursor.y() >= 0) {
        blockedRect = QRect(m_globalCursor
                                    - owner->output().logicalGeometry.topLeft(),
                            QSize(1, 1));
    }

    // The hint panel is low-priority UI and must not cover the toolbar or the
    // rounded-corner/size controls (which can move near the bottom-left corner
    // for short taskbar selections).
    QRect occupiedControls;
    if (m_toolBar && m_toolBar->isVisible() && m_toolBar->parentWidget() == owner) {
        occupiedControls |= m_toolBar->geometry();
    }
    if (m_roundedCornerWidget && m_roundedCornerWidget->isVisible()
            && m_roundedCornerWidget->parentWidget() == owner
            && !m_selection.isEmpty()) {
        occupiedControls |= m_roundedCornerWidget->occupiedPlateRect(
                localSelection, owner->rect());
    }
    if (tipsRect.intersects(blockedRect)
            || (!occupiedControls.isEmpty() && tipsRect.intersects(occupiedControls))) {
        m_fineAdjustTips->hide();
        return;
    }

    m_fineAdjustTips->show();
    m_fineAdjustTips->raise();
}

void TreelandMaskOverlayHost::updateMagnifier()
{
    // Keep magnifier visibility aligned with X11: it is available while the
    // toolbar is hidden (initial selection and resize/move drag), but not
    // while editing annotations or after the selection becomes ready.
    const bool shouldShow = m_hintsVisible
            && !m_finalized
            && !m_annotationToolActive
            && !m_recordingActive
            && !m_recordModeActive
            && m_hasGlobalCursor;
    if (!shouldShow) {
        hideMagnifier();
        return;
    }

    TreelandMaskWindow *owner = windowForGlobalPoint(m_globalCursor);
    if (!owner) {
        hideMagnifier();
        return;
    }

    const OutputFrame *source = nullptr;
    for (const OutputFrame &frame : m_frozenFrames.outputs) {
        if (frame.output.outputId == owner->output().outputId) {
            source = &frame;
            break;
        }
    }
    if (!source || source->image.isNull()) {
        hideMagnifier();
        return;
    }

    if (!m_magnifier)
        m_magnifier = new ZoomIndicator(owner, false, true);
    else if (m_magnifier->parentWidget() != owner)
        m_magnifier->setParent(owner);

    const QPoint localCursor = m_globalCursor - owner->output().logicalGeometry.topLeft();
    const qreal scale = source->pixelScale > 0.0 ? source->pixelScale : 1.0;
    const QPoint imageCursor(
            qBound(0, qFloor(localCursor.x() * scale), source->image.width() - 1),
            qBound(0, qFloor(localCursor.y() * scale), source->image.height() - 1));
    m_magnifier->setSourceImage(source->image);
    m_magnifier->setCursorPos(imageCursor);
    m_magnifier->setScreenPos(m_globalCursor);

    int magnifierX = localCursor.x() + MagnifierOffset;
    if (magnifierX + ZoomIndicator::PANEL_WIDTH > owner->width())
        magnifierX = localCursor.x() - MagnifierOffset - ZoomIndicator::PANEL_WIDTH;
    magnifierX = qBound(0, magnifierX,
                        qMax(0, owner->width() - ZoomIndicator::PANEL_WIDTH));

    int magnifierY = localCursor.y() + MagnifierOffset;
    if (magnifierY + ZoomIndicator::PANEL_HEIGHT > owner->height())
        magnifierY = localCursor.y() - MagnifierOffset - ZoomIndicator::PANEL_HEIGHT;
    magnifierY = qBound(0, magnifierY,
                        qMax(0, owner->height() - ZoomIndicator::PANEL_HEIGHT));

    m_magnifier->showMagnifier(QPoint(magnifierX, magnifierY));
    m_magnifier->raise();
}

void TreelandMaskOverlayHost::hideMagnifier()
{
    if (m_magnifier)
        m_magnifier->hideMagnifier();
}

void TreelandMaskOverlayHost::updateToolBar()
{
    if (m_recordingActive || m_recordingCountdownActive) {
        if (m_toolBar)
            m_toolBar->hide();
        if (m_sideBar)
            m_sideBar->hide();
        return;
    }
    if (!m_toolBar || !m_sideBar || !m_finalized || m_selection.isEmpty()) {
        if (m_toolBar)
            m_toolBar->hide();
        if (m_sideBar)
            m_sideBar->hide();
        return;
    }

    TreelandMaskWindow *active = selectionOwnerWindow();
    if (!active)
        return;

    if (m_toolBar->parentWidget() != active) {
        m_toolBar->setParent(active);
        m_sideBar->setParent(active);
        if (m_toolBarHost)
            m_toolBarHost->setAnchorWidget(active);
    }

    const QRect localSelection = m_selection.translated(-active->output().logicalGeometry.topLeft());
    if (m_aiToolActive || (m_annotationToolActive && !m_scrollActive)) {
        // Selection interaction temporarily hides the tool bars. Restore the
        // active annotation options when the selection becomes ready again.
        m_sideBar->showWidget();
        m_sideBar->show();
    }
    m_toolBar->showWidget();
    m_toolBar->adjustSize();

    // X11 keeps the user's manual toolbar position for the rest of the
    // session. Only automatic placement participates in rounded-corner group
    // avoidance.
    if (!m_toolBarManuallyMoved) {
        const QSize toolBarSize = m_toolBar->size();

        int toolBarX = localSelection.center().x() - toolBarSize.width() / 2;
        toolBarX = qBound(ToolBarMargin,
                          toolBarX,
                          qMax(ToolBarMargin, active->width() - toolBarSize.width() - ToolBarMargin));
        int toolBarY = localSelection.top() - toolBarSize.height() - ToolBarGap;
        if (toolBarY < ToolBarMargin)
            toolBarY = localSelection.bottom() + ToolBarGap;
        toolBarY = qBound(ToolBarMargin,
                          toolBarY,
                          qMax(ToolBarMargin, active->height() - toolBarSize.height() - ToolBarMargin));

        if (m_roundedCornerWidget && m_roundedCornerWidget->isVisible()) {
            const QRect cornerObstacle =
                    m_roundedCornerWidget->occupiedPlateRect(localSelection, active->rect());
            const QRect resolved = SelectionOverlayGeometry::toolbarRectAvoidingCornerGroup(
                    QRect(QPoint(toolBarX, toolBarY), toolBarSize),
                    localSelection,
                    cornerObstacle,
                    active->rect(),
                    ToolBarGap);
            if (resolved.isValid()) {
                toolBarX = resolved.x();
                toolBarY = resolved.y();
            }
        }
        m_toolBar->showAt(QPoint(toolBarX, toolBarY));
    }
    m_toolBar->raise();
    if (m_sideBar->isVisible()) {
        // Keep the full DFloatingWidget geometry. SideBarWidget reserves a 6px
        // shadow/rounded-corner margin around its contents; shrinking the
        // wrapper to contentsRect clips the right and bottom rounded corners.
        const QSize sideBarSize = m_sideBar->size();
        int sideBarX = m_toolBar->x();
        if (m_sideBarTool == QLatin1String("effect")) {
            sideBarX += m_toolBar->width() - sideBarSize.width();
        } else if (m_sideBarTool == QLatin1String("aiassistant")) {
            const QRect button = m_toolBar->getAiButtonGlobalRect();
            if (button.isValid())
                sideBarX = active->mapFromGlobal(button.center()).x() - sideBarSize.width() / 2;
        } else if (m_sideBarTool != QLatin1String("gio")
                   && m_sideBarTool != QLatin1String("rectangle")
                   && m_sideBarTool != QLatin1String("oval")) {
            const int buttonX = m_toolBar->getFuncSubToolX(m_sideBarTool);
            if (buttonX >= 0)
                sideBarX += buttonX;
        }
        sideBarX = qBound(0, sideBarX, qMax(0, active->width() - sideBarSize.width()));

        // Expand away from the selection, as X11 does, unless that side is clipped.
        const int above = m_toolBar->y() - sideBarSize.height() - SideBarSpacing;
        const int below = m_toolBar->y() + m_toolBar->height() + SideBarSpacing;
        const int maxY = qMax(0, active->height() - sideBarSize.height());
        const bool preferAbove = m_toolBar->y() < localSelection.top();
        int sideBarY = preferAbove ? above : below;
        if (sideBarY < 0 || sideBarY > maxY)
            sideBarY = preferAbove ? below : above;
        sideBarY = qBound(0, sideBarY, maxY);
        m_sideBar->showAt(QPoint(sideBarX, sideBarY));
        m_sideBar->raise();
    }
    if (m_scrollActive)
        applyScrollInputRegions();
}

void TreelandMaskOverlayHost::handleToolChanged(const QString &tool)
{
    if (!m_sideBar || !m_annotationEditor)
        return;
    if (tool.isEmpty()) {
        // Match X11: clicking the active annotation tool again exits drawing
        // mode, keeps existing annotations, and restores normal selection
        // interaction.
        m_annotationToolActive = false;
        m_aiToolActive = false;
        m_sideBarTool.clear();
        m_annotationEditor->setTool(AnnotationTool::Pointer);
        m_sideBar->hide();
        updateToolBar();
        updateFineAdjustTips();
        updateMagnifier();
        return;
    }
    if (tool == QStringLiteral("aiassistant")) {
        m_sideBarTool = tool;
        m_aiToolActive = true;
        m_annotationToolActive = false;
        m_annotationEditor->setTool(AnnotationTool::Pointer);
        m_sideBar->changeShotToolFunc(tool);
        m_sideBar->showWidget();
        m_sideBar->show();
        updateToolBar();
        updateFineAdjustTips();
        updateMagnifier();
        return;
    }
    if (!isTreeLandAnnotationTool(tool))
        return;

    m_annotationToolActive = true;
    m_aiToolActive = false;
    m_sideBarTool = tool;
    if (m_roundedCornerWidget)
        m_roundedCornerWidget->collapsePanels();
    m_sideBar->showWidget();
    m_sideBar->changeShotToolFunc(tool);
    m_sideBar->show();

    if (tool == "gio") {
        const QString shape = ConfigSettings::instance()->getValue("shape", "current").toString();
        m_annotationEditor->setTool(shape == QStringLiteral("oval")
                                             ? AnnotationTool::Ellipse
                                             : AnnotationTool::Rectangle);
    } else if (tool == "rectangle") {
        m_annotationEditor->setTool(AnnotationTool::Rectangle);
    } else if (tool == "oval") {
        m_annotationEditor->setTool(AnnotationTool::Ellipse);
    } else if (tool == "line") {
        m_annotationEditor->setTool(AnnotationTool::Line);
    } else if (tool == "arrow") {
        m_annotationEditor->setTool(AnnotationTool::Arrow);
    } else if (tool == "pen") {
        m_annotationEditor->setTool(AnnotationTool::Pen);
    } else if (tool == "effect") {
        ensureEffectSource();
        m_annotationEditor->setTool(AnnotationTool::Effect);
    } else if (tool == "sequence") {
        m_annotationEditor->setTool(AnnotationTool::Sequence);
    } else if (tool == "text") {
        m_annotationEditor->setTool(AnnotationTool::Text);
    }

    updateToolBar();
    updateFineAdjustTips();
    updateMagnifier();
}

void TreelandMaskOverlayHost::handleToolShortcut(const QString &tool)
{
    if (!m_toolBar || !m_toolBar->isVisible() || !m_toolBar->isEnabled())
        return;

    if (tool == QLatin1String("option")) {
        if (!Utils::is3rdInterfaceStart || m_recordModeActive || m_scrollActive)
            m_toolBar->shapeClickedFromMain(tool);
        return;
    }
    if (m_recordModeActive) {
        if (tool == QLatin1String("camera") || tool == QLatin1String("keyBoard"))
            m_toolBar->shapeClickedFromMain(tool);
        return;
    }

    const bool scrollTool = tool == QLatin1String("aiassistant") || tool == QLatin1String("ocr")
            || tool == QLatin1String("tableRecogn");
    if (m_scrollActive && !scrollTool)
        return;
    if (Utils::is3rdInterfaceStart && (scrollTool || tool == QLatin1String("pinScreenshots")
            || tool == QLatin1String("scrollShot")))
        return;
#ifndef OCR_SCROLL_FLAGE_ON
    if (tool == QLatin1String("ocr") || tool == QLatin1String("scrollShot"))
        return;
#endif
#ifndef DSR_HAVE_TABLE_RECOGNIZER
    if (tool == QLatin1String("tableRecogn"))
        return;
#endif
    if (tool != QLatin1String("camera") && tool != QLatin1String("keyBoard"))
        m_toolBar->shapeClickedFromMain(tool);
}

void TreelandMaskOverlayHost::handleArrowShortcut(Qt::Key key, Qt::KeyboardModifiers modifiers)
{
    if (m_recordModeActive || m_scrollActive)
        return;

    QString direction;
    QPoint delta;
    switch (key) {
    case Qt::Key_Left: direction = Direction::LEFT; delta = QPoint(-1, 0); break;
    case Qt::Key_Right: direction = Direction::RIGHT; delta = QPoint(1, 0); break;
    case Qt::Key_Up: direction = Direction::UP; delta = QPoint(0, -1); break;
    case Qt::Key_Down: direction = Direction::DOWN; delta = QPoint(0, 1); break;
    default: return;
    }

    if (m_annotationEditor->hasSelectedContent()) {
        if (modifiers.testFlag(Qt::ControlModifier))
            direction.prepend(modifiers.testFlag(Qt::ShiftModifier) ? QStringLiteral("Ctrl+Shift+")
                                                                   : QStringLiteral("Ctrl+"));
        m_annotationEditor->adjustSelected(direction);
    } else if (modifiers == Qt::NoModifier) {
        if (!m_annotationToolActive)
            emit selectionMoveRequested(delta);
    } else if (!m_roundedCornerWidget || !m_roundedCornerWidget->isRatioLocked()) {
        emit selectionResizeRequested(key, modifiers);
    }
}

void TreelandMaskOverlayHost::showShortcutPanel()
{
    const QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen || m_recordingCountdownActive)
        return;
    const QPoint center = screen->geometry().center();
    const QString position = QStringLiteral("-p=%1,%2").arg(center.x()).arg(center.y());
    Shortcut shortcuts;
    QProcess::startDetached(QStringLiteral("deepin-shortcut-viewer"),
                            {QStringLiteral("-j=") + shortcuts.toStr(), position});
}

void TreelandMaskOverlayHost::showHelp()
{
    if (m_recordingCountdownActive || !Dtk::Gui::DGuiApplicationHelper::instance()->hasUserManual())
        return;
    QDBusInterface manual(QStringLiteral("com.deepin.Manual.Open"),
                          QStringLiteral("/com/deepin/Manual/Open"),
                          QStringLiteral("com.deepin.Manual.Open"));
    if (manual.isValid()) {
        manual.asyncCall(QStringLiteral("ShowManual"), QStringLiteral("deepin-screen-recorder"));
        emit cancelRequested();
    }
}

void TreelandMaskOverlayHost::ensureEffectSource()
{
    if (m_effectSourceReady || m_frozenFrames.isEmpty() || !m_annotationEditor)
        return;

    // Effect annotations need the unfiltered frozen desktop as their source.
    // Compose it lazily so ordinary rectangle/text screenshots do not pay for
    // a full virtual-desktop image that they never use.
    ScreenshotExportService exportService;
    const Result effectSource = exportService.render(m_frozenFrames,
                                                     m_frozenFrames.virtualDesktopRect,
                                                     nullptr);
    if (!effectSource.isValid())
        return;

    m_annotationEditor->setEffectSourceImage(effectSource.image);
    m_effectSourceReady = true;
}

void TreelandMaskOverlayHost::undoAnnotation()
{
    if (m_annotationEditor)
        m_annotationEditor->undo();
}

void TreelandMaskOverlayHost::destroyWindows()
{
    destroyRecordingCountdown();
    destroyCamera();
    destroyScrollPreview();
    destroyScrollTip();
    hideMagnifier();
    delete m_magnifier;
    m_magnifier = nullptr;

    if (m_toolBar)
        m_toolBar->hide();
    if (m_sideBar)
        m_sideBar->hide();

    delete m_roundedCornerWidget;
    m_roundedCornerWidget = nullptr;
    delete m_fineAdjustTips;
    m_fineAdjustTips = nullptr;

    m_annotationEditor->clearViews();
    for (TreelandMaskWindow *window : m_windows) {
        if (!window)
            continue;
        window->closeSilently();
        delete window;
    }
    m_windows.clear();
    m_selection = QRect();
    m_frozenFrames = FrozenFrameSet();
    m_effectSourceReady = false;
    m_finalized = false;
    m_recordingActive = false;
    m_recordModeActive = false;
    m_hintsVisible = false;
    m_hintsSelectionMode = false;
    m_hasGlobalCursor = false;
    m_toolBarManuallyMoved = false;
    m_annotationToolActive = false;
    m_aiToolActive = false;
    m_prepared = false;
    m_inputReadyPending = false;
    m_inputReadyChecks = 0;
    if (m_toolBarHost) {
        delete m_toolBarHost;
        m_toolBarHost = nullptr;
    }
    m_toolBar = nullptr;
    m_sideBar = nullptr;
}

} // namespace Dsr::Screenshot
