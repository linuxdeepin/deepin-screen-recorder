// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "normalizedfloatingblur.h"

#include <DBlurEffectWidget>
#include <DFloatingWidget>
#include <DStyle>
#include <DStyleOption>
#include <DStylePainter>

#include <QBackingStore>
#include <QEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTransform>
#include <QWidget>
#include <qpa/qplatformbackingstore.h>

QT_BEGIN_NAMESPACE
Q_WIDGETS_EXPORT void qt_blurImage(QPainter *p, QImage &blurImage, qreal radius,
                                   bool quality, bool alphaOnly, int transposed = 0);
QT_END_NAMESPACE

DWIDGET_USE_NAMESPACE

namespace Dsr::Widgets {
namespace {

// The backing store may not cover the complete sample rect when a floating
// panel is close to an output edge. Extend the nearest edge pixel instead of
// clipping the image so the blur kernel does not turn the edge black.
QImage extendedBackdrop(const QImage &source, const QRect &targetRect)
{
    const QRect intersection = source.rect().intersected(targetRect);
    if (intersection.isEmpty()) {
        return QImage();
    }

    QImage region = source.copy(intersection);
    if (region.isNull()) {
        return region;
    }
    region.setDevicePixelRatio(1.0);

    if (intersection == targetRect) {
        return region;
    }

    const QPoint offset = intersection.topLeft() - targetRect.topLeft();
    QImage canvas(targetRect.size(), region.format());
    canvas.fill(Qt::transparent);
    canvas.setDevicePixelRatio(1.0);

    {
        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(offset, region);
    }

    const int leftGap = offset.x();
    const int rightStart = offset.x() + region.width();
    const int rightGap = canvas.width() - rightStart;
    if (leftGap > 0 || rightGap > 0) {
        QImage leftStrip;
        QImage rightStrip;
        if (leftGap > 0) {
            leftStrip = region.copy(0, 0, 1, region.height());
        }
        if (rightGap > 0) {
            rightStrip = region.copy(region.width() - 1, 0, 1, region.height());
        }

        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (leftGap > 0) {
            painter.drawImage(QRect(0, offset.y(), leftGap, region.height()), leftStrip);
        }
        if (rightGap > 0) {
            painter.drawImage(QRect(rightStart, offset.y(), rightGap, region.height()),
                              rightStrip);
        }
    }

    const int topGap = offset.y();
    const int bottomStart = offset.y() + region.height();
    const int bottomGap = canvas.height() - bottomStart;
    if (topGap > 0 || bottomGap > 0) {
        QImage topRow;
        QImage bottomRow;
        if (topGap > 0) {
            topRow = canvas.copy(0, offset.y(), canvas.width(), 1);
        }
        if (bottomGap > 0) {
            bottomRow = canvas.copy(0, bottomStart - 1, canvas.width(), 1);
        }

        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (topGap > 0) {
            painter.drawImage(QRect(0, 0, canvas.width(), topGap), topRow);
        }
        if (bottomGap > 0) {
            painter.drawImage(QRect(0, bottomStart, canvas.width(), bottomGap), bottomRow);
        }
    }

    return canvas;
}

void paintFrame(Dtk::Widget::DFloatingWidget *floatingWidget)
{
    // 内置 DFloatingWidget::paintEvent 会先再次抓取 backing store 供其
    // 有问题的模糊实现使用；这里已接管背景，只复刻阴影/边框绘制。
    DStylePainter painter(floatingWidget);
    DStyleOptionFloatingWidget option;
    floatingWidget->initStyleOption(&option);
    painter.drawControl(DStyle::CE_FloatingWidget, option);
}

void paintBackground(DBlurEffectWidget *background, const QPaintEvent &event)
{
    if (!background->blurEnabled()) {
        return;
    }

    QPainter painter(background);

    const int xRadius = background->blurRectXRadius();
    const int yRadius = background->blurRectYRadius();
    if (xRadius > 0 || yRadius > 0) {
        QPainterPath path;
        path.addRoundedRect(background->rect(), xRadius, yRadius);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setClipPath(path);
    }

    const QRect paintRect = event.rect().intersected(background->rect());
    const int radius = background->radius();
    QWidget *topLevel = background->window();
    if (!paintRect.isEmpty() && topLevel && topLevel->backingStore()
            && topLevel->backingStore()->handle() && topLevel->width() > 0
            && topLevel->height() > 0) {
        const QImage backingStore = topLevel->backingStore()->handle()->toImage();
        if (!backingStore.isNull()) {
            const QPoint position = background->mapTo(topLevel, QPoint(0, 0));
            const QRect localSample =
                    paintRect.adjusted(-radius, -radius, radius, radius);
            const QRectF windowSample(
                    position.x() + localSample.x(),
                    position.y() + localSample.y(),
                    localSample.width(),
                    localSample.height());

            const qreal scaleX = qreal(backingStore.width()) / topLevel->width();
            const qreal scaleY = qreal(backingStore.height()) / topLevel->height();
            const QRectF scaledSample(windowSample.x() * scaleX,
                                      windowSample.y() * scaleY,
                                      windowSample.width() * scaleX,
                                      windowSample.height() * scaleY);
            const QRect pixelSample = scaledSample.toAlignedRect();
            QImage image = normalizedBlurBackdrop(backingStore, pixelSample,
                                                   localSample.size());
            if (!image.isNull()) {
                const QTransform oldTransform = painter.transform();
                painter.translate(paintRect.topLeft() - QPoint(radius, radius));
                qt_blurImage(&painter, image, radius, false, false);
                painter.setTransform(oldTransform);
            }
        }
    }

    painter.fillRect(background->rect(), background->maskColor());
}

class NormalizedFloatingBlurFilter final : public QObject
{
public:
    explicit NormalizedFloatingBlurFilter(Dtk::Widget::DFloatingWidget *host)
        : QObject(host)
        , m_host(host)
        , m_background(host->blurBackground())
    {
        if (m_host) {
            m_host->installEventFilter(this);
        }
        if (m_background) {
            m_background->installEventFilter(this);
        }
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::Paint) {
            return QObject::eventFilter(watched, event);
        }

        if (watched == m_host) {
            paintFrame(m_host);
            return true;
        }
        if (watched == m_background) {
            paintBackground(m_background, *static_cast<QPaintEvent *>(event));
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QPointer<Dtk::Widget::DFloatingWidget> m_host;
    QPointer<Dtk::Widget::DBlurEffectWidget> m_background;
};

} // namespace

QImage normalizedBlurBackdrop(const QImage &backingStore,
                              const QRect &pixelSourceRect,
                              const QSize &logicalTargetSize)
{
    if (backingStore.isNull() || pixelSourceRect.isEmpty()
            || logicalTargetSize.isEmpty()) {
        return QImage();
    }

    // QImage::copy() and QImage::scaledToWidth() preserve devicePixelRatio.
    // Reset it before resampling so the sampled pixels, not the DPR metadata,
    // determine the final image size.
    QImage normalized = backingStore;
    normalized.setDevicePixelRatio(1.0);
    QImage region = extendedBackdrop(normalized, pixelSourceRect);
    if (region.isNull()) {
        return QImage();
    }

    if (region.size() != logicalTargetSize) {
        region = region.scaled(logicalTargetSize, Qt::IgnoreAspectRatio,
                               Qt::SmoothTransformation);
    }
    region.setDevicePixelRatio(1.0);
    return region;
}

void installNormalizedFloatingBlur(Dtk::Widget::DFloatingWidget *floatingWidget)
{
    if (!floatingWidget || !floatingWidget->blurBackground()) {
        return;
    }

    static constexpr char installedProperty[] = "_dsrNormalizedFloatingBlur";
    if (floatingWidget->property(installedProperty).toBool()) {
        return;
    }
    floatingWidget->setProperty(installedProperty, true);

    new NormalizedFloatingBlurFilter(floatingWidget);
}

} // namespace Dsr::Widgets
