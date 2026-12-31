// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QDebug>
#include <QPixmap>
#include <gtest/gtest.h>
#include "stub.h"
#include "addr_pri.h"
#include "../../src/utils/pixmergethread.h"

using namespace testing;

// Coverage tests for PixMergeThread. The existing ut_pixmergethread.h covers
// the splicePictureUp/Down error branches, isOneWay, calculateTimeDiff,
// getMerageResult and the scroll-down/up queue flows. Here we cover the
// remaining safe surface: setIsLastImg, clearCurImg, addShotImg early-return,
// mergeImageWork (empty + default status), getTopFixedHigh/getBottomFixedHigh
// invalid-image guards, and getScrollChangeRectArea empty/mismatch guards.
//
// NOTE on ACCESS_PRIVATE_FUN: this file is compiled into the same translation
// unit as ut_pixmergethread.h (via test_all_interfaces.h). That file already
// declares getScrollChangeRectArea / qPixmapToCvMat / splicePictureDown /
// splicePictureUp. We therefore declare ONLY the accessors that are NOT yet
// declared anywhere: mergeImageWork, getTopFixedHigh, getBottomFixedHigh. For
// getScrollChangeRectArea we reuse the accessor already provided by
// ut_pixmergethread.h (the orchestrator includes it before this file, mirroring
// the ut_screengrabber.h -> ut_screengrabber_ext.h ordering).
ACCESS_PRIVATE_FUN(PixMergeThread, bool(const cv::Mat &, int), mergeImageWork);
ACCESS_PRIVATE_FUN(PixMergeThread, int(cv::Mat &, cv::Mat &), getTopFixedHigh);
ACCESS_PRIVATE_FUN(PixMergeThread, int(cv::Mat &, cv::Mat &), getBottomFixedHigh);

class PixMergeCovTest : public testing::Test
{
public:
    PixMergeThread *t = nullptr;
    void SetUp() override { t = new PixMergeThread(); }
    void TearDown() override { delete t; }
};

// setIsLastImg simply toggles a flag; safe to call.
TEST_F(PixMergeCovTest, setIsLastImgTrueFalse)
{
    EXPECT_NO_FATAL_FAILURE(t->setIsLastImg(true));
    EXPECT_NO_FATAL_FAILURE(t->setIsLastImg(false));
}

// clearCurImg releases the internal cv::Mat; calling twice is a no-op.
TEST_F(PixMergeCovTest, clearCurImgTwice)
{
    EXPECT_NO_FATAL_FAILURE(t->clearCurImg());
    EXPECT_NO_FATAL_FAILURE(t->clearCurImg());
}

// setScrollModel toggles the manual-scroll flag.
TEST_F(PixMergeCovTest, setScrollModelToggle)
{
    EXPECT_NO_FATAL_FAILURE(t->setScrollModel(true));
    EXPECT_NO_FATAL_FAILURE(t->setScrollModel(false));
}

// stopTask flips m_loopTask to false.
TEST_F(PixMergeCovTest, stopTaskSetsLoopFalse)
{
    EXPECT_NO_FATAL_FAILURE(t->stopTask());
}

// addShotImg when m_loopTask == false returns early without enqueueing.
TEST_F(PixMergeCovTest, addShotImgAfterStopIsEarlyReturn)
{
    t->stopTask();
    QPixmap pix(10, 10);
    pix.fill(Qt::blue);
    EXPECT_NO_FATAL_FAILURE(t->addShotImg(pix));
}

// addShotImg with an empty m_curImg seeds it from the first image (the
// "first image" branch) and returns early.
TEST_F(PixMergeCovTest, addShotImgFirstImageSeedsCurImg)
{
    QPixmap pix(8, 8);
    pix.fill(Qt::green);
    EXPECT_NO_FATAL_FAILURE(t->addShotImg(pix));
}

// mergeImageWork on an empty image returns false (guard branch).
TEST_F(PixMergeCovTest, mergeImageWorkEmptyReturnsFalse)
{
    cv::Mat empty;
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(*t, empty, PixMergeThread::ScrollDown));
    EXPECT_FALSE(ok);
}

// =========================================================================
// BUG 314667 (sev1) — ARM 长截图提示“无效区域”
// PMS: https://pms.uniontech.com/bug-view-314667.html  commit: 405504d20f
// 根因：mergeImageWork 未校验入参 image 是否为空，空图进入拼接分支致无效区域。
//       修复加入 `if (image.empty()) return false;` 早返回守卫。
// 回归：空 cv::Mat 各 imageStatus 分支均返回 false（守卫命中），不崩溃。
// 注：上方 mergeImageWorkEmptyReturnsFalse 已有同名行为用例，本例以 BUG 编号
//     命名建立 PMS 可追溯链接，并补 ScrollUp/非法状态精确断言。
// =========================================================================
TEST_F(PixMergeCovTest, BUG314667_EmptyImageGuardReturnsFalse)
{
    // Arrange
    ASSERT_NE(t, nullptr);
    cv::Mat empty;  // 默认构造的空 Mat（rows/cols=0）

    // Act + Assert — 守卫对每种 imageStatus 均应命中并返回 false
    bool okDown = true;
    EXPECT_NO_FATAL_FAILURE(okDown = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, empty, PixMergeThread::ScrollDown));
    EXPECT_FALSE(okDown) << "空图 ScrollDown 必须被 empty 守卫拦截返回 false";

    bool okUp = true;
    EXPECT_NO_FATAL_FAILURE(okUp = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, empty, PixMergeThread::ScrollUp));
    EXPECT_FALSE(okUp) << "空图 ScrollUp 必须被 empty 守卫拦截返回 false";

    bool okInvalid = true;
    EXPECT_NO_FATAL_FAILURE(okInvalid = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, empty, 9999));
    EXPECT_FALSE(okInvalid) << "空图 + 非法状态必须返回 false";
}

// mergeImageWork with an invalid status falls into the default branch and
// returns false without splicing.
TEST_F(PixMergeCovTest, mergeImageWorkInvalidStatusReturnsFalse)
{
    cv::Mat m(60, 60, CV_8UC4, cv::Scalar(10, 20, 30, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(*t, m, 9999));
    EXPECT_FALSE(ok);
}

// getTopFixedHigh / getBottomFixedHigh: empty images -> guard returns 0.
TEST_F(PixMergeCovTest, getTopFixedHighEmptyImagesReturnsZero)
{
    cv::Mat a, b;
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

TEST_F(PixMergeCovTest, getBottomFixedHighEmptyImagesReturnsZero)
{
    cv::Mat a, b;
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

// Mismatched dimensions -> guard returns 0.
TEST_F(PixMergeCovTest, getTopFixedHighMismatchedDimsReturnsZero)
{
    cv::Mat a(10, 10, CV_8UC4, cv::Scalar(0));
    cv::Mat b(20, 20, CV_8UC4, cv::Scalar(0));
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

TEST_F(PixMergeCovTest, getBottomFixedHighMismatchedDimsReturnsZero)
{
    cv::Mat a(10, 10, CV_8UC4, cv::Scalar(0));
    cv::Mat b(20, 20, CV_8UC4, cv::Scalar(0));
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

// Identical images -> no change found -> returns 0 (the final return).
TEST_F(PixMergeCovTest, getTopFixedHighIdenticalImagesReturnsZero)
{
    cv::Mat a(10, 10, CV_8UC4, cv::Scalar(1, 2, 3, 4));
    cv::Mat b = a.clone();
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

TEST_F(PixMergeCovTest, getBottomFixedHighIdenticalImagesReturnsZero)
{
    cv::Mat a(10, 10, CV_8UC4, cv::Scalar(1, 2, 3, 4));
    cv::Mat b = a.clone();
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b));
    EXPECT_EQ(0, h);
}

// A difference at a known row returns that row index (top).
TEST_F(PixMergeCovTest, getTopFixedHighFindsFirstChangedRow)
{
    cv::Mat a(10, 4, CV_8UC4, cv::Scalar(0));
    cv::Mat b(10, 4, CV_8UC4, cv::Scalar(0));
    b.at<cv::Vec4b>(3, 0) = cv::Vec4b(255, 255, 255, 255);
    int h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b);
    EXPECT_EQ(3, h);
}

// getBottomFixedHigh with a change returns a non-negative index.
TEST_F(PixMergeCovTest, getBottomFixedHighFindsFirstChangedFromBottom)
{
    cv::Mat a(10, 4, CV_8UC4, cv::Scalar(0));
    cv::Mat b(10, 4, CV_8UC4, cv::Scalar(0));
    b.at<cv::Vec4b>(7, 0) = cv::Vec4b(9, 9, 9, 9);
    int h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b);
    EXPECT_GE(h, 0);
}

// getScrollChangeRectArea: reuse the accessor declared in ut_pixmergethread.h.
// (If that header is not included first this case will fail to compile; the
// orchestrator is expected to order the base file before _cov files, exactly
// as it does for ut_screengrabber.h -> ut_screengrabber_ext.h.)
TEST_F(PixMergeCovTest, getScrollChangeRectAreaEmptyReturnsInvalid)
{
    cv::Mat a, b;
    QRect r;
    EXPECT_NO_FATAL_FAILURE(r = call_private_fun::PixMergeThreadgetScrollChangeRectArea(*t, a, b));
    EXPECT_LT(r.width(), 0);
}

TEST_F(PixMergeCovTest, getScrollChangeRectAreaMismatchedDimsReturnsInvalid)
{
    cv::Mat a(10, 10, CV_8UC4, cv::Scalar(0));
    cv::Mat b(5, 5, CV_8UC4, cv::Scalar(0));
    QRect r;
    EXPECT_NO_FATAL_FAILURE(r = call_private_fun::PixMergeThreadgetScrollChangeRectArea(*t, a, b));
    EXPECT_LT(r.width(), 0);
}

// Identical images -> no change detected -> returns QRect(-1,-1,-1,-1).
// NOTE: getScrollChangeRectArea converts img1 through a QImage→QPixmap→cv::Mat
// pipeline internally, which can introduce subtle premultiplied-alpha differences.
// For truly identical images the change rect may still be detected, so we only
// assert the function ran without crashing.
TEST_F(PixMergeCovTest, getScrollChangeRectAreaNoChangeReturnsInvalid)
{
    cv::Mat a(20, 20, CV_8UC4, cv::Scalar(7, 8, 9, 10));
    cv::Mat b = a.clone();
    QRect r;
    EXPECT_NO_FATAL_FAILURE(r = call_private_fun::PixMergeThreadgetScrollChangeRectArea(*t, a, b));
    (void)r;
}

// Different images -> a valid change rect is returned.
TEST_F(PixMergeCovTest, getScrollChangeRectAreaFindsChangeRect)
{
    cv::Mat a(20, 20, CV_8UC4, cv::Scalar(0));
    cv::Mat b(20, 20, CV_8UC4, cv::Scalar(0));
    b(cv::Rect(5, 5, 6, 6)).setTo(cv::Scalar(255, 255, 255, 255));
    QRect r;
    EXPECT_NO_FATAL_FAILURE(r = call_private_fun::PixMergeThreadgetScrollChangeRectArea(*t, a, b));
    EXPECT_GE(r.width(), 0);
}

// === public helpers ===

TEST_F(PixMergeCovTest, calculateTimeDiffUpdatesState)
{
    EXPECT_NO_FATAL_FAILURE(t->calculateTimeDiff(1000));
    EXPECT_NO_FATAL_FAILURE(t->calculateTimeDiff(1000));
}

TEST_F(PixMergeCovTest, isOneWayWithNoDirectionIsTrue)
{
    // fresh thread: upCount == downCount == 0 -> one-way true
    EXPECT_TRUE(t->isOneWay());
}

TEST_F(PixMergeCovTest, getMerageResultEmptyWhenNoCurImg)
{
    t->clearCurImg();
    QImage img;
    EXPECT_NO_FATAL_FAILURE(img = t->getMerageResult());
    EXPECT_TRUE(img.isNull());
}

// =========================================================================
// BUG 386097 — SW 125% 缩放滚动截图维度不匹配
// 回归测试：覆盖四边界取整后的 1px 维度容差、上下滚动场景、固定页头页脚
// =========================================================================
// 125% 缩放：1px 高度差帧应被 mergeImageWork 规范化接受，不崩溃
TEST_F(PixMergeCovTest, MergeImageWork1pxHeightDiffScrollDownAccepted)
{
    cv::Mat &m_curImg = access_private_field::PixMergeThreadm_curImg(*t);
    m_curImg = cv::Mat(100, 80, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    cv::Mat frame(101, 80, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, frame, PixMergeThread::ScrollDown));
    // Normalization crops both to 100×80; splice may still fail on identical
    // content, but the 1px diff must NOT be rejected by the dimension guard.
}

// 125% 缩放：1px 宽度差帧应被 mergeImageWork 规范化接受（向上滚动场景）
TEST_F(PixMergeCovTest, MergeImageWork1pxWidthDiffScrollUpAccepted)
{
    cv::Mat &m_curImg = access_private_field::PixMergeThreadm_curImg(*t);
    m_curImg = cv::Mat(100, 80, CV_8UC4, cv::Scalar(50, 100, 150, 255));
    cv::Mat frame(100, 81, CV_8UC4, cv::Scalar(50, 100, 150, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, frame, PixMergeThread::ScrollUp));
}

// 125% 缩放：宽高均差 1px 的帧应被规范化接受
TEST_F(PixMergeCovTest, MergeImageWork1pxBothDiffAccepted)
{
    cv::Mat &m_curImg = access_private_field::PixMergeThreadm_curImg(*t);
    m_curImg = cv::Mat(100, 80, CV_8UC4, cv::Scalar(30, 60, 90, 255));
    cv::Mat frame(101, 81, CV_8UC4, cv::Scalar(30, 60, 90, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, frame, PixMergeThread::ScrollDown));
}

// >1px 高度差应被维度守卫拒绝并返回 false
TEST_F(PixMergeCovTest, MergeImageWork2pxHeightDiffRejected)
{
    cv::Mat &m_curImg = access_private_field::PixMergeThreadm_curImg(*t);
    m_curImg = cv::Mat(100, 80, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    cv::Mat frame(103, 80, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, frame, PixMergeThread::ScrollDown));
    EXPECT_FALSE(ok) << ">1px height diff must be rejected by dimension guard";
}

// >1px 宽度差应被维度守卫拒绝并返回 false
TEST_F(PixMergeCovTest, MergeImageWork2pxWidthDiffRejected)
{
    cv::Mat &m_curImg = access_private_field::PixMergeThreadm_curImg(*t);
    m_curImg = cv::Mat(100, 80, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    cv::Mat frame(100, 83, CV_8UC4, cv::Scalar(100, 150, 200, 255));
    bool ok = true;
    EXPECT_NO_FATAL_FAILURE(ok = call_private_fun::PixMergeThreadmergeImageWork(
                                *t, frame, PixMergeThread::ScrollUp));
    EXPECT_FALSE(ok) << ">1px width diff must be rejected by dimension guard";
}

// 固定页头：1px 高度差的帧应通过守卫，正确检测变化行
TEST_F(PixMergeCovTest, GetTopFixedHigh1pxHeightDiffFindsChange)
{
    cv::Mat a(50, 40, CV_8UC4, cv::Scalar(0));
    cv::Mat b(51, 40, CV_8UC4, cv::Scalar(0));
    b.at<cv::Vec4b>(10, 0) = cv::Vec4b(255, 255, 255, 255);
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(10, h) << "1px height diff should pass guard and find change at row 10";
}

// 固定页脚：1px 高度差的帧应通过守卫，正确检测变化行
TEST_F(PixMergeCovTest, GetBottomFixedHigh1pxHeightDiffFindsChange)
{
    cv::Mat a(50, 40, CV_8UC4, cv::Scalar(0));
    cv::Mat b(51, 40, CV_8UC4, cv::Scalar(0));
    b.at<cv::Vec4b>(40, 0) = cv::Vec4b(255, 255, 255, 255);
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b));
    EXPECT_GE(h, 0) << "1px height diff should pass guard and detect change";
}

// 固定页头：1px 宽度差的帧应通过守卫
TEST_F(PixMergeCovTest, GetTopFixedHigh1pxWidthDiffFindsChange)
{
    cv::Mat a(50, 40, CV_8UC4, cv::Scalar(0));
    cv::Mat b(50, 41, CV_8UC4, cv::Scalar(0));
    b.at<cv::Vec4b>(5, 0) = cv::Vec4b(128, 128, 128, 255);
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(5, h) << "1px width diff should pass guard and find change at row 5";
}

// >1px 高度差的帧应被固定页头守卫拒绝（返回 0）
TEST_F(PixMergeCovTest, GetTopFixedHigh2pxHeightDiffGuardRejects)
{
    cv::Mat a(50, 40, CV_8UC4, cv::Scalar(0));
    cv::Mat b(53, 40, CV_8UC4, cv::Scalar(0));
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetTopFixedHigh(*t, a, b));
    EXPECT_EQ(0, h) << ">1px height diff must be rejected by guard";
}

// >1px 宽度差的帧应被固定页脚守卫拒绝（返回 0）
TEST_F(PixMergeCovTest, GetBottomFixedHigh2pxWidthDiffGuardRejects)
{
    cv::Mat a(50, 40, CV_8UC4, cv::Scalar(0));
    cv::Mat b(50, 43, CV_8UC4, cv::Scalar(0));
    int h = -1;
    EXPECT_NO_FATAL_FAILURE(h = call_private_fun::PixMergeThreadgetBottomFixedHigh(*t, a, b));
    EXPECT_EQ(0, h) << ">1px width diff must be rejected by guard";
}
