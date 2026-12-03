// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SCREENSHOT_SESSION_CONTROLLER_H
#define SCREENSHOT_SESSION_CONTROLLER_H

#include "../core/selectionmodel.h"
#include "../core/screenshottypes.h"

#include <QObject>
#include <QPointer>
#include <QRect>

class QTimer;

namespace Dsr::Screenshot {

class IScreenshotBackend;
class IScreenshotOverlayHost;
class IScreenshotResultSink;
class ISnapHintSource;
class IWindowTagger;
class IAnnotationEditor;
class IRecordingSession;
class IScrollCapture;
class IScrollImageMerger;
class AnnotationCoordinator;
enum class ScrollTipKind;

class ScreenshotSessionController : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.deepin.ScreenRecorder")
    Q_PROPERTY(bool IsRecording READ isRecording NOTIFY recordingStateChanged)
public:
    enum class State {
        Idle,
        PreparingFrame,
        CreatingMasks,
        Selecting,
        Editing,
        Scrolling,
        Countdown,
        Recording,
        Exporting,
        Completed,
        Cancelled,
        Failed
    };
    Q_ENUM(State)

    ScreenshotSessionController(IScreenshotBackend *backend,
                                IScreenshotOverlayHost *overlay,
                                ISnapHintSource *snapHints,
                                IWindowTagger *windowTagger,
                                IScreenshotResultSink *resultSink,
                                IAnnotationEditor *annotationEditor = nullptr,
                                QObject *parent = nullptr);
    ~ScreenshotSessionController() override;

    bool start(const Request &request);
    void cancel();
    State state() const;
    bool isRecording() const;
    void setRecordingSession(IRecordingSession *recordingSession);
    void setScrollCapture(IScrollCapture *scrollCapture);
    void setScrollMerger(IScrollImageMerger *scrollMerger);

public slots:
    Q_SCRIPTABLE void stopRecord();
    Q_SCRIPTABLE void stopApp();
    Q_SCRIPTABLE QString getRecorderNormalIcon();

signals:
    void finished();
    void failed(const QString &reason);
    void saved(const QString &path);
    void copied();
    Q_SCRIPTABLE void RecorderState(bool isStart);
    Q_SCRIPTABLE void RecordingModeChanged(bool isRecording);
    void recordingStateChanged();

private:
    void onBackendPrepared(const FrozenFrameSet &frames);
    void onBackendFailed(const QString &reason);
    void onOverlayReady();
    void onOverlayFailed(const QString &reason);
    void onPointerPressed(const QPoint &globalPos);
    void onPointerMoved(const QPoint &globalPos);
    void onPointerReleased(const QPoint &globalPos);
    void onSelectionMoveRequested(const QPoint &delta);
    void onSelectionResizeRequested(Qt::Key key, Qt::KeyboardModifiers modifiers);
    void onSelectionSizeChangeRequested(int width, int height, qreal pixelScale);
    void onSelectionRatioChangeRequested(int width, int height);
    void onRoundedCornerRadiusChanged(int radius);
    void onMaskWindowRoleCreated(QWindow *window);
    void onSnapRegionChanged(const QRect &globalRegion);
    void onConfirmRequested();
    void onCopyRequested();
    void onPinRequested();
    void onOcrRequested();
    void onTableRecognizeRequested();
    void onAiAssistantRequested(int function);
    void onCancelRequested();
    void onRecordModeChanged(bool enabled);
    void onRecordStartRequested();
    void onRecordStopRequested();
    void onRecordingStarted();
    void onRecordingSaved(const QString &path);
    void onRecordingFailed(const QString &reason);
    void onRecordingCancelled();
    void onScrollStartRequested();
    void onScrollStopRequested();
    void onScrollFrameReady(const ScrollFrame &frame);
    void onScrollCaptureFrameFailed(const QString &reason);
    void onScrollCaptureFailed(const QString &reason);
    void onScrollReachedBottom();
    void onScrollMaxHeightReached();
    void onScrollQuickScrolling();
    void onScrollInvalidArea();
    void onScrollMergeFailed(const QString &reason);
    void showScrollTip(ScrollTipKind kind);
    void pauseScrollCaptureForTip(ScrollTipKind kind, bool retryAfterDelay = false);
    void resumeScrollCaptureAfterFailure();
    void finalizeScrollStop();
    void stopScrollCapture();
    enum class ScrollExport {
        Save,
        Copy,
        Ocr,
        Table,
        AiAssistant
    };
    void requestScrollExport(ScrollExport exportMode, int aiFunction = 0);
    void exportScrollResult();
    void stopRecordingCountdown();
    void startRecordingAfterCountdown();
    void setRecordingState(bool recording);
    void beginBackendPrepare();
    void scheduleInitialModeAction();

    void syncOverlaySelection();
    void updateOverlayHints();
    void syncOverlayCursor(const QPoint *globalPos = nullptr);
    bool startAnnotationInteraction(const QPoint &globalPos);
    bool startSelectionInteraction(const QPoint &globalPos);
    void startSnapHints();
    void stopSnapHints();
    void fail(const QString &reason);
    void finish(State state);
    bool renderResult(Result *result, bool applyRoundedCorners = true) const;

    IScreenshotBackend *m_backend = nullptr;
    IScreenshotOverlayHost *m_overlay = nullptr;
    ISnapHintSource *m_snapHints = nullptr;
    IWindowTagger *m_windowTagger = nullptr;
    IScreenshotResultSink *m_resultSink = nullptr;
    IAnnotationEditor *m_annotationEditor = nullptr;
    IRecordingSession *m_recordingSession = nullptr;
    IScrollCapture *m_scrollCapture = nullptr;
    IScrollImageMerger *m_scrollMerger = nullptr;
    SelectionModel *m_selection = nullptr;
    AnnotationCoordinator *m_annotationCoordinator = nullptr;

    Request m_request;
    FrozenFrameSet m_frames;
    QRect m_snapHint;
    QPoint m_pressPos;
    QPoint m_globalCursor = QPoint(-1, -1);
    bool m_hasGlobalCursor = false;
    CursorIntent m_activeCursorIntent = CursorIntent::Cross;
    State m_state = State::Idle;
    enum class InputTarget {
        Inactive,
        Selection,
        Annotation
    };
    InputTarget m_inputTarget = InputTarget::Inactive;
    bool m_pressed = false;
    bool m_dragged = false;
    bool m_pressStartedEmpty = false;
    bool m_pressStartedFullDesktop = false;
    bool m_snapTagsPrepared = false;
    bool m_snapStarted = false;
    int m_expectedSnapMaskCount = 0;
    int m_taggedSnapMaskCount = 0;
    QString m_snapMaskTagError;
    bool m_finished = false;
    bool m_recordMode = false;
    bool m_recordingStateActive = false;
    bool m_initialModeActionTriggered = false;
    int m_roundedCornerRadius = 0;
    QRect m_scrollSelection;
    QImage m_lastScrollPreview;
    ScrollExport m_scrollExport = ScrollExport::Save;
    int m_scrollAiFunction = 0;
    QTimer *m_startDelayTimer = nullptr;
    QTimer *m_scrollStopTimeout = nullptr;
    QTimer *m_scrollTipHideTimeout = nullptr;
    QTimer *m_scrollResumeTimeout = nullptr;
    int m_scrollFrameFailureCount = 0;
    bool m_scrollPaused = false;
    bool m_scrollStopping = false;
};

} // namespace Dsr::Screenshot

#endif // SCREENSHOT_SESSION_CONTROLLER_H
