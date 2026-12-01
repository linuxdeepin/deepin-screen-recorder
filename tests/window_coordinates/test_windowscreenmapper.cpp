// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowscreenmapper.h"
#include <gtest/gtest.h>
#include <limits>

namespace {
using namespace WindowScreenMapper;
const QList<Screen> site{{QRect(0, 0, 2304, 1536), 1.25},
                         {QRect(2880, 0, 1536, 864), 1.25}};
const QList<QRect> anchors{QRect(0, 0, 2880, 1920), QRect(2880, 0, 1920, 1080)};

TEST(WindowScreenMapper, SiteDualScreenUsesLocalOrigins)
{
    const auto maps = calibrate(site, anchors);
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(anchors[1], maps[1].source);
    EXPECT_EQ(site[1].logical, maps[1].logical);
    EXPECT_DOUBLE_EQ(1.25, maps[1].scale);
    EXPECT_EQ(QRect(3120, 200, 400, 300), toLogical(QRect(3180, 250, 500, 375), maps));
    EXPECT_EQ(QRect(300, 200, 400, 300), toLogical(QRect(375, 250, 500, 375), maps));
}

TEST(WindowScreenMapper, SwappedSourceOrderKeepsResults)
{
    const auto maps = calibrate(site, {anchors[1], anchors[0]});
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(anchors[0], maps[0].source);
    EXPECT_EQ(QRect(3120, 200, 400, 300), toLogical(QRect(3180, 250, 500, 375), maps));
    EXPECT_EQ(QRect(300, 200, 400, 300), toLogical(QRect(375, 250, 500, 375), maps));
}

TEST(WindowScreenMapper, LogicalAnchorsAreIdentityDespiteDpr)
{
    const auto maps = calibrate(site, {site[0].logical, site[1].logical});
    ASSERT_EQ(2, maps.size());
    EXPECT_DOUBLE_EQ(1, maps[0].scale);
    EXPECT_DOUBLE_EQ(1, maps[1].scale);
    EXPECT_EQ(QRect(3180, 250, 500, 375), toLogical(QRect(3180, 250, 500, 375), maps));
    EXPECT_EQ(QRect(375, 250, 500, 375), toLogical(QRect(375, 250, 500, 375), maps));
}

TEST(WindowScreenMapper, MixedScalesAreScreenLocal)
{
    const auto maps = calibrate({site[0], {QRect(2880, 0, 960, 540), 2}}, anchors);
    ASSERT_EQ(2, maps.size());
    EXPECT_DOUBLE_EQ(2, maps[1].scale);
    EXPECT_EQ(QRect(3030, 125, 250, 188), toLogical(QRect(3180, 250, 500, 375), maps));
    EXPECT_EQ(QRect(300, 200, 400, 300), toLogical(QRect(375, 250, 500, 375), maps));
}

TEST(WindowScreenMapper, VerticalAndNegativeSourcesKeepQtOrigins)
{
    const auto vertical = calibrate({{QRect(0, -864, 1536, 864), 1.25}},
                                    {QRect(0, -864, 1920, 1080)});
    const auto negative = calibrate({{QRect(-1536, 300, 1536, 864), 1.25}},
                                    {QRect(-1536, 300, 1920, 1080)});
    ASSERT_EQ(1, vertical.size());
    ASSERT_EQ(1, negative.size());
    EXPECT_EQ(QRect(200, -664, 400, 300), toLogical(QRect(250, -614, 500, 375), vertical));
    EXPECT_EQ(QRect(-1336, 500, 400, 300), toLogical(QRect(-1286, 550, 500, 375), negative));
}

TEST(WindowScreenMapper, MissingAnchorRejectsEntireSnapshot)
{
    EXPECT_TRUE(calibrate(site, {anchors[0]}).isEmpty());
    EXPECT_TRUE(calibrate(site, {}).isEmpty());
    EXPECT_TRUE(calibrate(site, {anchors[0], QRect(2880, 0, 1919, 1080)}).isEmpty());
}

TEST(WindowScreenMapper, AmbiguousDuplicateAndReusedAnchorsReject)
{
    EXPECT_TRUE(calibrate({site[0]}, {site[0].logical, anchors[0]}).isEmpty());
    EXPECT_TRUE(calibrate(site, {anchors[0], anchors[1], anchors[1]}).isEmpty());
    EXPECT_TRUE(calibrate({site[0], site[0]}, {anchors[0]}).isEmpty());
}

TEST(WindowScreenMapper, OverlappingSourcesReject)
{
    EXPECT_TRUE(calibrate({{QRect(0, 0, 100, 100), 2}, {QRect(150, 0, 100, 100), 2}},
                          {QRect(0, 0, 200, 200), QRect(150, 0, 200, 200)}).isEmpty());
}

TEST(WindowScreenMapper, InvalidScreensReject)
{
    for (qreal dpr : {qreal(0), qreal(-1), std::numeric_limits<qreal>::infinity(),
                      std::numeric_limits<qreal>::quiet_NaN()})
        EXPECT_TRUE(calibrate({{site[0].logical, dpr}}, {anchors[0]}).isEmpty());
    EXPECT_TRUE(calibrate({{QRect(0, 0, 0, 100), 1}}, {QRect(0, 0, 0, 100)}).isEmpty());
}

TEST(WindowScreenMapper, CrossingDifferentAffineMapsRejects)
{
    const auto maps = calibrate(site, anchors);
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(QRect(), toLogical(QRect(2800, 250, 500, 375), maps)); // Same scale, different offsets.
    const auto mixed = calibrate({site[0], {QRect(2880, 0, 960, 540), 2}}, anchors);
    ASSERT_EQ(2, mixed.size());
    EXPECT_EQ(QRect(), toLogical(QRect(2800, 250, 500, 375), mixed));
}

TEST(WindowScreenMapper, CrossingSameAffineMapsConverts)
{
    const QList<Mapping> maps{{QRect(0, 0, 250, 250), QRect(0, 0, 200, 200), 1.25},
                              {QRect(250, 0, 250, 250), QRect(200, 0, 200, 200), 1.25}};
    EXPECT_EQ(QRect(180, 20, 80, 80), toLogical(QRect(225, 25, 100, 100), maps));
}

TEST(WindowScreenMapper, OutsideInvalidRectAndInvalidScaleReturnEmpty)
{
    const auto maps = calibrate(site, anchors);
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(QRect(), toLogical(QRect(4800, 0, 100, 100), maps));
    EXPECT_EQ(QRect(), toLogical(QRect(10, 10, 0, 100), maps));
    EXPECT_EQ(QRect(), toLogical(QRect(10, 10, 100, 100), {}));
    for (qreal scale : {qreal(0), qreal(-1), std::numeric_limits<qreal>::infinity(),
                        std::numeric_limits<qreal>::quiet_NaN()})
        EXPECT_EQ(QRect(), toLogical(QRect(10, 10, 100, 100),
                                    {{anchors[0], site[0].logical, scale}}));
}

TEST(WindowScreenMapper, PartlyOutsideOneMappingStillConvertsWholeRect)
{
    const auto maps = calibrate(site, anchors);
    ASSERT_EQ(2, maps.size());
    // Intersection selects a map; full containment/clipping is not required.
    EXPECT_EQ(QRect(-100, 200, 400, 300), toLogical(QRect(-125, 250, 500, 375), maps));
    EXPECT_EQ(QRect(4360, 200, 400, 300), toLogical(QRect(4730, 250, 500, 375), maps));
}

TEST(WindowScreenMapper, FractionalEdgesRoundEndpointsNotDimensions)
{
    const auto maps = calibrate(site, anchors);
    ASSERT_EQ(2, maps.size());
    EXPECT_EQ(QRect(1, 2, 1, 1), toLogical(QRect(1, 2, 2, 2), maps));
    EXPECT_EQ(QRect(2881, 2, 1, 1), toLogical(QRect(2881, 2, 2, 2), maps));
    EXPECT_EQ(QRect(-1, -1, 2, 2), toLogical(QRect(-1, -1, 2, 2), maps));
}
}
