#include "detect.h"

#include <QCoreApplication>

#include <opencv2/core.hpp>
#include <opencv2/geometry/2d.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/saliency.hpp>
#include <opencv2/ximgproc.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace {

struct Candidate {
    std::vector<cv::Point> contour;
    cv::Rect box;
    double score = std::numeric_limits<double>::infinity(); // lower is better
};

// Snapping tidies a rough circle onto the frame/photo the user aimed at; the
// target is normally within ~2x the lasso's area. Candidates that grow beyond
// this multiple of the lasso's bounding-box area (e.g. the whole window) are
// rejected, so the caller keeps the raw lasso crop.
constexpr double kMaxSnapAreaGrowth = 4.0;

// Same plausibility rule for the click path: a result must never cover
// essentially the whole screenshot.
constexpr double kMaxClickSnapAreaFraction = 0.6;

cv::Mat qImageToBgr(const QImage &image)
{
    const QImage src = image.convertToFormat(QImage::Format_RGBA8888);
    cv::Mat rgba(src.height(), src.width(), CV_8UC4, const_cast<uchar *>(src.bits()), src.bytesPerLine());
    cv::Mat bgr;
    cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
    return bgr.clone();
}

bool isAxisAlignedRect(const std::vector<cv::Point> &approx, double *angleScore = nullptr)
{
    if (approx.size() != 4)
        return false;
    double worst = 0;
    for (int i = 0; i < 4; ++i) {
        const cv::Point2f a = approx[i];
        const cv::Point2f b = approx[(i + 1) % 4];
        const cv::Point2f c = approx[(i + 2) % 4];
        cv::Point2f ab = b - a;
        cv::Point2f bc = c - b;
        const double nab = std::hypot(ab.x, ab.y);
        const double nbc = std::hypot(bc.x, bc.y);
        if (nab < 1 || nbc < 1)
            return false;
        ab *= 1.0f / static_cast<float>(nab);
        bc *= 1.0f / static_cast<float>(nbc);
        const double cosang = std::abs(ab.dot(bc)); // want ~0 for right angle
        worst = std::max(worst, cosang);
        // Prefer sides close to axis-aligned (screenshot image cards usually are).
        const double axis = std::min(std::abs(ab.x), std::abs(ab.y));
        if (axis > 0.25)
            worst = std::max(worst, axis);
    }
    if (angleScore)
        *angleScore = worst;
    return worst < 0.35;
}

double interiorTexture(const cv::Mat &gray, const cv::Rect &box)
{
    cv::Rect r = box & cv::Rect(0, 0, gray.cols, gray.rows);
    if (r.width < 8 || r.height < 8)
        return 0;
    // Shrink a bit to ignore borders.
    r.x += r.width / 20;
    r.y += r.height / 20;
    r.width = std::max(4, r.width - r.width / 10);
    r.height = std::max(4, r.height - r.height / 10);
    cv::Scalar mean, stddev;
    cv::meanStdDev(gray(r), mean, stddev);
    return stddev[0];
}

bool contourFromMask(const cv::Mat &fg, cv::Point click, Candidate *out)
{
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(fg.clone(), contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty())
        return false;

    int best = -1;
    double bestScore = std::numeric_limits<double>::infinity();
    const double imageArea = static_cast<double>(fg.cols) * fg.rows;
    for (int i = 0; i < static_cast<int>(contours.size()); ++i) {
        const double area = cv::contourArea(contours[i]);
        if (area < 500.0 || area > imageArea * 0.7)
            continue;
        const double contains = cv::pointPolygonTest(contours[i], cv::Point2f(click.x, click.y), true);
        if (contains < -10.0)
            continue;
        const cv::Rect box = cv::boundingRect(contours[i]);
        const double fill = area / std::max(1.0, static_cast<double>(box.area()));
        const double score = (area / imageArea) * 5.0 + (contains >= 0 ? 0 : -contains * 0.1) + (1.0 - fill);
        if (score < bestScore) {
            bestScore = score;
            best = i;
        }
    }
    if (best < 0)
        return false;

    // Expand any irregular blob to its axis-aligned rectangle — no odd shapes.
    out->box = cv::boundingRect(contours[best]);
    out->contour = {
        {out->box.x, out->box.y},
        {out->box.x + out->box.width, out->box.y},
        {out->box.x + out->box.width, out->box.y + out->box.height},
        {out->box.x, out->box.y + out->box.height},
    };
    out->score = bestScore;
    return true;
}

double rectIou(const cv::Rect &a, const cv::Rect &b)
{
    const cv::Rect inter = a & b;
    if (inter.width <= 0 || inter.height <= 0)
        return 0.0;
    const double u = static_cast<double>(a.area()) + b.area() - inter.area();
    return u > 0 ? inter.area() / u : 0.0;
}

std::vector<Candidate> collectImageFrames(const cv::Mat &bgr, const cv::Point *requireContain = nullptr)
{
    std::vector<Candidate> frames;
    cv::Mat gray, edges;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    cv::GaussianBlur(gray, gray, cv::Size(3, 3), 0);
    cv::Canny(gray, edges, 50, 150);
    cv::dilate(edges, edges, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(edges, contours, cv::RETR_LIST, cv::CHAIN_APPROX_SIMPLE);

    const double imageArea = static_cast<double>(bgr.cols) * bgr.rows;
    double textureRef = 12.0;
    if (requireContain) {
        const int r = 18;
        cv::Rect patch(requireContain->x - r, requireContain->y - r, r * 2, r * 2);
        patch &= cv::Rect(0, 0, gray.cols, gray.rows);
        cv::Scalar mean, stddev;
        cv::meanStdDev(gray(patch), mean, stddev);
        textureRef = stddev[0];
    }

    for (const auto &contour : contours) {
        if (contour.size() < 4)
            continue;
        std::vector<cv::Point> approx;
        cv::approxPolyDP(contour, approx, std::max(3.0, cv::arcLength(contour, true) * 0.02), true);

        double angleScore = 1.0;
        cv::Rect box;
        std::vector<cv::Point> shape;

        if (isAxisAlignedRect(approx, &angleScore)) {
            box = cv::boundingRect(approx);
            shape = {
                {box.x, box.y},
                {box.x + box.width, box.y},
                {box.x + box.width, box.y + box.height},
                {box.x, box.y + box.height},
            };
        } else {
            const cv::RotatedRect rr = cv::minAreaRect(contour);
            box = rr.boundingRect() & cv::Rect(0, 0, bgr.cols, bgr.rows);
            const double aspect = rr.size.width / std::max(1.f, rr.size.height);
            if (aspect < 0.2f || aspect > 5.f)
                continue;
            const double ang = std::fmod(std::abs(rr.angle), 90.0);
            const double axisPenalty = std::min(ang, 90.0 - ang) / 45.0;
            if (axisPenalty > 0.35)
                continue;
            angleScore = axisPenalty;
            shape = {
                {box.x, box.y},
                {box.x + box.width, box.y},
                {box.x + box.width, box.y + box.height},
                {box.x, box.y + box.height},
            };
        }

        if (box.width < 80 || box.height < 60)
            continue;
        const double area = static_cast<double>(box.area());
        if (area < imageArea * 0.02 || area > imageArea * 0.92)
            continue;
        if (requireContain && !box.contains(*requireContain))
            continue;

        const double texture = interiorTexture(gray, box);
        if (texture < std::max(8.0, textureRef * 0.35))
            continue;

        Candidate c;
        c.box = box;
        c.contour = shape;
        const double sizeTerm = area / imageArea;
        double insetBoost = 0.0;
        if (requireContain) {
            const cv::Point click = *requireContain;
            const double inset = std::min({click.x - box.x, click.y - box.y, box.x + box.width - click.x,
                                           box.y + box.height - click.y})
                                 / std::max(1.0, std::min(box.width, box.height) / 2.0);
            insetBoost = std::min(0.5, inset) * 0.4;
        }
        c.score = sizeTerm * 3.5 + angleScore * 0.8 + (1.0 - std::min(1.0, texture / 40.0)) * 0.6 - insetBoost
                  - 2.5;
        frames.push_back(c);
    }
    return frames;
}

Candidate detectImageFrame(const cv::Mat &bgr, cv::Point click)
{
    Candidate best;
    for (const Candidate &c : collectImageFrames(bgr, &click)) {
        if (c.score < best.score)
            best = c;
    }
    return best;
}

Candidate fromLassoGrabCut(const cv::Mat &bgr, const std::vector<cv::Point> &lasso)
{
    Candidate cand;
    if (lasso.size() < 3)
        return cand;

    cv::Rect roi = cv::boundingRect(lasso);
    roi.x = std::max(0, roi.x - 12);
    roi.y = std::max(0, roi.y - 12);
    roi.width = std::min(bgr.cols - roi.x, roi.width + 24);
    roi.height = std::min(bgr.rows - roi.y, roi.height + 24);
    if (roi.width < 40 || roi.height < 40)
        return cand;

    cv::Mat mask(bgr.size(), CV_8UC1, cv::Scalar(cv::GC_BGD));
    mask(roi).setTo(cv::GC_PR_BGD);
    std::vector<std::vector<cv::Point>> polys{lasso};
    cv::fillPoly(mask, polys, cv::Scalar(cv::GC_PR_FGD));
    // Hard FG near lasso centroid.
    cv::Moments m = cv::moments(lasso);
    if (m.m00 > 1) {
        const cv::Point center(static_cast<int>(m.m10 / m.m00), static_cast<int>(m.m01 / m.m00));
        cv::circle(mask, center, 8, cv::Scalar(cv::GC_FGD), -1);
    }

    cv::Mat bgModel, fgModel;
    try {
        cv::grabCut(bgr, mask, roi, bgModel, fgModel, 3, cv::GC_INIT_WITH_MASK);
    } catch (const cv::Exception &) {
        return cand;
    }

    cv::Mat fg = (mask == cv::GC_FGD) | (mask == cv::GC_PR_FGD);
    cv::Point seed = lasso.front();
    if (m.m00 > 1)
        seed = cv::Point(static_cast<int>(m.m10 / m.m00), static_cast<int>(m.m01 / m.m00));
    contourFromMask(fg, seed, &cand);
    if (std::isfinite(cand.score))
        cand.score += 1.5; // prefer clean frames over blob refine
    return cand;
}

// Grow an axis-aligned photo rect from the click until borders look like chrome/edges.
Candidate expandPhotoRect(const cv::Mat &bgr, cv::Point click)
{
    Candidate cand;
    cv::Mat gray, grad;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    cv::Mat gx, gy;
    cv::Sobel(gray, gx, CV_32F, 1, 0, 3);
    cv::Sobel(gray, gy, CV_32F, 0, 1, 3);
    cv::magnitude(gx, gy, grad);

    auto rowEdge = [&](int y, int x0, int x1) {
        x0 = std::clamp(x0, 0, grad.cols - 1);
        x1 = std::clamp(x1, 0, grad.cols - 1);
        if (x1 <= x0 || y < 1 || y >= grad.rows - 1)
            return 0.0;
        cv::Scalar m = cv::mean(grad(cv::Rect(x0, y, x1 - x0, 1)));
        return m[0];
    };
    auto colEdge = [&](int x, int y0, int y1) {
        y0 = std::clamp(y0, 0, grad.rows - 1);
        y1 = std::clamp(y1, 0, grad.rows - 1);
        if (y1 <= y0 || x < 1 || x >= grad.cols - 1)
            return 0.0;
        cv::Scalar m = cv::mean(grad(cv::Rect(x, y0, 1, y1 - y0)));
        return m[0];
    };

    // Local interior gradient baseline near click.
    cv::Rect seed(click.x - 24, click.y - 24, 48, 48);
    seed &= cv::Rect(0, 0, grad.cols, grad.rows);
    const double base = cv::mean(grad(seed))[0] + 1.0;
    const double stop = std::max(28.0, base * 2.4);

    int left = click.x, right = click.x, top = click.y, bottom = click.y;
    bool moved = true;
    int guard = 0;
    while (moved && guard++ < std::max(bgr.cols, bgr.rows)) {
        moved = false;
        if (left > 1 && colEdge(left - 1, top, bottom) < stop) {
            --left;
            moved = true;
        }
        if (right < bgr.cols - 2 && colEdge(right + 1, top, bottom) < stop) {
            ++right;
            moved = true;
        }
        if (top > 1 && rowEdge(top - 1, left, right) < stop) {
            --top;
            moved = true;
        }
        if (bottom < bgr.rows - 2 && rowEdge(bottom + 1, left, right) < stop) {
            ++bottom;
            moved = true;
        }
    }

    // Snap outward to the first strong edge for a clean frame.
    auto snapLeft = [&](int x) {
        for (int i = 0; i < 48 && x - i > 1; ++i) {
            if (colEdge(x - i, top, bottom) >= stop)
                return x - i;
        }
        return x;
    };
    auto snapRight = [&](int x) {
        for (int i = 0; i < 48 && x + i < bgr.cols - 2; ++i) {
            if (colEdge(x + i, top, bottom) >= stop)
                return x + i;
        }
        return x;
    };
    auto snapTop = [&](int y) {
        for (int i = 0; i < 48 && y - i > 1; ++i) {
            if (rowEdge(y - i, left, right) >= stop)
                return y - i;
        }
        return y;
    };
    auto snapBottom = [&](int y) {
        for (int i = 0; i < 48 && y + i < bgr.rows - 2; ++i) {
            if (rowEdge(y + i, left, right) >= stop)
                return y + i;
        }
        return y;
    };
    left = snapLeft(left);
    right = snapRight(right);
    top = snapTop(top);
    bottom = snapBottom(bottom);

    cv::Rect box(left, top, std::max(1, right - left), std::max(1, bottom - top));
    box &= cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (box.width < 100 || box.height < 80)
        return cand;
    if (!box.contains(click))
        return cand;

    const double texture = interiorTexture(gray, box);
    if (texture < 10.0)
        return cand;

    const double imageArea = static_cast<double>(bgr.cols) * bgr.rows;
    if (box.area() > imageArea * 0.9 || box.area() < imageArea * 0.03)
        return cand;

    cand.box = box;
    cand.contour = {
        {box.x, box.y},
        {box.x + box.width, box.y},
        {box.x + box.width, box.y + box.height},
        {box.x, box.y + box.height},
    };
    // Prefer expand-rect when it looks like a photo card.
    cand.score = (box.area() / imageArea) * 3.0 - std::min(1.0, texture / 45.0) - 2.0;
    return cand;
}

Candidate fromSaliencyGrabCut(const cv::Mat &bgr, cv::Point click)
{
    Candidate cand;
    cv::Mat saliencyMap;
    auto saliency = cv::saliency::StaticSaliencyFineGrained::create();
    if (!saliency || !saliency->computeSaliency(bgr, saliencyMap) || saliencyMap.empty())
        return cand;
    cv::Mat sal;
    saliencyMap.convertTo(sal, CV_32F);
    double minV = 0, maxV = 0;
    cv::minMaxLoc(sal, &minV, &maxV);
    if (maxV > minV)
        sal = (sal - static_cast<float>(minV)) / static_cast<float>(maxV - minV);

    const int seed = std::clamp(std::min(bgr.cols, bgr.rows) / 5, 140, 400);
    cv::Rect roi(click.x - seed / 2, click.y - seed / 2, seed, seed);
    roi &= cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (roi.width < 40 || roi.height < 40)
        return cand;

    cv::Mat mask(bgr.size(), CV_8UC1, cv::Scalar(cv::GC_BGD));
    for (int y = roi.y; y < roi.y + roi.height; ++y) {
        uchar *m = mask.ptr<uchar>(y);
        for (int x = roi.x; x < roi.x + roi.width; ++x)
            m[x] = sal.at<float>(y, x) > 0.35f ? cv::GC_PR_FGD : cv::GC_PR_BGD;
    }
    cv::circle(mask, click, std::max(5, seed / 30), cv::Scalar(cv::GC_FGD), -1);

    cv::Mat bgModel, fgModel;
    try {
        cv::grabCut(bgr, mask, roi, bgModel, fgModel, 3, cv::GC_INIT_WITH_MASK);
    } catch (const cv::Exception &) {
        return cand;
    }

    cv::Mat fg = (mask == cv::GC_FGD) | (mask == cv::GC_PR_FGD);
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(fg, labels, stats, centroids, 8, CV_32S);
    if (n <= 1)
        return cand;
    const int id = labels.at<int>(click.y, click.x);
    if (id <= 0)
        return cand;
    cv::Mat component = labels == id;
    contourFromMask(component, click, &cand);
    // Blob results are fallbacks only — demote vs rectangular photo frames.
    if (std::isfinite(cand.score))
        cand.score += 3.0;
    return cand;
}

ObjectDetectResult toResult(const Candidate &cand, int fullW, int fullH, double scale)
{
    ObjectDetectResult result;
    if (!std::isfinite(cand.score) || cand.contour.size() < 3) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "No image found under the click — try circling instead.");
        return result;
    }

    // Scale the bounding box (already rectangular from detection) back to full resolution.
    cv::Rect box(qRound(cand.box.x / scale), qRound(cand.box.y / scale),
                 qRound(cand.box.width / scale), qRound(cand.box.height / scale));
    box.x = std::max(0, box.x - 2);
    box.y = std::max(0, box.y - 2);
    box.width = std::min(fullW - box.x, box.width + 4);
    box.height = std::min(fullH - box.y, box.height + 4);

    if (box.width < 12 || box.height < 12 || box.area() > fullW * fullH * 0.95) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "Detection grabbed too much — try circling the region.");
        return result;
    }

    result.bounds = QRect(box.x, box.y, box.width, box.height);
    result.contour = {
        QPointF(box.x, box.y),
        QPointF(box.x + box.width, box.y),
        QPointF(box.x + box.width, box.y + box.height),
        QPointF(box.x, box.y + box.height),
    };
    return result;
}

} // namespace

ObjectDetectResult detectObjectAt(const QImage &image, QPoint click)
{
    ObjectDetectResult result;
    if (image.isNull() || image.width() < 32 || image.height() < 32) {
        result.error = QCoreApplication::translate("ObjectDetect", "Screenshot was too small for object detection.");
        return result;
    }
    click.setX(std::clamp(click.x(), 0, image.width() - 1));
    click.setY(std::clamp(click.y(), 0, image.height() - 1));

    cv::Mat full = qImageToBgr(image);
    const int maxEdge = 1400;
    double scale = 1.0;
    cv::Mat bgr = full;
    if (std::max(full.cols, full.rows) > maxEdge) {
        scale = static_cast<double>(maxEdge) / std::max(full.cols, full.rows);
        cv::resize(full, bgr, cv::Size(), scale, scale, cv::INTER_AREA);
    }
    const cv::Point clickSmall(std::clamp(qRound(click.x() * scale), 0, bgr.cols - 1),
                               std::clamp(qRound(click.y() * scale), 0, bgr.rows - 1));

    Candidate best;
    const double imageArea = static_cast<double>(bgr.cols) * bgr.rows;
    const Candidate frame = detectImageFrame(bgr, clickSmall);
    const Candidate expanded = expandPhotoRect(bgr, clickSmall);
    const Candidate blob = fromSaliencyGrabCut(bgr, clickSmall);

    for (const Candidate &c : {frame, expanded, blob}) {
        if (!std::isfinite(c.score) || c.contour.size() < 3)
            continue;
        // Never grab essentially the whole screen — that is not an object.
        if (static_cast<double>(c.box.area()) > kMaxClickSnapAreaFraction * imageArea)
            continue;
        if (c.score < best.score)
            best = c;
    }

    return toResult(best, full.cols, full.rows, scale);
}

ObjectDetectResult detectFromLasso(const QImage &image, const QVector<QPointF> &lassoImagePoints)
{
    ObjectDetectResult result;
    if (image.isNull() || lassoImagePoints.size() < 3) {
        result.error = QCoreApplication::translate("ObjectDetect", "Lasso was too small to refine.");
        return result;
    }

    cv::Mat full = qImageToBgr(image);
    const int maxEdge = 1400;
    double scale = 1.0;
    cv::Mat bgr = full;
    if (std::max(full.cols, full.rows) > maxEdge) {
        scale = static_cast<double>(maxEdge) / std::max(full.cols, full.rows);
        cv::resize(full, bgr, cv::Size(), scale, scale, cv::INTER_AREA);
    }

    std::vector<cv::Point> lasso;
    lasso.reserve(lassoImagePoints.size());
    for (const QPointF &p : lassoImagePoints) {
        lasso.emplace_back(std::clamp(qRound(p.x() * scale), 0, bgr.cols - 1),
                           std::clamp(qRound(p.y() * scale), 0, bgr.rows - 1));
    }

    cv::Rect lassoRect = cv::boundingRect(lasso);
    const double lassoArea = std::max(1.0, static_cast<double>(lassoRect.area()));
    cv::Rect lassoBox = lassoRect;
    // Inflate a bit so a loose circle still overlaps the intended frame.
    lassoBox.x = std::max(0, lassoBox.x - lassoBox.width / 12);
    lassoBox.y = std::max(0, lassoBox.y - lassoBox.height / 12);
    lassoBox.width = std::min(bgr.cols - lassoBox.x, lassoBox.width + lassoBox.width / 6);
    lassoBox.height = std::min(bgr.rows - lassoBox.y, lassoBox.height + lassoBox.height / 6);

    cv::Moments m = cv::moments(lasso);
    cv::Point centroid = lasso.front();
    if (m.m00 > 1)
        centroid = cv::Point(static_cast<int>(m.m10 / m.m00), static_cast<int>(m.m01 / m.m00));
    centroid.x = std::clamp(centroid.x, 0, bgr.cols - 1);
    centroid.y = std::clamp(centroid.y, 0, bgr.rows - 1);

    struct Scored {
        Candidate cand;
        double overlap = 0;
    };
    Scored best;
    best.cand.score = std::numeric_limits<double>::infinity();

    auto consider = [&](Candidate c, double overlapBias = 0.0) {
        if (!std::isfinite(c.score) || c.contour.size() < 3 || c.box.area() < 100)
            return;
        // A snap must stay near the drawn lasso — reject anything wildly
        // larger (e.g. the whole window) so the raw lasso crop survives.
        if (static_cast<double>(c.box.area()) > kMaxSnapAreaGrowth * lassoArea)
            return;
        const cv::Rect inter = c.box & lassoBox;
        if (inter.width <= 0 || inter.height <= 0)
            return;
        const double iou = rectIou(c.box, lassoBox);
        const double coverLasso = inter.area() / std::max(1.0, static_cast<double>(lassoBox.area()));
        const double coverFrame = inter.area() / std::max(1.0, static_cast<double>(c.box.area()));
        // Rough circle that mostly surrounds / sits on a frame.
        if (iou < 0.12 && coverLasso < 0.35 && coverFrame < 0.4)
            return;
        const double overlap = std::max({iou, coverLasso * 0.85, coverFrame * 0.85}) + overlapBias;
        // Convert to "lower is better" while rewarding overlap.
        const double rank = c.score - overlap * 4.0;
        if (rank < best.cand.score - best.overlap * 4.0) {
            best.cand = c;
            best.cand.score = rank;
            best.overlap = overlap;
        }
    };

    for (const Candidate &frame : collectImageFrames(bgr, nullptr)) {
        // For lasso, don't require centroid containment — a sloppy circle may sit off-center.
        consider(frame, 0.35);
    }
    consider(expandPhotoRect(bgr, centroid), 0.25);
    consider(fromLassoGrabCut(bgr, lasso), 0.1);
    consider(detectImageFrame(bgr, centroid), 0.2);

    if (!std::isfinite(best.cand.score) || best.overlap < 0.16) {
        result.error = QCoreApplication::translate("ObjectDetect", "Could not refine the circle.");
        return result;
    }

    return toResult(best.cand, full.cols, full.rows, scale);
}
