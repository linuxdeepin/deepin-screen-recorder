// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowcoordinatemapper.h"
#include <gtest/gtest.h>

namespace {
using WindowCoordinateMapper::physicalScale;
using WindowCoordinateMapper::toLogical;
const QRect screen(0, 0, 1440, 960);

TEST(WindowCoordinates, PhysicalDesktopUsesQtDpr)
{
    EXPECT_DOUBLE_EQ(1.5, physicalScale(QRect(0, 0, 2160, 1440), screen, 1.5));
    EXPECT_DOUBLE_EQ(2, physicalScale(QRect(0, 0, 2880, 1920), screen, 2));
    EXPECT_DOUBLE_EQ(0, physicalScale(QRect(0, 0, 2880, 1920), screen, 1.25));
}

TEST(WindowCoordinates, RoundedQtDprDoesNotGuessScale)
{
    const QRect desktop(0, 0, 2160, 1440);
    const QRect raw(330, 270, 1500, 900);
    // Conservative fallback for unconfirmed geometry/DPR, not a fix for this scenario.
    const qreal roundedScale = physicalScale(desktop, screen, 2);
    EXPECT_DOUBLE_EQ(0, roundedScale);
    EXPECT_EQ(raw, toLogical(raw, roundedScale));
    const qreal confirmedScale = physicalScale(desktop, screen, 1.5);
    EXPECT_DOUBLE_EQ(1.5, confirmedScale);
    EXPECT_EQ(QRect(220, 180, 1000, 600), toLogical(raw, confirmedScale));
}

TEST(WindowCoordinates, ScalePatchedPlatformKeepsMatchingDesktop)
{
    // The +scale platform can expose matching coordinates despite DPR > 1.
    const QRect desktop(0, 0, 2560, 1600);
    const QRect matchingScreen(0, 0, 2560, 1600);
    const QRect window(220, 180, 1000, 600);
    const qreal scale = physicalScale(desktop, matchingScreen, 1.25);
    EXPECT_DOUBLE_EQ(1, scale);
    EXPECT_EQ(window, toLogical(window, scale));
}

TEST(WindowCoordinates, Measured125PhysicalSnapshotIsNormalized)
{
    const QRect desktop(0, 0, 2560, 1600);
    const QRect logicalScreen(0, 0, 2048, 1280);
    const qreal scale = physicalScale(desktop, logicalScreen, 1.25);
    EXPECT_DOUBLE_EQ(1.25, scale);
    EXPECT_EQ(logicalScreen, toLogical(desktop, scale));

    const QRect dock(0, 1550, 2560, 50);
    EXPECT_EQ(QRect(0, 1240, 2048, 40), toLogical(dock, scale));

    const QRect filemanager(753, 523, 1375, 875);
    EXPECT_EQ(QRect(602, 418, 1100, 700), toLogical(filemanager, scale));

    const QRect window(375, 250, 500, 313);
    EXPECT_EQ(QRect(300, 200, 400, 250), toLogical(window, scale));
}

TEST(WindowCoordinates, Measured150RoundedGeometryIsNormalized)
{
    const QRect desktop(0, 0, 2561, 1601);
    const QRect logicalScreen(0, 0, 1707, 1067);
    const qreal scale = physicalScale(desktop, logicalScreen, 1.5);
    EXPECT_DOUBLE_EQ(1.5, scale);
    EXPECT_EQ(logicalScreen, toLogical(desktop, scale));

    const QRect dock(0, 1539, 2559, 60);
    EXPECT_EQ(QRect(0, 1026, 1706, 40), toLogical(dock, scale));

    const QRect filemanager(455, 275, 1650, 1050);
    EXPECT_EQ(QRect(303, 183, 1100, 700), toLogical(filemanager, scale));

    const QRect window(450, 300, 600, 375);
    EXPECT_EQ(QRect(300, 200, 400, 250), toLogical(window, scale));
}

TEST(WindowCoordinates, LogicalDesktopIsNotScaledAgain)
{
    const QRect window(220, 180, 1000, 600);
    EXPECT_EQ(window, toLogical(window, physicalScale(screen, screen, 1.5)));
    EXPECT_EQ(window, toLogical(window, physicalScale(screen, screen, 1)));
}

TEST(WindowCoordinates, UnknownGeometryKeepsExistingBehavior)
{
    const QRect window(330, 270, 1500, 900);
    EXPECT_EQ(window, toLogical(window, physicalScale(QRect(0, 920, 1440, 40), screen, 1.5)));
    EXPECT_EQ(window, toLogical(window, physicalScale(QRect(), screen, 1.5)));
    EXPECT_EQ(window, toLogical(window, physicalScale(screen, screen, 0)));
}

TEST(WindowCoordinates, Site178HoverMatchesActualWindow)
{
    const QRect raw(330, 270, 1500, 900);
    const QRect fixed = toLogical(raw, physicalScale(QRect(0, 0, 2160, 1440), screen, 1.5));
    ASSERT_EQ(QRect(220, 180, 1000, 600), fixed);
    EXPECT_FALSE(raw.contains(QPoint(250, 200)));
    EXPECT_TRUE(fixed.contains(QPoint(250, 200)));
    EXPECT_TRUE(raw.contains(QPoint(1250, 500)));
    EXPECT_FALSE(fixed.contains(QPoint(1250, 500)));
}

TEST(WindowCoordinates, Site178ReleaseDoesNotShiftNormalizedSelection)
{
    // Model the existing release boundary correction, not GUI mouse delivery.
    const auto release = [](QRect rect) {
        if (rect.x() + rect.width() > screen.width())
            rect.moveLeft(screen.width() - rect.width());
        return rect;
    };
    const QRect raw(330, 270, 1500, 690);
    EXPECT_EQ(-60, release(raw).x());
    const QRect fixed = toLogical(QRect(330, 270, 1500, 900), 1.5);
    EXPECT_EQ(fixed, release(fixed));
}
}
