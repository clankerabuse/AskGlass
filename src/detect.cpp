#include "detect.h"

#include <QCoreApplication>

#include <opencv2/core.hpp>
#include <opencv2/geometry/2d.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

cv::Mat qImageToBgr(const QImage &image)
{
    const QImage src = image.convertToFormat(QImage::Format_RGBA8888);
    cv::Mat rgba(src.height(), src.width(), CV_8UC4, const_cast<uchar *>(src.bits()), src.bytesPerLine());
    cv::Mat bgr;
    cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
    return bgr.clone(); // detach from QImage buffer
}

QRect clampRect(const QRect &rect, const QSize &size)
{
    return rect.intersected(QRect(QPoint(0, 0), size));
}

} // namespace

ObjectDetectResult detectObjectAt(const QImage &image, QPoint click)
{
    ObjectDetectResult result;
    if (image.isNull() || image.width() < 32 || image.height() < 32) {
        result.error = QCoreApplication::translate("ObjectDetect", "Screenshot was too small for object detection.");
        return result;
    }
    if (!QRect(QPoint(0, 0), image.size()).contains(click))
        click = QPoint(std::clamp(click.x(), 0, image.width() - 1), std::clamp(click.y(), 0, image.height() - 1));

    cv::Mat bgr = qImageToBgr(image);
    const int w = bgr.cols;
    const int h = bgr.rows;

    // Seed rectangle around the click — large enough for UI cards / photos, small enough to stay local.
    const int seed = std::clamp(std::min(w, h) / 5, 120, 420);
    cv::Rect rect(click.x() - seed / 2, click.y() - seed / 2, seed, seed);
    rect &= cv::Rect(0, 0, w, h);
    if (rect.width < 40 || rect.height < 40) {
        result.error = QCoreApplication::translate("ObjectDetect", "Could not build a detection region around the click.");
        return result;
    }

    cv::Mat mask = cv::Mat::zeros(bgr.size(), CV_8UC1);
    cv::Mat bgModel;
    cv::Mat fgModel;
    try {
        cv::grabCut(bgr, mask, rect, bgModel, fgModel, 3, cv::GC_INIT_WITH_RECT);
    } catch (const cv::Exception &ex) {
        result.error = QString::fromUtf8(ex.what());
        return result;
    }

    // Keep probable + definite foreground.
    cv::Mat fg = (mask == cv::GC_FGD) | (mask == cv::GC_PR_FGD);
    // Drop tiny speckles.
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5));
    cv::morphologyEx(fg, fg, cv::MORPH_OPEN, kernel);
    cv::morphologyEx(fg, fg, cv::MORPH_CLOSE, kernel);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(fg, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty()) {
        result.error = QCoreApplication::translate("ObjectDetect", "No object found under the click — try circling instead.");
        return result;
    }

    // Prefer the contour that contains the click; else nearest centroid.
    int best = -1;
    double bestScore = 1e100;
    for (int i = 0; i < static_cast<int>(contours.size()); ++i) {
        const double area = cv::contourArea(contours[i]);
        if (area < 400.0)
            continue;
        const double contains = cv::pointPolygonTest(contours[i], cv::Point2f(click.x(), click.y()), false);
        cv::Moments m = cv::moments(contours[i]);
        const double cx = m.m00 > 1e-3 ? m.m10 / m.m00 : contours[i].front().x;
        const double cy = m.m00 > 1e-3 ? m.m01 / m.m00 : contours[i].front().y;
        const double dist = std::hypot(cx - click.x(), cy - click.y());
        // Contours containing the click win; otherwise nearest large blob.
        const double score = (contains >= 0.0) ? (1.0 / (area + 1.0)) : (1000.0 + dist);
        if (score < bestScore) {
            bestScore = score;
            best = i;
        }
    }

    if (best < 0) {
        result.error = QCoreApplication::translate("ObjectDetect", "No solid object found under the click — try circling instead.");
        return result;
    }

    std::vector<cv::Point> approx;
    const double peri = cv::arcLength(contours[best], true);
    cv::approxPolyDP(contours[best], approx, std::max(2.0, peri * 0.01), true);

    cv::Rect box = cv::boundingRect(approx.empty() ? contours[best] : approx);
    // Pad a little so edges aren't clipped.
    box.x = std::max(0, box.x - 4);
    box.y = std::max(0, box.y - 4);
    box.width = std::min(w - box.x, box.width + 8);
    box.height = std::min(h - box.y, box.height + 8);

    // Reject near-fullscreen grabs (usually failed separation).
    if (box.area() > (w * h * 0.85)) {
        result.error = QCoreApplication::translate("ObjectDetect", "Detection grabbed too much — try circling the region.");
        return result;
    }

    result.bounds = QRect(box.x, box.y, box.width, box.height);
    const auto &poly = approx.empty() ? contours[best] : approx;
    result.contour.reserve(static_cast<int>(poly.size()));
    for (const cv::Point &p : poly)
        result.contour.append(QPointF(p.x, p.y));

    Q_UNUSED(clampRect);
    return result;
}
