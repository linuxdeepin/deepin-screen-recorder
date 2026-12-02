// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowcoordinatemapper.h"
#include <gtest/gtest.h>
#include <limits>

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

using WindowCoordinateMapper::Screen;
using WindowCoordinateMapper::calibrate;
using WindowCoordinateMapper::toLogicalPieces;

// A rotated portrait output left of a landscape output; their Qt logical
// rectangles are separated by a 400-unit gap although their source edges meet.
const Screen portrait{QRect(-1200, -50, 800, 1201), 1.5};
const Screen landscape{QRect(0, 0, 640, 480), 2};
const QRect portraitRaw(-1200, -50, 1200, 1802), landscapeRaw(0, 0, 1280, 960);

TEST(WindowCoordinates, UnorderedAnchorsMatchByOriginAndBothRotatedDimensions)
{
    for (bool reverse : {true, false}) {
        const QList<Screen> screens = reverse ? QList<Screen>{landscape, portrait}
                                              : QList<Screen>{portrait, landscape};
        const auto maps = calibrate(screens, {landscapeRaw, portraitRaw});
        ASSERT_EQ(2, maps.size());
        EXPECT_EQ(portraitRaw, maps[reverse ? 1 : 0].source);
        EXPECT_EQ(portrait.logical, maps[reverse ? 1 : 0].logical);
        EXPECT_DOUBLE_EQ(1.5, maps[reverse ? 1 : 0].scale);
        EXPECT_EQ(QList<QRect>{portrait.logical}, toLogicalPieces(portraitRaw, maps));
        EXPECT_EQ(QList<QRect>{landscape.logical}, toLogicalPieces(landscapeRaw, maps));
    }
}

TEST(WindowCoordinates, IdentityIsPreferredIndependentlyPerScreen)
{
    const auto maps = calibrate({portrait, landscape}, {landscapeRaw, portrait.logical});
    ASSERT_EQ(2, maps.size());
    EXPECT_DOUBLE_EQ(1, maps[0].scale);
    EXPECT_DOUBLE_EQ(2, maps[1].scale);
    const QRect raw(-900, 100, 15, 17);
    EXPECT_EQ(QList<QRect>{raw}, toLogicalPieces(raw, maps));
    EXPECT_TRUE(toLogicalPieces(QRect(-399, 0, 100, 100), maps).isEmpty());
    EXPECT_TRUE(toLogicalPieces(QRect(), maps).isEmpty());
    EXPECT_TRUE(toLogicalPieces(raw, {}).isEmpty());
}

TEST(WindowCoordinates, MixedDprCrossingKeepsFragmentsNotGap)
{
    const auto maps = calibrate({portrait, landscape}, {portraitRaw, landscapeRaw});
    const auto pieces = toLogicalPieces(QRect(-60, 10, 120, 90), maps);
    ASSERT_EQ(2, pieces.size());
    EXPECT_EQ(QRect(-440, -10, 40, 60), pieces[0]);
    EXPECT_EQ(QRect(0, 5, 30, 45), pieces[1]);
    const QPoint gap(-200, 20);
    EXPECT_TRUE(pieces[0].united(pieces[1]).contains(gap));
    EXPECT_FALSE(pieces[0].contains(gap) || pieces[1].contains(gap));
}

TEST(WindowCoordinates, HalfOpenRoundingSharesAnEdgeAndDropsCollapsedPixels)
{
    const auto maps = calibrate({portrait, landscape}, {landscapeRaw, portraitRaw});
    EXPECT_EQ(QList<QRect>{QRect(1, 1, 1, 2)}, toLogicalPieces(QRect(1, 2, 2, 4), maps));
    EXPECT_EQ(QList<QRect>{QRect(2, 1, 1, 2)}, toLogicalPieces(QRect(3, 2, 2, 4), maps));
    EXPECT_TRUE(toLogicalPieces(QRect(1, 0, 1, 2), maps).isEmpty());
    EXPECT_EQ(QList<QRect>{QRect(639, 0, 1, 1)}, toLogicalPieces(QRect(1278, -4, 40, 6), maps));
    EXPECT_TRUE(toLogicalPieces(QRect(1280, 0, 1, 10), maps).isEmpty());
}

TEST(WindowCoordinates, IncompleteExtraAndContradictoryAnchorsRejectWholeMap)
{
    const QList<Screen> screens{portrait, landscape};
    EXPECT_TRUE(calibrate(screens, {}).isEmpty());
    EXPECT_TRUE(calibrate(screens, {portraitRaw.united(landscapeRaw)}).isEmpty());
    EXPECT_TRUE(calibrate(screens, {portraitRaw, landscapeRaw, landscape.logical}).isEmpty());
    for (const QRect &bad : {portraitRaw, QRect(), landscapeRaw.translated(1, 0),
                             QRect(0, 0, 1279, 960), QRect(0, 0, 1280, 961), QRect(0, 0, 960, 1280)})
        EXPECT_TRUE(calibrate(screens, {portraitRaw, bad}).isEmpty());
    EXPECT_TRUE(calibrate(screens, {portraitRaw, portrait.logical}).isEmpty());
    EXPECT_TRUE(calibrate({portrait, portrait}, {portraitRaw, landscapeRaw}).isEmpty());
    for (qreal dpr : {qreal(0), qreal(-1), std::numeric_limits<qreal>::infinity(),
                      std::numeric_limits<qreal>::quiet_NaN(), std::numeric_limits<qreal>::max()})
        EXPECT_TRUE(calibrate({portrait, {landscape.logical, dpr}}, {portraitRaw, landscapeRaw}).isEmpty());
    EXPECT_TRUE(calibrate({portrait, {QRect(), 1}}, {portraitRaw, landscapeRaw}).isEmpty());
}

TEST(WindowCoordinates, ToolbarUsesCandidateOutputBeforeSelectionOrigin)
{
    for (int boundary : {1728, 1440}) {
        const QRect primary(0, 0, boundary, 960), secondary(boundary, 0, 1536, 864);
        const QPoint candidate(boundary, 500);
        EXPECT_EQ(secondary, WindowCoordinateMapper::toolbarOutput({primary, secondary}, candidate, QPoint(100, 50)));
        EXPECT_EQ(secondary, WindowCoordinateMapper::toolbarOutput({secondary, primary}, candidate, QPoint(boundary + 20, 50)));
        EXPECT_EQ(primary, WindowCoordinateMapper::toolbarOutput({secondary, primary}, QPoint(boundary - 1, 500), QPoint(100, 50)));
    }
}

TEST(WindowCoordinates, ToolbarFallsBackToSelectionOutputWhenCandidateIsInGap)
{
    const QRect primary(0, 0, 1728, 1152), secondary(1728, 0, 1536, 864);
    const QPoint gap(2000, 900);
    EXPECT_EQ(secondary, WindowCoordinateMapper::toolbarOutput({primary, secondary}, gap, QPoint(1900, 40)));
    EXPECT_FALSE(WindowCoordinateMapper::toolbarOutput({primary, secondary}, gap, gap).isValid());
}

TEST(WindowCoordinates, UniformDesktopScalingPreservesExternalOutputOrigin)
{
    const QList<Screen> screens{{QRect(0, 0, 1728, 1152), 1.25}, {QRect(2160, 0, 1536, 864), 1.25}};
    const auto maps = calibrate(screens, {QRect(2160, 0, 1920, 1080), QRect(0, 0, 2160, 1440)});
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(QList<QRect>{QRect(2260, 100, 200, 200)}, toLogicalPieces(QRect(2285, 125, 250, 250), maps));
}

TEST(WindowCoordinates, CompositorScaledDesktopIsAlreadyLogicalOnBothOutputs)
{
    const QList<Screen> screens{{QRect(0, 0, 1440, 960), 2}, {QRect(1440, 0, 1920, 1080), 1}};
    const auto maps = calibrate(screens, {screens[1].logical, screens[0].logical});
    ASSERT_EQ(2, maps.size());
    for (const QRect &sample : {QRect(125, 125, 250, 250), QRect(1565, 125, 250, 250)})
        EXPECT_EQ(QList<QRect>{sample}, toLogicalPieces(sample, maps));
}

TEST(WindowCoordinates, OverlapInEitherCoordinateSpaceRejectsWholeMap)
{
    const Screen first{QRect(0, 0, 100, 100), 2};
    const Screen next{QRect(0, 150, 100, 100), 1};
    EXPECT_TRUE(calibrate({first, next}, {QRect(0, 0, 200, 200), next.logical}).isEmpty());
    const Screen reduced{QRect(0, 0, 200, 200), 0.5};
    EXPECT_TRUE(calibrate({reduced, next}, {QRect(0, 0, 100, 100), next.logical}).isEmpty());
}
}
