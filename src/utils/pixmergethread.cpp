// Copyright (C) 2020 ~ 2021 Deepin Technology Co., Ltd.
// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pixmergethread.h"

#include <QMutexLocker>
#include <QDateTime>
#include <QVector>
#include <algorithm>
#include <opencv2/imgproc/types_c.h>
const int PixMergeThread::LONG_IMG_MAX_HEIGHT = 10000;
const int PixMergeThread::TEMPLATE_HEIGHT = 50;
const int PixMergeThread::FIRST_FRAME_RETRY_LIMIT = 3;
const int PixMergeThread::AUTO_UNCHANGED_RETRY_LIMIT = 3;
const int PixMergeThread::AUTO_MISMATCH_RETRY_LIMIT = 5;

PixMergeThread::PixMergeThread(QObject *parent) : QThread(parent)
{
    m_lastTime = QDateTime::currentMSecsSinceEpoch();
}

PixMergeThread::~PixMergeThread()
{

}

void PixMergeThread::stopTask()
{
    m_loopTask = false;
}

//滚动向上时添加
void PixMergeThread::ScrollUpAddImg(const QPixmap &picture)
{
    if (m_bottomHeight == -1) {
        cv::Mat tempData = qPixmapToCvMat(picture);
        m_bottomHeight = getBottomFixedHigh(m_curImg, tempData);
        qDebug() << "计算出底部固定高度:" << m_bottomHeight;
    }
    QPair<QPixmap, PictureDirection> pair;
    QMutexLocker locker(&m_Mutex);
    if (m_bottomHeight > 0) {
        // 将图片底部固定区域裁剪掉后，加入拼接队列
        pair.first = picture.copy(0, 0, picture.width(), m_bottomHeight);
        pair.second = ScrollUp;
        m_pixImgs.enqueue(pair);
    } else {
        pair.first = picture;
        pair.second = ScrollUp;
        m_pixImgs.enqueue(pair);
    }
}

//滚动向下时添加
void PixMergeThread::ScrollDwonAddImg(const QPixmap &picture)
{
    if (m_headHeight == -1) {
        cv::Mat tempData = qPixmapToCvMat(picture);
        m_headHeight = getTopFixedHigh(m_curImg, tempData);
        qDebug() << "计算出顶部固定高度:" << m_headHeight;
    }
    QPair<QPixmap, PictureDirection> pair;
    QMutexLocker locker(&m_Mutex);
    if (m_headHeight > 0) {
        // 将图片顶部固定区域裁剪掉后，加入拼接队列
        pair.first = picture.copy(0, m_headHeight, picture.width(), picture.height() - m_headHeight);
        pair.second = ScrollDown;
        m_pixImgs.enqueue(pair);
    } else {
        pair.first = picture;
        pair.second = ScrollDown;
        m_pixImgs.enqueue(pair);
    }
}

void PixMergeThread::addShotImg(const QPixmap &picture, PictureDirection direction)
{
    if (m_loopTask == false || picture.isNull() || picture.height() <= TEMPLATE_HEIGHT)
        return;

    // 计数调试
    ++m_ImageCount;
    qDebug() << "==========" << m_ImageCount;


    if (m_curImg.empty()) {
        m_curImg = qPixmapToCvMat(picture);
        return;
    }
    //将图片去除顶部或者底部的固定区域，放入图片队列
    if (direction == ScrollDown) {
        ScrollDwonAddImg(picture);
    } else {
        ScrollUpAddImg(picture);
    }

}

QImage PixMergeThread::getMerageResult() const
{
    return  QImage(m_curImg.data, m_curImg.cols, m_curImg.rows, static_cast<int>(m_curImg.step), QImage::Format_ARGB32).copy();
}

void PixMergeThread::run()
{
    m_loopTask = true;
    while (m_loopTask) {
        while (!m_pixImgs.isEmpty()) {
            QPair<QPixmap, PictureDirection> pair;
            {
                QMutexLocker locker(&m_Mutex);
                pair = m_pixImgs.dequeue();
            }
            cv::Mat matImg = qPixmapToCvMat(pair.first);
            if (mergeImageWork(matImg, pair.second)) {
                // 更新预览图
                emit updatePreviewImg(QImage(m_curImg.data, m_curImg.cols, m_curImg.rows,
                                             static_cast<int>(m_curImg.step), QImage::Format_ARGB32).copy());
            }

        }
        QThread::currentThread()->msleep(300);
    }
}
//设置是否为手动模式
void PixMergeThread::setScrollModel(bool isManualScrollMode)
{
    m_isManualScrollModel = isManualScrollMode;
    //m_lastTime = QDateTime::currentMSecsSinceEpoch();
}

void PixMergeThread::clearCurImg()
{
    m_curImg.release();
    m_firstFramePending = true;
    m_firstFrameRetryCount = 0;
    m_unchangedRetryCount = 0;
    m_mismatchRetryCount = 0;
}

//计算时间差
void PixMergeThread::calculateTimeDiff(qint64 time)
{
    m_curTimeDiff = time - m_lastTime;
    qDebug() << "time:" << time << "m_lastTime" << m_lastTime << "m_curTimeDiff" << m_curTimeDiff;
    m_lastTime = time;
}

bool PixMergeThread::isOneWay()
{
    if (m_upCount > 0 && m_downCount > 0)
        return false;
    return true;
}

// 设置最后一张图片标记
void PixMergeThread::setIsLastImg(bool isLastImg)
{
    m_isLastPixmap = isLastImg;
}

cv::Mat PixMergeThread::qPixmapToCvMat(const QPixmap &inPixmap)
{
    //qDebug() << inPixmap.toImage().format();
    //if(QImage::Format_RGB32 == inPixmap.toImage().format()) {
    QImage   swapped = inPixmap.toImage();
    return cv::Mat(swapped.height(), swapped.width(), CV_8UC4, const_cast<uchar *>(swapped.bits()),
                   static_cast<size_t>(swapped.bytesPerLine())).clone();

    //}
}

bool PixMergeThread::mergeImageWork(const cv::Mat &image, int imageStatus)
{
    bool isSucess = false;
    switch (imageStatus) {
    case ScrollDown:
        isSucess = splicePictureDown(image);
        return isSucess;
    case ScrollUp:
        isSucess = splicePictureUp(image);
        return isSucess;
    default:
        return isSucess;
    }
}

int PixMergeThread::getTopFixedHigh(cv::Mat &img1, cv::Mat &img2)
{
    // 检查图像有效性和尺寸
    if (img1.empty() || img2.empty() || img1.cols != img2.cols || img1.rows != img2.rows) {
        qWarning() << "Invalid images for getTopFixedHigh";
        return 0;
    }

    // 计算变化部分
    for (int i = 0; i < img1.rows; ++i) {
        for (int j = 0; j < img1.cols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2.at<cv::Vec4b>(i, j)) {
                return i;
            }
        }
    }
    return 0;
}
//裁剪底部固定区域
int PixMergeThread::getBottomFixedHigh(cv::Mat &img1, cv::Mat &img2)
{
    // 检查图像有效性和尺寸
    if (img1.empty() || img2.empty() || img1.cols != img2.cols || img1.rows != img2.rows) {
        qWarning() << "Invalid images for getBottomFixedHigh";
        return 0;
    }
    
    int rowsCount = img2.rows - 1;
    // 计算变化部分
    for (int i = img1.rows - 1; i > 0; i--) {
        for (int j = 0; j < img1.cols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2.at<cv::Vec4b>(rowsCount, j)) {
                return rowsCount;
            }
        }
        --rowsCount;
        if (rowsCount < 0) break; // 防止越界
    }
    return 0;
}

//向上拼接图片
bool PixMergeThread::splicePictureUp(const cv::Mat &image)
{
    // 保存后的最后一张图片不做长度检查
    if (!m_isLastPixmap && m_curImg.rows > LONG_IMG_MAX_HEIGHT) {
        // 拼接超过了最大限度
        emit merageError(MaxHeight);
        return false;
    }

    if (image.rows <= TEMPLATE_HEIGHT) {
        emit merageError(Failed);
        return false;
    }

    ++m_MeragerCount;
    qDebug() << "********m_MeragerCount******: " << m_MeragerCount;
    m_upCount++;
    /*转灰度图像*/
    cv::Mat image1_gray, image2_gray;
    cvtColor(image, image1_gray, CV_BGR2GRAY);
    cvtColor(m_curImg, image2_gray, CV_BGR2GRAY);
    /*
     * 取图像2的全部行，1到35列作为模板
     * 这样image1作为原图，temp作为模板图像
     */
    cv::Mat temp = image1_gray(cv::Range(image.rows - TEMPLATE_HEIGHT, image.rows), cv::Range::all());
    /*结果矩阵图像,大小，数据类型*/
    cv::Mat res(image2_gray.rows - temp.rows + 1, image2_gray.cols - temp.cols + 1, CV_32FC1);
    /*模板匹配，采用归一化相关系数匹配*/
    matchTemplate(image2_gray, temp, res, CV_TM_CCOEFF_NORMED);
    /*结果矩阵阈值化处理*/
    threshold(res, res, 0.8, 1, CV_THRESH_TOZERO);
    double minVal, maxVal, thresholdv = 0.8;

    /*查找最大值及位置*/
    cv::Point minLoc, maxLoc;
    minMaxLoc(res, &minVal, &maxVal, &minLoc, &maxLoc);
    /*图像拼接*/
    cv::Mat temp1, result;
    if (maxVal >= thresholdv && maxLoc.y > 0) { //只有度量值大于阈值才认为是匹配
        result = cv::Mat::zeros(cvSize(image.cols, image.rows + m_curImg.rows - maxLoc.y - TEMPLATE_HEIGHT), image.type());
        temp1 = m_curImg(cv::Rect(0, maxLoc.y + TEMPLATE_HEIGHT, m_curImg.cols, m_curImg.rows - maxLoc.y - TEMPLATE_HEIGHT));
        image.copyTo(cv::Mat(result, cv::Rect(0, 0, image.cols, image.rows)));
        temp1.copyTo(cv::Mat(result, cv::Rect(0, image.rows, temp1.cols, temp1.rows)));
        if (result.rows == m_curImg.rows) {// 拼接前后图片高度不变
            if (m_firstFramePending) {
                cv::Mat curImg = m_curImg;//拷贝不影响m_curImg
                QRect rect = getScrollChangeRectArea(curImg, image);
                if (rect.width() < 0 || rect.height() < 0) {
                    qDebug() << "1 拼接失败了";
                    emit merageError(Failed);
                } else {
                    m_bottomHeight = -1;
                    qDebug() << "1 无效区域，点击调整捕捉区域";
                    emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                }
            } else {
                if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                    qDebug() << "=======1=滚动速度过快";
                    emit merageError(RoollingTooFast);
                } /*else {
                    qDebug() << "2 拼接失败了";
                    emit merageError(Failed);
                }*/
            }
            return false;
        } else if (result.rows < m_curImg.rows) {
            return false;
        }
        qDebug() << "拼接成功了";
        m_firstFrameRetryCount = 0;
        m_firstFramePending = false;
        m_downCount = 0;
        m_curImg = result;
        return true;
    } else {
        if (m_firstFramePending) {
            cv::Mat curImg = m_curImg;
            QRect rect = getScrollChangeRectArea(curImg, image);
            if (rect.width() < 0 || rect.height() < 0) {
                qDebug() << "3 拼接失败了";
                emit merageError(Failed);
            } else {
                m_bottomHeight = -1;
                qDebug() << "2 无效区域，点击调整捕捉区域";
                emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
            }
        } else {
            if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                qDebug() << "=======2=滚动速度过快";
                emit merageError(RoollingTooFast);
            } else {
                if (isOneWay() == true) {
                    qDebug() << "1-------m_upCount: " << m_upCount << " m_downCount: " << m_downCount;
                    qDebug() << "4 拼接失败了";
                    emit merageError(Failed);
                }
            }
        }
        return false;
    }
}

//向下拼接图片
bool PixMergeThread::splicePictureDown(const cv::Mat &image)
{
    // 保存后的最后一张图片不做长度检查
    if (!m_isLastPixmap && m_curImg.rows > LONG_IMG_MAX_HEIGHT) {
        // 拼接超过了最大限度
        emit merageError(MaxHeight);
        return false;
    }
    if (image.rows <= TEMPLATE_HEIGHT) {
        emit merageError(Failed);
        return false;
    }
    ++m_MeragerCount;
    qDebug() << "**************m_MeragerCount: " << m_MeragerCount;
    m_downCount++;
    /*转灰度图像*/
    cv::Mat image1_gray, image2_gray;
    cvtColor(m_curImg, image1_gray, CV_BGR2GRAY);
    cvtColor(image, image2_gray, CV_BGR2GRAY);
    if (image1_gray.rows < TEMPLATE_HEIGHT) {
        emit merageError(Failed);
        return false;
    }

    /*
     * 网页等纯色背景页面中，新帧顶部 TEMPLATE_HEIGHT 行可能正好全是空白，
     * 零方差模板做归一化相关匹配会得到无意义的 maxVal=1/maxLoc=0，被误判为
     * 重复帧或拼接失败。先在图像上半部分挑出纹理较丰富的若干候选条带，
     * 依次匹配，避免模板落空或落在顶部动态内容上导致误判。
     */
    const double thresholdv = 0.8;
    // 仅横向 2x 降采样做模板匹配：保持纵向像素不变以稳定得到整数位移，
    // 同时降低多候选条带匹配的计算量；多个条带的位移一致才采纳，避免周期性
    // 文字页面（文档/代码行）单条带匹配出现整行错位。
    const cv::Size smallSize(qMax(1, image2_gray.cols / 2), image2_gray.rows);
    cv::Mat small1, small2;
    cv::resize(image1_gray, small1, cv::Size(qMax(1, image1_gray.cols / 2), image1_gray.rows),
               0, 0, cv::INTER_AREA);
    cv::resize(image2_gray, small2, smallSize, 0, 0, cv::INTER_AREA);
    const int maxBandTop = qMax(0, small2.rows / 2);
    struct BandCandidate {
        int y;
        double stddev;
    };
    QVector<BandCandidate> candidates;
    for (int y = 0; y + TEMPLATE_HEIGHT <= small2.rows && y <= maxBandTop; y += TEMPLATE_HEIGHT / 2) {
        cv::Scalar mean, stddev;
        cv::meanStdDev(small2(cv::Range(y, y + TEMPLATE_HEIGHT), cv::Range::all()), mean, stddev);
        if (stddev[0] >= 2.0) {
            candidates.append({y, stddev[0]});
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const BandCandidate &a, const BandCandidate &b) {
        return a.stddev > b.stddev;
    });

    struct MatchCandidate {
        int offset;
        double score;
        int bandY;
        double stddev;
    };
    const int maxAttempts = qMin(4, candidates.size());
    QVector<MatchCandidate> matches;
    bool consensusFound = false;
    MatchCandidate consensus{0, 0.0, 0, 0.0};
    for (int i = 0; i < maxAttempts && !consensusFound; ++i) {
        const int y = candidates.at(i).y;
        cv::Mat temp = small2(cv::Range(y, y + TEMPLATE_HEIGHT), cv::Range::all());
        cv::Mat res(small1.rows - TEMPLATE_HEIGHT + 1, 1, CV_32FC1);
        matchTemplate(small1, temp, res, CV_TM_CCOEFF_NORMED);
        double minVal = 0.0, score = 0.0;
        cv::Point minLoc, maxLoc;
        minMaxLoc(res, &minVal, &score, &minLoc, &maxLoc);
        const int offset = maxLoc.y - y;
        if (score < thresholdv || offset < 0) {
            continue;
        }
        MatchCandidate current{offset, score, y, candidates.at(i).stddev};
        for (const MatchCandidate &other : matches) {
            if (qAbs(other.offset - current.offset) <= 2) {
                consensus = (other.score >= current.score) ? other : current;
                consensusFound = true;
                break;
            }
        }
        if (consensusFound) {
            break;
        }
        matches.append(current);
    }

    bool blankTemplate = candidates.isEmpty();
    bool matched = false;
    int bandY = 0;
    double bestStd = 0.0;
    double maxVal = 0.0;
    int scrollOffset = 0;
    if (consensusFound || !matches.isEmpty()) {
        const MatchCandidate chosen = consensusFound ? consensus : *std::max_element(
                matches.cbegin(), matches.cend(),
                [](const MatchCandidate &a, const MatchCandidate &b) { return a.score < b.score; });
        matched = true;
        scrollOffset = chosen.offset;
        maxVal = chosen.score;
        bandY = chosen.bandY;
        bestStd = chosen.stddev;
    }
    const bool hasMovement = matched && scrollOffset > 0;
    qDebug() << "match offset" << scrollOffset << "score" << maxVal << "bandY" << bandY
             << "templateStd" << bestStd << "blank" << blankTemplate;

    if (!hasMovement) {
        if (!m_isManualScrollModel) {
            if (blankTemplate || matched) {
                // 空白模板或重复帧：等待下一次滚动，连续无位移才认为到底/失败
                if (m_firstFramePending) {
                    if (++m_firstFrameRetryCount > FIRST_FRAME_RETRY_LIMIT) {
                        qDebug() << "2 自动滚动首帧多次未产生位移";
                        emit merageError(Failed);
                    } else {
                        qDebug() << "2 自动滚动首帧未产生位移，等待下一次滚动";
                    }
                } else if (++m_unchangedRetryCount > AUTO_UNCHANGED_RETRY_LIMIT) {
                    qDebug() << "自动滚动连续无位移，认为滚动到底";
                    emit merageError(ReachBottom);
                } else {
                    qDebug() << "自动滚动帧无位移，等待下一帧" << m_unchangedRetryCount;
                }
                return false;
            }
            if (++m_mismatchRetryCount > AUTO_MISMATCH_RETRY_LIMIT) {
                qDebug() << "2 自动滚动连续匹配失败";
                emit merageError(Failed);
                return false;
            }
            if (m_firstFramePending) {
                cv::Mat curImg = m_curImg;
                QRect rect = getScrollChangeRectArea(curImg, image);
                if (rect.width() < 0 || rect.height() < 0) {
                    qDebug() << "2 拼接到重复图片，拼接到低了";
                    emit merageError(ReachBottom);
                } else {
                    m_headHeight = -1;
                    qDebug() << "2 无效区域，点击调整捕捉区域";
                    emit invalidAreaError(InvalidArea, rect);
                }
            } else {
                qDebug() << "2 自动滚动帧匹配失败，等待下一帧" << m_mismatchRetryCount;
            }
            return false;
        }

        cv::Mat curImg = m_curImg;//拷贝不影响m_curImg
        QRect rect = getScrollChangeRectArea(curImg, image);
        if (m_MeragerCount == 1) {
            if (rect.width() < 0 || rect.height() < 0) {
                qDebug() << "3 拼接失败了";
                emit merageError(Failed);
            } else {
                m_headHeight = -1;
                qDebug() << "2 无效区域，点击调整捕捉区域";
                emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
            }
        } else {
            if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                qDebug() << "=====2===滚动速度过快";
                emit merageError(RoollingTooFast);
            } else {
                if (isOneWay() == true) {
                    qDebug() << "1-------m_upCount: " << m_upCount << " m_downCount: " << m_downCount;
                    qDebug() << "4 拼接失败了";
                    emit merageError(Failed);
                }
            }
        }
        return false;
    }

    /*图像拼接*/
    cv::Mat temp1, result;
    result = cv::Mat::zeros(cvSize(m_curImg.cols, scrollOffset + image.rows), m_curImg.type());
    temp1 = m_curImg(cv::Rect(0, 0, m_curImg.cols, scrollOffset));
    /*将图1中未被新帧覆盖的部分和新帧拷贝到result*/
    temp1.copyTo(cv::Mat(result, cv::Rect(0, 0, m_curImg.cols, scrollOffset)));
    image.copyTo(cv::Mat(result, cv::Rect(0, scrollOffset, image.cols, image.rows)));
    if (result.rows <= m_curImg.rows) {
        if (!m_isManualScrollModel) {
            if (++m_unchangedRetryCount > AUTO_UNCHANGED_RETRY_LIMIT) {
                qDebug() << "自动滚动连续无新内容，认为滚动到底";
                emit merageError(ReachBottom);
            } else {
                qDebug() << "自动滚动帧无新内容，等待下一帧" << m_unchangedRetryCount;
            }
        }
        return false;
    }
    qDebug() << "拼接成功了";
    m_firstFrameRetryCount = 0;
    m_unchangedRetryCount = 0;
    m_mismatchRetryCount = 0;
    m_firstFramePending = false;
    m_upCount = 0;
    m_curImg = result;
    return true;
}

//计算可以滚动的区域
QRect PixMergeThread::getScrollChangeRectArea(cv::Mat &img1, const cv::Mat &img2)
{
    // 检查输入图像有效性
    if (img1.empty() || img2.empty()) {
        qWarning() << "Empty images in getScrollChangeRectArea";
        return QRect(-1, -1, -1, -1);
    }
    
    QImage tempImg = QImage(img1.data, img1.cols, img1.rows, static_cast<int>(img1.step), QImage::Format_ARGB32);
    if (m_headHeight > 0 && m_headHeight < tempImg.height()) {
        tempImg = tempImg.copy(0, m_headHeight, tempImg.width(), tempImg.height() - m_headHeight);
    }
    if (m_bottomHeight > 0 && m_bottomHeight < tempImg.height()) {
        tempImg = tempImg.copy(0, 0, tempImg.width(), m_bottomHeight);
    }
    img1 = qPixmapToCvMat(QPixmap::fromImage(tempImg));

    // 再次检查处理后的图像
    if (img1.empty() || img1.cols != img2.cols || img1.rows != img2.rows) {
        qWarning() << "Image dimension mismatch in getScrollChangeRectArea"
                   << "img1:" << img1.cols << "x" << img1.rows 
                   << "img2:" << img2.cols << "x" << img2.rows;
        return QRect(-1, -1, -1, -1);
    }

    int minI = img1.rows;
    int minJ = img1.cols;
    int maxI = 0;
    int maxJ = 0;
    
    // 计算变化部分
    for (int i = 0; i < img1.rows; ++i) {
        for (int j = 0; j < img1.cols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2.at<cv::Vec4b>(i, j)) {
                if (i < minI) minI = i;
                if (j < minJ) minJ = j;
                if (i > maxI) maxI = i;
                if (j > maxJ) maxJ = j;
            }
        }
    }
    
    // 检查是否找到了有效的变化区域
    if (minI >= img1.rows || minJ >= img1.cols) {
        qWarning() << "No changes detected in getScrollChangeRectArea";
        return QRect(-1, -1, -1, -1);
    }
    
    qDebug() << "minJ: " << minJ << "minI:" << minI << "maxJ - minJ:" << maxJ - minJ << "maxI - minI" << maxI - minI;
    return QRect(minJ, minI + m_headHeight, maxJ - minJ, maxI - minI);
}



