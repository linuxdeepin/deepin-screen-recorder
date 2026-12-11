// Copyright (C) 2020-2026 ~ 2021 Deepin Technology Co., Ltd.
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pixmergethread.h"
#include "log.h"

#include <QMutexLocker>
#include <QDateTime>
#include <opencv2/imgproc/types_c.h>

static void blendVerticalSeamBand(cv::Mat &dst, const cv::Mat &a, const cv::Mat &b, int yDst, int bandH)
{
    // Feather blend two same-size BGRA bands into dst at yDst.
    // dst/a/b must be CV_8UC4 and have identical width/height (height==bandH).
    if (bandH <= 0) {
        return;
    }
    if (dst.empty() || a.empty() || b.empty()) {
        return;
    }
    if (dst.type() != CV_8UC4 || a.type() != CV_8UC4 || b.type() != CV_8UC4) {
        return;
    }
    if (a.cols != b.cols || a.rows != b.rows || a.rows != bandH) {
        return;
    }
    if (yDst < 0 || yDst + bandH > dst.rows || a.cols > dst.cols) {
        return;
    }

    // Use OpenCV vectorized ops (faster than per-pixel loops).
    // Alpha channel is forced to 255 because the stitched preview/output is treated as opaque ARGB32 in Qt.
    // (The upstream pipeline uses QImage::Format_ARGB32 for preview and saving; keeping alpha from sources can
    // introduce unexpected transparency artifacts in the merged image.)
    cv::Mat a32, b32;
    a.convertTo(a32, CV_32FC4);
    b.convertTo(b32, CV_32FC4);

    // Build vertical ramp alphaB in [0..1] with shape (bandH x cols)
    cv::Mat alphaCol(bandH, 1, CV_32FC1);
    if (bandH == 1) {
        alphaCol.at<float>(0, 0) = 1.0f;
    } else {
        for (int r = 0; r < bandH; ++r) {
            alphaCol.at<float>(r, 0) = static_cast<float>(r) / static_cast<float>(bandH - 1);
        }
    }
    cv::Mat alphaB;
    cv::repeat(alphaCol, 1, a.cols, alphaB);
    cv::Mat alphaA = 1.0f - alphaB;

    std::array<cv::Mat, 4> aCh;
    std::array<cv::Mat, 4> bCh;
    cv::split(a32, aCh.data());
    cv::split(b32, bCh.data());

    std::array<cv::Mat, 4> outCh;
    for (int k = 0; k < 3; ++k) {
        outCh[k] = aCh[k].mul(alphaA) + bCh[k].mul(alphaB);
    }
    outCh[3] = cv::Mat(a.rows, a.cols, CV_32FC1, cv::Scalar(255.0f));

    cv::Mat out32;
    cv::merge(outCh.data(), 4, out32);
    cv::Mat out8;
    out32.convertTo(out8, CV_8UC4);
    out8.copyTo(dst(cv::Rect(0, yDst, out8.cols, out8.rows)));
}

const int PixMergeThread::LONG_IMG_MAX_HEIGHT = 10000;
const int PixMergeThread::TEMPLATE_HEIGHT = 50;

PixMergeThread::PixMergeThread(QObject *parent) : QThread(parent)
{
#if (QT_VERSION_MAJOR == 5)
    m_lastTime = int(QDateTime::currentDateTime().toTime_t());
#elif (QT_VERSION_MAJOR == 6)
    m_lastTime = int(QDateTime::currentDateTime().toSecsSinceEpoch());
#endif
    qCDebug(dsrApp) << "PixMergeThread initialized";
}

PixMergeThread::~PixMergeThread()
{
    qCDebug(dsrApp) << "PixMergeThread destructor called.";
}

void PixMergeThread::stopTask()
{
    m_loopTask = false;
    qCDebug(dsrApp) << "Stopping task loop.";
}

//滚动向上时添加
void PixMergeThread::ScrollUpAddImg(const QPixmap &picture)
{
    qCDebug(dsrApp) << "Adding image for scroll up.";
    if (m_bottomHeight == -1) {
        cv::Mat tempData = qPixmapToCvMat(picture);
        m_bottomHeight = getBottomFixedHigh(m_curImg, tempData);
        qCDebug(dsrApp) << "计算出底部固定高度:" << m_bottomHeight;
    }
    QPair<QPixmap, PictureDirection> pair;
    QMutexLocker locker(&m_Mutex);
    if (m_bottomHeight > 0) {
        // 将图片底部固定区域裁剪掉后，加入拼接队列
        pair.first = picture.copy(0, 0, picture.width(), m_bottomHeight);
        pair.second = ScrollUp;
        m_pixImgs.enqueue(pair);
        qCDebug(dsrApp) << "Added cropped image to queue, height:" << m_bottomHeight;
    } else {
        pair.first = picture;
        pair.second = ScrollUp;
        m_pixImgs.enqueue(pair);
        qCDebug(dsrApp) << "Added full image to queue";
    }
}

//滚动向下时添加
void PixMergeThread::ScrollDwonAddImg(const QPixmap &picture)
{
    qCDebug(dsrApp) << "Adding image for scroll down.";
    if (m_headHeight == -1) {
        cv::Mat tempData = qPixmapToCvMat(picture);
        m_headHeight = getTopFixedHigh(m_curImg, tempData);
        qCDebug(dsrApp) << "Calculated top fixed height:" << m_headHeight;
    }
    QPair<QPixmap, PictureDirection> pair;
    QMutexLocker locker(&m_Mutex);
    if (m_headHeight > 0) {
        // 将图片顶部固定区域裁剪掉后，加入拼接队列
        pair.first = picture.copy(0, m_headHeight, picture.width(), picture.height() - m_headHeight);
        pair.second = ScrollDown;
        m_pixImgs.enqueue(pair);
        qCDebug(dsrApp) << "Added cropped image to queue, head height:" << m_headHeight;
    } else {
        pair.first = picture;
        pair.second = ScrollDown;
        m_pixImgs.enqueue(pair);
        qCDebug(dsrApp) << "Added full image to queue for ScrollDown.";
    }
}

void PixMergeThread::addShotImg(const QPixmap &picture, PictureDirection direction)
{
    qCDebug(dsrApp) << "Adding shot image with direction:" << direction;
    if (m_loopTask == false) {
        qCDebug(dsrApp) << "Task stopped, image not added";
        return;
    }

    // 计数调试
    ++m_ImageCount;
    qCDebug(dsrApp) << "==========" << m_ImageCount;


    if (m_curImg.empty()) {
        m_curImg = qPixmapToCvMat(picture);
        qCDebug(dsrApp) << "First image initialized.";
        return;
    }
    // 自动方向无法提前裁剪固定页头/页脚，先整帧入队，由工作线程判定方向。
    if (direction == Auto) {
        QMutexLocker locker(&m_Mutex);
        m_pixImgs.enqueue(qMakePair(picture, Auto));
        return;
    }
    //将图片去除顶部或者底部的固定区域，放入图片队列
    if (direction == ScrollDown) {
        qCDebug(dsrApp) << "Calling ScrollDwonAddImg.";
        ScrollDwonAddImg(picture);
    } else {
        qCDebug(dsrApp) << "Calling ScrollUpAddImg.";
        ScrollUpAddImg(picture);
    }
}

QImage PixMergeThread::getMerageResult() const
{
    qCDebug(dsrApp) << "Getting merged image result.";
    return  QImage(m_curImg.data, m_curImg.cols, m_curImg.rows, static_cast<int>(m_curImg.step), QImage::Format_ARGB32).copy();
}

void PixMergeThread::run()
{
    qCInfo(dsrApp) << "PixMergeThread started running";
    while (m_loopTask || hasPendingImages()) {
        while (hasPendingImages()) {
            QPair<QPixmap, PictureDirection> pair;
            {
                QMutexLocker locker(&m_Mutex);
                pair = m_pixImgs.dequeue();
            }
            cv::Mat matImg = qPixmapToCvMat(pair.first);
            if (mergeImageWork(matImg, pair.second)) {
                // 更新预览图
                // The signal crosses from the merge worker to the GUI thread.
                // Deep-copy here so the preview does not keep referencing
                // m_curImg while the worker continues stitching.
                emit updatePreviewImg(QImage(m_curImg.data, m_curImg.cols, m_curImg.rows,
                                             static_cast<int>(m_curImg.step), QImage::Format_ARGB32).copy());
                qCDebug(dsrApp) << "Preview image updated";
            }
        }
        if (!m_loopTask)
            break;
        QThread::currentThread()->msleep(50);
    }
    qCDebug(dsrApp) << "Thread run loop finished.";
}
//设置是否为手动模式
void PixMergeThread::setScrollModel(bool isManualScrollMode)
{
    m_isManualScrollModel = isManualScrollMode;
    qCDebug(dsrApp) << "Setting scroll mode to manual:" << isManualScrollMode;
    //m_lastTime = QDateTime::currentDateTime().toTime_t();
}

void PixMergeThread::clearCurImg()
{
    m_curImg.release();
    qCDebug(dsrApp) << "Cleared current image.";
}

//计算时间差
void PixMergeThread::calculateTimeDiff(int time)
{
    m_curTimeDiff = (time - m_lastTime) * 100;
    qCDebug(dsrApp) << "Calculated time difference: " << m_curTimeDiff << " from time: " << time << " last time: " << m_lastTime;
    m_lastTime = time;
}

bool PixMergeThread::hasPendingImages()
{
    QMutexLocker locker(&m_Mutex);
    return !m_pixImgs.isEmpty();
}

int PixMergeThread::pendingImageCount()
{
    QMutexLocker locker(&m_Mutex);
    return m_pixImgs.size();
}

bool PixMergeThread::dropOldestPending()
{
    QMutexLocker locker(&m_Mutex);
    if (m_pixImgs.isEmpty())
        return false;
    m_pixImgs.dequeue();
    return true;
}

bool PixMergeThread::isOneWay()
{
    qCDebug(dsrApp) << "Checking if scroll is one way.";
    if (m_upCount > 0 && m_downCount > 0)
        return false;
    return true;
}

// 设置最后一张图片标记
void PixMergeThread::setIsLastImg(bool isLastImg)
{
    m_isLastPixmap = isLastImg;
    qCDebug(dsrApp) << "Setting isLastImg flag to:" << isLastImg;
}

cv::Mat PixMergeThread::qPixmapToCvMat(const QPixmap &inPixmap)
{
    qCDebug(dsrApp) << "Converting QPixmap to cv::Mat.";
    //qDebug() << inPixmap.toImage().format();
    //if(QImage::Format_RGB32 == inPixmap.toImage().format()) {
    QImage   swapped = inPixmap.toImage();
    return cv::Mat(swapped.height(), swapped.width(), CV_8UC4, const_cast<uchar *>(swapped.bits()),
                   static_cast<size_t>(swapped.bytesPerLine())).clone();

    //}
}

bool PixMergeThread::mergeImageWork(const cv::Mat &image, int imageStatus)
{
    qCDebug(dsrApp) << "Merging image with status:" << imageStatus;
    if (image.empty()) {
        qCWarning(dsrApp) << "Input image is empty for merge operation";
        return false;
    }

    // Canonical size normalization: reject >1px difference in either
    // width or height, crop both frames to the minimum common size. The
    // first frame and subsequent frames can differ by 1px in width or height
    // due to fractional DPR four-boundary rounding. Normalize all four
    // edges here so downstream detection, matching, fixed-header/footer and
    // copy logic operates on identical dimensions for both scroll directions.
    if (!m_curImg.empty()) {
        if (qAbs(image.cols - m_curImg.cols) > 1) {
            qCWarning(dsrApp) << "Column dimension mismatch >1px, rejecting frame:"
                              << "image.cols=" << image.cols
                              << "m_curImg.cols=" << m_curImg.cols;
            emit merageError(Failed);
            return false;
        }
        if (qAbs(image.rows - m_curImg.rows) > 1) {
            qCWarning(dsrApp) << "Row dimension mismatch >1px, rejecting frame:"
                              << "image.rows=" << image.rows
                              << "m_curImg.rows=" << m_curImg.rows;
            emit merageError(Failed);
            return false;
        }
        int canonicalCols = qMin(image.cols, m_curImg.cols);
        int canonicalRows = qMin(image.rows, m_curImg.rows);
        if (m_curImg.cols != canonicalCols || m_curImg.rows != canonicalRows) {
            m_curImg = m_curImg(cv::Rect(0, 0, canonicalCols, canonicalRows)).clone();
        }
    }
    cv::Mat imageNorm = (!m_curImg.empty()
                         && (image.cols != m_curImg.cols || image.rows != m_curImg.rows))
        ? image(cv::Rect(0, 0, m_curImg.cols, m_curImg.rows)).clone() : image;

    bool isSucess = false;
    switch (imageStatus) {
    case ScrollDown:
        qCDebug(dsrApp) << "Merging image for ScrollDown.";
        isSucess = splicePictureDown(imageNorm);
        return isSucess;
    case ScrollUp:
        qCDebug(dsrApp) << "Merging image for ScrollUp.";
        isSucess = splicePictureUp(imageNorm);
        return isSucess;
    case Auto: {
        PictureDirection detected = ScrollDown;
        if (!detectDirection(imageNorm, &detected))
            return false;
        qCDebug(dsrApp) << "Auto-detected scroll direction:" << detected;
        return detected == ScrollDown ? splicePictureDown(imageNorm)
                                      : splicePictureUp(imageNorm);
    }
    default:
        qCWarning(dsrApp) << "Invalid image status for merge operation:" << imageStatus;
        return isSucess;
    }
}

int PixMergeThread::getTopFixedHigh(cv::Mat &img1, cv::Mat &img2)
{
    qCDebug(dsrApp) << "Calculating top fixed height.";

    // 检查图像有效性和尺寸（允许1px精度误差，兼容分数缩放）
    if (img1.empty() || img2.empty() || qAbs(img1.cols - img2.cols) > 1 || qAbs(img1.rows - img2.rows) > 1) {
        qCWarning(dsrApp) << "Invalid images for getTopFixedHigh";
        return 0;
    }

    // 计算变化部分（按较小尺寸遍历，兼容1px精度误差）
    int cmpRows = qMin(img1.rows, img2.rows);
    int cmpCols = qMin(img1.cols, img2.cols);
    for (int i = 0; i < cmpRows; ++i) {
        for (int j = 0; j < cmpCols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2.at<cv::Vec4b>(i, j)) {
                return i;
            }
        }
    }
    qCDebug(dsrApp) << "No top fixed height found, returning 0.";
    return 0;
}
//裁剪底部固定区域
int PixMergeThread::getBottomFixedHigh(cv::Mat &img1, cv::Mat &img2)
{
    qCDebug(dsrApp) << "Calculating bottom fixed height.";
    // 检查图像有效性和尺寸（允许1px精度误差，兼容分数缩放）
    if (img1.empty() || img2.empty() || qAbs(img1.cols - img2.cols) > 1 || qAbs(img1.rows - img2.rows) > 1) {
        qCWarning(dsrApp) << "Invalid images for getBottomFixedHigh";
        return 0;
    }

    // 计算变化部分（按较小尺寸遍历，兼容1px精度误差）
    int cmpRows = qMin(img1.rows, img2.rows);
    int cmpCols = qMin(img1.cols, img2.cols);
    int rowsCount = cmpRows - 1;
    for (int i = cmpRows - 1; i > 0; i--) {
        for (int j = 0; j < cmpCols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2.at<cv::Vec4b>(rowsCount, j)) {
                qCDebug(dsrApp) << "Found bottom fixed height:" << rowsCount;
                return rowsCount;
            }
        }
        --rowsCount;
        if (rowsCount < 0) break; // 防止越界
    }
    qCDebug(dsrApp) << "No bottom fixed height found, returning 0.";
    return 0;
}

// 通过同时匹配新帧顶部和底部，判断用户当前是向下还是向上滚动。
bool PixMergeThread::detectDirection(const cv::Mat &image, PictureDirection *direction)
{
    if (!direction || m_curImg.empty() || image.empty()
            || image.rows <= TEMPLATE_HEIGHT
            || m_curImg.rows < TEMPLATE_HEIGHT
            || qAbs(image.cols - m_curImg.cols) > 1) {
        return false;
    }

    cv::Mat currentGray;
    cv::Mat newGray;
    cvtColor(m_curImg, currentGray, CV_BGR2GRAY);
    cvtColor(image, newGray, CV_BGR2GRAY);

    struct Candidate
    {
        PictureDirection direction;
        double score;
    };
    QList<Candidate> candidates;

    auto evaluate = [&](const cv::Mat &tpl, PictureDirection candidateDirection,
                         bool upward) {
        if (currentGray.rows < tpl.rows)
            return;
        // Crop both to canonical (min) columns to avoid OpenCV assertion when
        // widths differ by 1px due to fractional DPR rounding.
        int cmpCols = qMin(currentGray.cols, tpl.cols);
        cv::Mat curCropped = (currentGray.cols > cmpCols)
            ? currentGray.colRange(0, cmpCols).clone() : currentGray;
        cv::Mat tplCropped = (tpl.cols > cmpCols)
            ? tpl.colRange(0, cmpCols).clone() : tpl;
        cv::Mat result(curCropped.rows - tplCropped.rows + 1,
                       curCropped.cols - tplCropped.cols + 1,
                       CV_32FC1);
        matchTemplate(curCropped, tplCropped, result, CV_TM_CCOEFF_NORMED);
        double minValue = 0.0;
        double maxValue = 0.0;
        cv::Point minLocation;
        cv::Point maxLocation;
        minMaxLoc(result, &minValue, &maxValue, &minLocation, &maxLocation);
        if (maxValue < 0.8 || maxLocation.y <= 0)
            return;
        // 静止画面底边模板会匹配到长图最底部，这不是向上滚动。
        if (upward && maxLocation.y >= currentGray.rows - TEMPLATE_HEIGHT)
            return;
        candidates.append({candidateDirection, maxValue});
    };

    evaluate(newGray.rowRange(0, TEMPLATE_HEIGHT), ScrollDown, false);
    evaluate(newGray.rowRange(image.rows - TEMPLATE_HEIGHT, image.rows),
             ScrollUp, true);

    if (candidates.isEmpty()) {
        // Manual scrolling can legitimately produce frames before the user
        // moves the page, or frames containing unrelated animation. Idle
        // frames are not a merge failure; wait for a frame with a detectable
        // displacement instead of terminating the screenshot session.
        if (m_isManualScrollModel)
            return false;
        ++m_autoDirectionFailures;
        if (m_autoDirectionFailures >= 3) {
            m_autoDirectionFailures = 0;
            emit merageError(Failed);
        }
        return false;
    }

    auto best = candidates.first();
    for (const Candidate &candidate : candidates) {
        if (candidate.score > best.score)
            best = candidate;
    }
    *direction = best.direction;
    m_autoDirectionFailures = 0;
    return true;
}

//向上拼接图片
bool PixMergeThread::splicePictureUp(const cv::Mat &image)
{
    qCDebug(dsrApp) << "Splicing picture upwards.";
    // 保存后的最后一张图片不做长度检查
    if (!m_isLastPixmap && m_curImg.rows > LONG_IMG_MAX_HEIGHT) {
        // 拼接超过了最大限度
        qCWarning(dsrApp) << "Image height exceeds maximum limit:" << LONG_IMG_MAX_HEIGHT;
        emit merageError(MaxHeight);
        return false;
    }

    if (image.rows <= TEMPLATE_HEIGHT) {
        qCWarning(dsrApp) << "Image height is too small for splicing, minimum required:" << TEMPLATE_HEIGHT;
        emit merageError(Failed);
        return false;
    }

    ++m_MeragerCount;
    qCDebug(dsrApp) << "Merge count increased to:" << m_MeragerCount;
    m_upCount++;
    /*转灰度图像*/
    cv::Mat image1_gray, image2_gray;
    cvtColor(image, image1_gray, CV_BGR2GRAY);
    cvtColor(m_curImg, image2_gray, CV_BGR2GRAY);
    // 统一两图宽度到 canonical size，消除 1px 差异导致的
    // matchTemplate 断言与 copyTo ROI 越界/黑边
    int canonicalCols = qMin(image1_gray.cols, image2_gray.cols);
    if (image1_gray.cols != canonicalCols)
        image1_gray = image1_gray.colRange(0, canonicalCols).clone();
    if (image2_gray.cols != canonicalCols)
        image2_gray = image2_gray.colRange(0, canonicalCols).clone();
    // 统一两图高度到 canonical size，消除 1px 差异导致的
    // copyTo ROI 越界/黑边
    int canonicalRows = qMin(image1_gray.rows, image2_gray.rows);
    if (image1_gray.rows != canonicalRows)
        image1_gray = image1_gray.rowRange(0, canonicalRows).clone();
    if (image2_gray.rows != canonicalRows)
        image2_gray = image2_gray.rowRange(0, canonicalRows).clone();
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
        if (temp1.empty()) {
            qCWarning(dsrApp) << "Failed to extract template region for upward splicing";
            return false;
        }

        // Compose with seam blending (reduce visible horizontal band).
        image.copyTo(cv::Mat(result, cv::Rect(0, 0, image.cols, image.rows)));
        // Seam band: image bottom TEMPLATE_HEIGHT overlaps with cur around maxLoc.y..maxLoc.y+TEMPLATE_HEIGHT
        if (TEMPLATE_HEIGHT > 0
            && image.rows >= TEMPLATE_HEIGHT
            && m_curImg.rows >= maxLoc.y + TEMPLATE_HEIGHT) {
            const cv::Mat a = image(cv::Rect(0, image.rows - TEMPLATE_HEIGHT, image.cols, TEMPLATE_HEIGHT));
            const cv::Mat b = m_curImg(cv::Rect(0, maxLoc.y, m_curImg.cols, TEMPLATE_HEIGHT));
            blendVerticalSeamBand(result, a, b, image.rows - TEMPLATE_HEIGHT, TEMPLATE_HEIGHT);
        }
        temp1.copyTo(cv::Mat(result, cv::Rect(0, image.rows, temp1.cols, temp1.rows)));
        if (result.rows == m_curImg.rows) {// 拼接前后图片高度不变
            if (m_MeragerCount == 1) {
                cv::Mat curImg = m_curImg;//拷贝不影响m_curImg
                QRect rect = getScrollChangeRectArea(curImg, image);
                if (rect.width() < 0 || rect.height() < 0) {
                    qCDebug(dsrApp) << "1 拼接失败了";
                    emit merageError(Failed);
                } else {
                    m_bottomHeight = -1;
                    qCDebug(dsrApp) << "1 无效区域，点击调整捕捉区域";
                    emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                }
            } else {
                if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                    qCDebug(dsrApp) << "=======1=滚动速度过快";
                    emit merageError(RoollingTooFast);
                } /*else {
                    qCDebug(dsrApp) << "2 拼接失败了";
                    emit merageError(Failed);
                }*/
            }
            return false;
        } else if (result.rows < m_curImg.rows) {
            qCWarning(dsrApp) << "Result image height is smaller than current image";
            return false;
        }
        qCDebug(dsrApp) << "拼接成功了";
        m_downCount = 0;
        m_curImg = result;
        return true;
    } else {
        if (m_MeragerCount == 1) {
            cv::Mat curImg = m_curImg;
            QRect rect = getScrollChangeRectArea(curImg, image);
            if (rect.width() < 0 || rect.height() < 0) {
                qCDebug(dsrApp) << "3 拼接失败了";
                emit merageError(Failed);
            } else {
                m_bottomHeight = -1;
                qCDebug(dsrApp) << "2 无效区域，点击调整捕捉区域";
                emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
            }
        } else {
            if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                qCDebug(dsrApp) << "=======2=滚动速度过快";
                emit merageError(RoollingTooFast);
            } else {
                if (isOneWay() == true) {
                    qCDebug(dsrApp) << "1-------m_upCount: " << m_upCount << " m_downCount: " << m_downCount;
                    qCDebug(dsrApp) << "4 拼接失败了";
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
        qCWarning(dsrApp) << "Image height exceeds maximum limit:" << LONG_IMG_MAX_HEIGHT;
        emit merageError(MaxHeight);
        return false;
    }
    if (image.rows <= TEMPLATE_HEIGHT) {
        qCWarning(dsrApp) << "Image height is too small for splicing, minimum required:" << TEMPLATE_HEIGHT;
        emit merageError(Failed);
        return false;
    }
    ++m_MeragerCount;
    qCDebug(dsrApp) << "**************m_MeragerCount: " << m_MeragerCount;
    m_downCount++;
    /*转灰度图像*/
    cv::Mat image1_gray, image2_gray;
    cvtColor(m_curImg, image1_gray, CV_BGR2GRAY);
    cvtColor(image, image2_gray, CV_BGR2GRAY);
    // 统一两图宽度到 canonical size，消除 1px 差异导致的
    // matchTemplate 断言与 copyTo ROI 越界/黑边
    int canonicalCols = qMin(image1_gray.cols, image2_gray.cols);
    if (image1_gray.cols != canonicalCols)
        image1_gray = image1_gray.colRange(0, canonicalCols).clone();
    if (image2_gray.cols != canonicalCols)
        image2_gray = image2_gray.colRange(0, canonicalCols).clone();
    // 统一两图高度到 canonical size，消除 1px 差异导致的
    // copyTo ROI 越界/黑边
    int canonicalRows = qMin(image1_gray.rows, image2_gray.rows);
    if (image1_gray.rows != canonicalRows)
        image1_gray = image1_gray.rowRange(0, canonicalRows).clone();
    if (image2_gray.rows != canonicalRows)
        image2_gray = image2_gray.rowRange(0, canonicalRows).clone();
    //imwrite("m_curImg.png",m_curImg);
    //imwrite("image.png",image);
    /*
     * 取图像2的全部行，1到35列作为模板
     * 这样image1作为原图，temp作为模板图像
     */
    cv::Mat temp = image2_gray(cv::Range(0, TEMPLATE_HEIGHT), cv::Range::all());
    /*结果矩阵图像,大小，数据类型*/
    cv::Mat res(image1_gray.rows - temp.rows + 1, image2_gray.cols - temp.cols + 1, CV_32FC1);
    /*模板匹配，采用归一化相关系数匹配*/
    matchTemplate(image1_gray, temp, res, CV_TM_CCOEFF_NORMED);
    /*结果矩阵阈值化处理*/
    threshold(res, res, 0.8, 1, CV_THRESH_TOZERO);
    double minVal, maxVal, thresholdv = 0.8;

    /*查找最大值及位置*/
    cv::Point minLoc, maxLoc;
    minMaxLoc(res, &minVal, &maxVal, &minLoc, &maxLoc);
    /*图像拼接*/
    cv::Mat temp1, result;
    if (maxVal >= thresholdv && maxLoc.y > 0) { //只有度量值大于阈值才认为是匹配
        result = cv::Mat::zeros(cvSize(m_curImg.cols, maxLoc.y + image.rows), m_curImg.type());
        temp1 = m_curImg(cv::Rect(0, 0, m_curImg.cols, maxLoc.y));
        if (temp1.empty()) {
            qCWarning(dsrApp) << "Failed to extract template region for downward splicing";
            return false;
        }

        /*将图1的非模板部分和图2拷贝到result（并在接缝处做融合，避免横向接缝条带）*/
        temp1.copyTo(cv::Mat(result, cv::Rect(0, 0, m_curImg.cols, maxLoc.y)));
        image.copyTo(cv::Mat(result, cv::Rect(0, maxLoc.y, image.cols, image.rows)));
        // Seam band: cur at [maxLoc.y .. maxLoc.y+TEMPLATE_HEIGHT) overlaps with image top band.
        if (TEMPLATE_HEIGHT > 0
            && image.rows >= TEMPLATE_HEIGHT
            && m_curImg.rows >= maxLoc.y + TEMPLATE_HEIGHT
            && result.rows >= maxLoc.y + TEMPLATE_HEIGHT) {
            const cv::Mat a = m_curImg(cv::Rect(0, maxLoc.y, m_curImg.cols, TEMPLATE_HEIGHT));
            const cv::Mat b = image(cv::Rect(0, 0, image.cols, TEMPLATE_HEIGHT));
            blendVerticalSeamBand(result, a, b, maxLoc.y, TEMPLATE_HEIGHT);
        }
        if (result.rows == m_curImg.rows) {// 拼接前后图片高度不变
            cv::Mat curImg = m_curImg;
            QRect rect = getScrollChangeRectArea(curImg, image);
            if (m_isManualScrollModel == false) { //自动滚动时异常处理
                if (m_MeragerCount == 1) {
                    if (rect.width() < 0 || rect.height() < 0) {
                        qCDebug(dsrApp) << "1 拼接失败了";
                        emit merageError(Failed);
                    } else {
                        m_headHeight = -1;
                        qCDebug(dsrApp) << "1 无效区域，点击调整捕捉区域";
                        emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                    }
                } else {
                    qCDebug(dsrApp) << "======1==拼接到重复图片，拼接到低了=====";
                    emit merageError(ReachBottom);
                }
            } else {//手动滚动
                if (m_MeragerCount == 1) {
                    if (rect.width() < 0 || rect.height() < 0) {
                        qCDebug(dsrApp) << "1 拼接失败了";
                        emit merageError(Failed);
                    } else {
                        m_headHeight = -1;
                        qCDebug(dsrApp) << "1 无效区域，点击调整捕捉区域";
                        emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                    }
                } else {
                    if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                        qCDebug(dsrApp) << "====1====滚动速度过快";
                        emit merageError(RoollingTooFast);
                    } /*else {
                        qCDebug(dsrApp) << "2 拼接失败了";
                        emit merageError(Failed);
                    }*/
                }
            }
            return false;
        } else if (result.rows < m_curImg.rows) {
            qCDebug(dsrApp) << "===result.rows < m_curImg.rows";
            return false;
        }
        qCDebug(dsrApp) << "拼接成功了";
        m_upCount = 0;
        m_curImg = result;
        return true;
    } else {
        cv::Mat curImg = m_curImg;//拷贝不影响m_curImg
        QRect rect = getScrollChangeRectArea(curImg, image);
        if (m_isManualScrollModel == false) { //自动滚动异常处理
            if (m_MeragerCount == 1) {
                if (rect.width() < 0 || rect.height() < 0) {
                    qCDebug(dsrApp) << "2 拼接到重复图片，拼接到低了";
                    emit merageError(ReachBottom);
                } else {
                    m_headHeight = -1;
                    qCDebug(dsrApp) << "2 无效区域，点击调整捕捉区域";
                    emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                }
            } else {
                qCDebug(dsrApp) << "2 拼接失败了";
                emit merageError(Failed);
            }
        } else { //手动滚动
            if (m_MeragerCount == 1) {
                if (rect.width() < 0 || rect.height() < 0) {
                    qCDebug(dsrApp) << "3 拼接失败了";
                    emit merageError(Failed);
                } else {
                    m_headHeight = -1;
                    qCDebug(dsrApp) << "2 无效区域，点击调整捕捉区域";
                    emit invalidAreaError(InvalidArea, rect); //无效区域，点击调整捕捉区域
                }
            } else {
                if (0 <= m_curTimeDiff && m_curTimeDiff < 200) {
                    qCDebug(dsrApp) << "=====2===滚动速度过快";
                    emit merageError(RoollingTooFast);
                } else {
                    if (isOneWay() == true) {
                        qCDebug(dsrApp) << "1-------m_upCount: " << m_upCount << " m_downCount: " << m_downCount;
                        qCDebug(dsrApp) << "4 拼接失败了";
                        emit merageError(Failed);
                    }
                }
            }
        }
        return false;
    }
}

//计算可以滚动的区域
QRect PixMergeThread::getScrollChangeRectArea(cv::Mat &img1, const cv::Mat &img2)
{
    // 检查输入图像有效性
    if (img1.empty() || img2.empty()) {
        qCWarning(dsrApp) << "Empty images in getScrollChangeRectArea";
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

    // 再次检查处理后的图像（允许1px精度误差，兼容分数缩放）
    if (img1.empty() || qAbs(img1.cols - img2.cols) > 1 || qAbs(img1.rows - img2.rows) > 1) {
        qCWarning(dsrApp) << "Image dimension mismatch in getScrollChangeRectArea"
                   << "img1:" << img1.cols << "x" << img1.rows 
                   << "img2:" << img2.cols << "x" << img2.rows;
        return QRect(-1, -1, -1, -1);
    }

    // 帧归一化到相同尺寸后再做像素比较，而非仅按 min 维度遍历
    int cmpRows = qMin(img1.rows, img2.rows);
    int cmpCols = qMin(img1.cols, img2.cols);
    if (img1.rows != cmpRows || img1.cols != cmpCols) {
        img1 = img1(cv::Rect(0, 0, cmpCols, cmpRows)).clone();
    }
    cv::Mat img2Norm = (img2.rows != cmpRows || img2.cols != cmpCols)
        ? img2(cv::Rect(0, 0, cmpCols, cmpRows)).clone() : img2;
    int minI = cmpRows;
    int minJ = cmpCols;
    int maxI = 0;
    int maxJ = 0;
    
    // 计算变化部分（两图已归一化到相同尺寸）
    for (int i = 0; i < cmpRows; ++i) {
        for (int j = 0; j < cmpCols; ++j) {
            if (img1.at<cv::Vec4b>(i, j) != img2Norm.at<cv::Vec4b>(i, j)) {
                if (i < minI) minI = i;
                if (j < minJ) minJ = j;
                if (i > maxI) maxI = i;
                if (j > maxJ) maxJ = j;
            }
        }
    }
    
    // 检查是否找到了有效的变化区域
    if (minI >= cmpRows || minJ >= cmpCols) {
        qCWarning(dsrApp) << "No changes detected in getScrollChangeRectArea";
        return QRect(-1, -1, -1, -1);
    }
    
    qCDebug(dsrApp) << "minJ: " << minJ << "minI:" << minI << "maxJ - minJ:" << maxJ - minJ << "maxI - minI" << maxI - minI;
    return QRect(minJ, minI + m_headHeight, maxJ - minJ, maxI - minI);
}

