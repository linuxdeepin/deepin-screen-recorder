// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "recordinglayout.h"
#include <gtest/gtest.h>

namespace {
const QRgb background = qRgb(0, 0, 0);
const QRgb red = qRgb(255, 0, 0);
const QRgb green = qRgb(0, 255, 0);
const QRgb blue = qRgb(0, 0, 255);

QImage solid(QSize size, QRgb color)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    return image;
}

TEST(RecordingLayoutTest, MixedScaleFramesAreResizedBeforeCropping)
{
    // 4K at 2x next to 1080p at 1.25x. Wayland reports the logical
    // origins, but the frame dimensions are native, not destination sizes.
    const QRect left(0, 0, 1920, 1080), right(1920, 0, 1536, 864);
    const QImage leftFrame = solid(QSize(3840, 2160), red);
    QImage rightFrame = solid(QSize(1920, 1080), green);
    QPainter marker(&rightFrame);
    marker.fillRect(960, 540, 960, 540, QColor::fromRgb(blue));
    marker.end();

    struct Example { qreal scale; QSize canvas; int seam; QSize rightSize; };
    for (const Example &ex : {Example{2, QSize(6912, 2160), 3840, QSize(3072, 1728)},
                              Example{1.25, QSize(4320, 1350), 2400, QSize(1920, 1080)}}) {
        SCOPED_TRACE(ex.scale);
        const RecordingLayout layout({right, left}, ex.scale, false);
        ASSERT_TRUE(layout.isActive());
        ASSERT_EQ(ex.canvas, layout.size());
        EXPECT_EQ(0, layout.outputIndex(right.topLeft()));
        EXPECT_EQ(1, layout.outputIndex(left.topLeft()));
        EXPECT_EQ(-1, layout.outputIndex(QPoint(17, 0)));
        EXPECT_EQ(QRect(QPoint(ex.seam, 0), ex.rightSize), layout.target(0));
        EXPECT_EQ(QRect(0, 0, ex.seam, ex.canvas.height()), layout.target(1));

        QImage canvas = solid(layout.size(), background);
        QPainter paint(&canvas);
        layout.draw(paint, QRect(left.topLeft(), leftFrame.size()), leftFrame);
        layout.draw(paint, QRect(right.topLeft(), rightFrame.size()), rightFrame);
        // An unrecognized origin inside the first output isn't a third output.
        layout.draw(paint, QRect(17, 0, 1, 1), rightFrame);
        paint.end();
        EXPECT_EQ(red, canvas.pixel(17, 0));
        const QImage seam = canvas.copy(ex.seam - 1, 0, 2, 1);
        EXPECT_EQ(red, seam.pixel(0, 0));
        EXPECT_EQ(green, seam.pixel(1, 0));
        // A 2x2 recording selection straddles the native frame's marker after resizing.
        const QImage crop = canvas.copy(ex.seam + ex.rightSize.width() / 2 - 1,
                                        ex.rightSize.height() / 2 - 1, 2, 2);
        EXPECT_EQ(green, crop.pixel(0, 0));
        EXPECT_EQ(green, crop.pixel(1, 0));
        EXPECT_EQ(green, crop.pixel(0, 1));
        EXPECT_EQ(blue, crop.pixel(1, 1));
        EXPECT_EQ(blue, canvas.pixel(ex.canvas.width() - 1, ex.rightSize.height() - 1));
        EXPECT_EQ(background, canvas.pixel(ex.seam, ex.rightSize.height()));
    }
}

TEST(RecordingLayoutTest, VerticalOutputsWithNegativeOriginRemainInInputOrder)
{
    const QRect bottom(0, 0, 4, 2), top(-2, -4, 4, 4);
    const RecordingLayout layout({bottom, top}, 2, false);
    ASSERT_TRUE(layout.isActive());
    ASSERT_EQ(QSize(12, 12), layout.size());
    EXPECT_EQ(0, layout.outputIndex(bottom.topLeft()));
    EXPECT_EQ(1, layout.outputIndex(top.topLeft()));
    EXPECT_EQ(QRect(4, 8, 8, 4), layout.target(0));
    EXPECT_EQ(QRect(0, 0, 8, 8), layout.target(1));
    QImage canvas = solid(layout.size(), background);
    QPainter paint(&canvas);
    layout.draw(paint, top, solid(QSize(1, 1), red));
    layout.draw(paint, bottom, solid(QSize(1, 1), blue));
    paint.end();
    EXPECT_EQ(red, canvas.pixel(4, 7));
    EXPECT_EQ(blue, canvas.pixel(4, 8));
    EXPECT_EQ(background, canvas.pixel(8, 7));
    EXPECT_EQ(background, canvas.pixel(3, 8));
}

TEST(RecordingLayoutTest, DefaultLegacySingleAndMirroredLayoutsKeepNativeBlit)
{
    const QRect first(2, 3, 4, 3), second(6, 3, 4, 3);
    for (const RecordingLayout &layout : {RecordingLayout(),
            RecordingLayout({first, second}, 2, true), RecordingLayout({first}, 2, false),
            RecordingLayout({first, QRect(first.topLeft(), QSize(7, 5))}, 2, false)}) {
        ASSERT_FALSE(layout.isActive());
        QImage frame = solid(QSize(2, 2), red);
        frame.setPixel(1, 1, green);
        QImage canvas = solid(QSize(10, 8), background);
        QPainter paint(&canvas);
        layout.draw(paint, first, frame);
        paint.end();
        EXPECT_EQ(red, canvas.pixel(2, 3));
        EXPECT_EQ(green, canvas.pixel(3, 4));
        EXPECT_EQ(background, canvas.pixel(4, 4));
        EXPECT_EQ(background, canvas.pixel(3, 5));
        EXPECT_EQ(background, canvas.pixel(0, 0));
    }
}

TEST(RecordingLayoutTest, FractionalCanvasUsesSharedEdgesAndFillsLastPixel)
{
    // 5 + 5 DIPs at 1.25: rounding both widths independently gives 6 + 6.
    // For 5 + 6 DIPs the untruncated endpoint is 13.75, outside a 13px canvas.
    struct Example { int firstWidth; int secondWidth; int seam; int width; };
    for (const Example &ex : {Example{5, 5, 6, 12}, Example{5, 6, 6, 13},
                              Example{6, 6, 8, 15}, Example{5, 3, 6, 10}}) {
        SCOPED_TRACE(ex.width);
        const QRect left(0, 0, ex.firstWidth, 7), right(ex.firstWidth, 0, ex.secondWidth, 7);
        const RecordingLayout layout({left, right}, 1.25, false);
        ASSERT_EQ(QSize(ex.width, 8), layout.size());
        EXPECT_EQ(QRect(0, 0, ex.seam, 8), layout.target(0));
        EXPECT_EQ(QRect(ex.seam, 0, ex.width - ex.seam, 8), layout.target(1));
        QImage canvas = solid(layout.size(), background);
        QPainter paint(&canvas);
        layout.draw(paint, right, solid(QSize(1, 1), green));
        layout.draw(paint, left, solid(QSize(1, 1), red));
        paint.end();
        for (int y = 0; y < canvas.height(); ++y)
            for (int x = 0; x < canvas.width(); ++x)
                ASSERT_EQ(x < ex.seam ? red : green, canvas.pixel(x, y)) << x << ',' << y;
    }
}
} // namespace
