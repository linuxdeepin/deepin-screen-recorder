// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NORMALIZEDFLOATINGBLUR_H
#define NORMALIZEDFLOATINGBLUR_H

#include <QImage>
#include <QRect>
#include <QSize>

namespace Dtk::Widget {
class DFloatingWidget;
}

namespace Dsr::Widgets {

/**
 * Extract a backdrop region for DBlurEffectWidget without preserving a
 * non-1.0 QImage devicePixelRatio.
 *
 * DTK's DBlurEffectWidget scales the backing-store image by the widget's
 * devicePixelRatio, but QImage::copy()/scaledToWidth() keep the source image's
 * DPR metadata. On high-DPI Wayland compositors that can leave the blur source
 * at half of the expected logical size, so only part of the translucent panel
 * receives the blurred background and the rest is just the mask color.
 *
 * The returned image always has DPR 1 and the requested logical size, making
 * the subsequent blur coordinates match the widget coordinates.
 */
QImage normalizedBlurBackdrop(const QImage &backingStore,
                              const QRect &pixelSourceRect,
                              const QSize &logicalTargetSize);

/**
 * Normalize the blur backdrop of a DFloatingWidget while keeping DTK's frame,
 * rounded mask, and shadow painting intact.
 */
void installNormalizedFloatingBlur(Dtk::Widget::DFloatingWidget *floatingWidget);

} // namespace Dsr::Widgets

#endif // NORMALIZEDFLOATINGBLUR_H
