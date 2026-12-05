#include "detect.h"
#include "lasso.h"

#include <QCoreApplication>

#include <opencv2/core.hpp>
#include <opencv2/geometry/2d.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace {

struct Candidate {
    std::vector<cv::Point> contour;
    cv::Rect box;
    double score = std::numeric_limits<double>::infinity();
    DetectKind kind = DetectKind::None;
    double confidence = 0.0;
};

struct ImageContext {
    cv::Mat bgr;
    cv::Mat gray;
    cv::Mat lab;
    cv::Mat grad;   // combined edge strength (CV_32F)
    cv::Mat edges;  // binary strong edges
    double scale = 1.0;
    int fullW = 0;
    int fullH = 0;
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

double rectIou(const cv::Rect &a, const cv::Rect &b)
{
    const cv::Rect inter = a & b;
    if (inter.width <= 0 || inter.height <= 0)
        return 0.0;
    const double u = static_cast<double>(a.area()) + b.area() - inter.area();
    return u > 0 ? inter.area() / u : 0.0;
}

ImageContext prepareContext(const QImage &image, int maxEdge)
{
    ImageContext ctx;
    ctx.fullW = image.width();
    ctx.fullH = image.height();
    if (image.isNull() || ctx.fullW < 32 || ctx.fullH < 32)
        return ctx;

    cv::Mat full = qImageToBgr(image);
    ctx.scale = 1.0;
    if (std::max(full.cols, full.rows) > maxEdge) {
        ctx.scale = static_cast<double>(maxEdge) / std::max(full.cols, full.rows);
        cv::resize(full, ctx.bgr, cv::Size(), ctx.scale, ctx.scale, cv::INTER_AREA);
    } else {
        ctx.bgr = full;
    }

    cv::cvtColor(ctx.bgr, ctx.gray, cv::COLOR_BGR2GRAY);
    cv::cvtColor(ctx.bgr, ctx.lab, cv::COLOR_BGR2Lab);

    // Combined edge strength: luminance Sobel + Lab color gradient.
    cv::Mat gx, gy;
    cv::Sobel(ctx.gray, gx, CV_32F, 1, 0, 3);
    cv::Sobel(ctx.gray, gy, CV_32F, 0, 1, 3);
    cv::magnitude(gx, gy, ctx.grad);

    std::vector<cv::Mat> channels;
    cv::split(ctx.lab, channels);
    for (const cv::Mat &ch : channels) {
        cv::Mat cx, cy, mag;
        cv::Sobel(ch, cx, CV_32F, 1, 0, 3);
        cv::Sobel(ch, cy, CV_32F, 0, 1, 3);
        cv::magnitude(cx, cy, mag);
        ctx.grad = max(ctx.grad, mag);
    }

    // Binary strong edges: adaptive Canny thresholds from median gradient.
    double med = 0;
    cv::Mat sorted;
    ctx.grad.reshape(1, 1).copyTo(sorted);
    cv::sort(sorted, sorted, cv::SORT_EVERY_ROW + cv::SORT_ASCENDING);
    med = sorted.at<float>(0, sorted.cols / 2);
    const double cannyLow = std::max(15.0, med * 0.55);
    const double cannyHigh = std::max(40.0, med * 1.4);
    cv::Canny(ctx.gray, ctx.edges, cannyLow, cannyHigh);
    cv::dilate(ctx.edges, ctx.edges, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));

    return ctx;
}

cv::Rect scaleRectBack(const cv::Rect &r, double scale, int fullW, int fullH)
{
    cv::Rect out;
    out.x = qRound(r.x / scale);
    out.y = qRound(r.y / scale);
    out.width = qRound((r.x + r.width) / scale) - out.x;
    out.height = qRound((r.y + r.height) / scale) - out.y;
    out &= cv::Rect(0, 0, fullW, fullH);
    return out;
}

QRect cvRectToQRect(const cv::Rect &r)
{
    if (r.width <= 0 || r.height <= 0)
        return {};
    return QRect(r.x, r.y, r.width, r.height);
}

// --- Border support & contrast ---------------------------------------------

struct BorderSupport {
    double top = 0;
    double bottom = 0;
    double left = 0;
    double right = 0;

    int strongSides(double threshold = 0.55) const
    {
        int n = 0;
        if (top >= threshold)
            ++n;
        if (bottom >= threshold)
            ++n;
        if (left >= threshold)
            ++n;
        if (right >= threshold)
            ++n;
        return n;
    }

    double minSide() const { return std::min({top, bottom, left, right}); }
    double mean() const { return (top + bottom + left + right) / 4.0; }

    bool ok() const
    {
        // Require strong support on at least 3.5 / 4 sides.
        if (strongSides(0.55) >= 4)
            return true;
        if (strongSides(0.70) >= 3)
            return true;
        return false;
    }
};

BorderSupport borderSupportFor(const ImageContext &ctx, const cv::Rect &box)
{
    BorderSupport bs;
    const cv::Rect r = box & cv::Rect(0, 0, ctx.gray.cols, ctx.gray.rows);
    if (r.width < 4 || r.height < 4)
        return bs;

    const int band = 2; // search within +/-band pixels of the nominal side for thin/antialiased edges
    const auto sideHit = [&](int x, int y) {
        for (int dy = -band; dy <= band; ++dy) {
            for (int dx = -band; dx <= band; ++dx) {
                const int px = x + dx;
                const int py = y + dy;
                if (px >= 0 && py >= 0 && px < ctx.edges.cols && py < ctx.edges.rows && ctx.edges.at<uchar>(py, px) > 0)
                    return true;
            }
        }
        return false;
    };

    int topHits = 0, bottomHits = 0, leftHits = 0, rightHits = 0;
    for (int x = r.x; x < r.x + r.width; ++x) {
        if (sideHit(x, r.y))
            ++topHits;
        if (sideHit(x, r.y + r.height - 1))
            ++bottomHits;
    }
    for (int y = r.y; y < r.y + r.height; ++y) {
        if (sideHit(r.x, y))
            ++leftHits;
        if (sideHit(r.x + r.width - 1, y))
            ++rightHits;
    }

    bs.top = r.width > 0 ? static_cast<double>(topHits) / r.width : 0.0;
    bs.bottom = r.width > 0 ? static_cast<double>(bottomHits) / r.width : 0.0;
    bs.left = r.height > 0 ? static_cast<double>(leftHits) / r.height : 0.0;
    bs.right = r.height > 0 ? static_cast<double>(rightHits) / r.height : 0.0;

    return bs;
}

double interiorExteriorContrast(const ImageContext &ctx, const cv::Rect &box)
{
    const int inset = 10;
    const int outset = 14;
    const cv::Rect inner = (cv::Rect(box.x + inset, box.y + inset, box.width - 2 * inset, box.height - 2 * inset)
                            & cv::Rect(0, 0, ctx.lab.cols, ctx.lab.rows));
    const cv::Rect outerRaw = (cv::Rect(box.x - outset, box.y - outset, box.width + 2 * outset, box.height + 2 * outset)
                               & cv::Rect(0, 0, ctx.lab.cols, ctx.lab.rows));
    if (inner.width < 4 || inner.height < 4 || outerRaw.width <= inner.width || outerRaw.height <= inner.height)
        return 0.0;

    cv::Scalar meanIn, stdIn, meanOut, stdOut;
    cv::meanStdDev(ctx.lab(inner), meanIn, stdIn);

    cv::Mat ringMask(outerRaw.height, outerRaw.width, CV_8UC1, cv::Scalar(255));
    const cv::Rect innerInOuter(inner.x - outerRaw.x, inner.y - outerRaw.y, inner.width, inner.height);
    cv::rectangle(ringMask, innerInOuter, cv::Scalar(0), -1);

    cv::meanStdDev(ctx.lab(outerRaw), meanOut, stdOut, ringMask);

    const double dL = std::abs(meanIn[0] - meanOut[0]);
    const double da = std::abs(meanIn[1] - meanOut[1]);
    const double db = std::abs(meanIn[2] - meanOut[2]);
    return std::sqrt(dL * dL + da * da + db * db);
}

double interiorTexture(const cv::Mat &gray, const cv::Rect &box)
{
    cv::Rect r = box & cv::Rect(0, 0, gray.cols, gray.rows);
    if (r.width < 8 || r.height < 8)
        return 0;
    r.x += r.width / 20;
    r.y += r.height / 20;
    r.width = std::max(4, r.width - r.width / 10);
    r.height = std::max(4, r.height - r.height / 10);
    cv::Scalar mean, stddev;
    cv::meanStdDev(gray(r), mean, stddev);
    return stddev[0];
}

// --- Contour helpers --------------------------------------------------------

bool isRoughlyAxisAligned(const std::vector<cv::Point> &poly, double *worstOut = nullptr)
{
    if (poly.size() != 4)
        return false;
    double worst = 0;
    for (int i = 0; i < 4; ++i) {
        cv::Point2f a = poly[i];
        cv::Point2f b = poly[(i + 1) % 4];
        cv::Point2f c = poly[(i + 2) % 4];
        cv::Point2f ab = b - a;
        cv::Point2f bc = c - b;
        const double nab = std::hypot(ab.x, ab.y);
        const double nbc = std::hypot(bc.x, bc.y);
        if (nab < 1 || nbc < 1)
            return false;
        ab *= 1.0f / static_cast<float>(nab);
        bc *= 1.0f / static_cast<float>(nbc);
        worst = std::max<double>(worst, std::abs(ab.dot(bc)));
        const double axis = std::min(std::abs(ab.x), std::abs(ab.y));
        if (axis > 0.30)
            worst = std::max(worst, axis);
    }
    if (worstOut)
        *worstOut = worst;
    return worst < 0.40;
}

std::vector<cv::Point> rectContour(const cv::Rect &r)
{
    return {
        {r.x, r.y},
        {r.x + r.width, r.y},
        {r.x + r.width, r.y + r.height},
        {r.x, r.y + r.height},
    };
}

// --- Edge-projection snapping -----------------------------------------------

cv::Rect snapRectByEdges(const ImageContext &ctx, const cv::Point &click)
{
    const int band = 80;
    const double frac = 0.35;
    int left = click.x, right = click.x, top = click.y, bottom = click.y;

    for (int x = click.x; x >= 0; --x) {
        const int y0 = std::max(0, click.y - band / 2);
        const int y1 = std::min(ctx.edges.rows, click.y + band / 2);
        if (y1 <= y0)
            continue;
        const int hits = cv::countNonZero(ctx.edges(cv::Rect(x, y0, 1, y1 - y0)));
        if (hits >= (y1 - y0) * frac) {
            left = x;
            break;
        }
    }
    for (int x = click.x; x < ctx.edges.cols; ++x) {
        const int y0 = std::max(0, click.y - band / 2);
        const int y1 = std::min(ctx.edges.rows, click.y + band / 2);
        if (y1 <= y0)
            continue;
        const int hits = cv::countNonZero(ctx.edges(cv::Rect(x, y0, 1, y1 - y0)));
        if (hits >= (y1 - y0) * frac) {
            right = x;
            break;
        }
    }
    for (int y = click.y; y >= 0; --y) {
        const int x0 = std::max(0, click.x - band / 2);
        const int x1 = std::min(ctx.edges.cols, click.x + band / 2);
        if (x1 <= x0)
            continue;
        const int hits = cv::countNonZero(ctx.edges(cv::Rect(x0, y, x1 - x0, 1)));
        if (hits >= (x1 - x0) * frac) {
            top = y;
            break;
        }
    }
    for (int y = click.y; y < ctx.edges.rows; ++y) {
        const int x0 = std::max(0, click.x - band / 2);
        const int x1 = std::min(ctx.edges.cols, click.x + band / 2);
        if (x1 <= x0)
            continue;
        const int hits = cv::countNonZero(ctx.edges(cv::Rect(x0, y, x1 - x0, 1)));
        if (hits >= (x1 - x0) * frac) {
            bottom = y;
            break;
        }
    }

    return cv::Rect(left, top, std::max(1, right - left), std::max(1, bottom - top));
}

// --- Candidate generators ---------------------------------------------------

std::vector<Candidate> findBorderVerifiedFrames(const ImageContext &ctx, const cv::Point *requireContain)
{
    std::vector<Candidate> out;
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(ctx.edges, contours, cv::RETR_TREE, cv::CHAIN_APPROX_SIMPLE);

    const double imageArea = static_cast<double>(ctx.gray.cols) * ctx.gray.rows;
    const double minArea = imageArea * 0.005;
    const double maxArea = imageArea * 0.55;

    // Snap to the actual straight borders around the click, not a fixed grid.
    std::vector<cv::Rect> extraBoxes;
    if (requireContain) {
        const cv::Rect snapped = snapRectByEdges(ctx, *requireContain);
        if (snapped.area() >= minArea && snapped.area() <= maxArea)
            extraBoxes.push_back(snapped);
    }

    std::vector<cv::Rect> boxes;
    for (const auto &contour : contours) {
        if (contour.size() < 4)
            continue;
        std::vector<cv::Point> approx;
        cv::approxPolyDP(contour, approx, std::max(3.0, cv::arcLength(contour, true) * 0.025), true);

        cv::Rect box;
        std::vector<cv::Point> shape;
        if (isRoughlyAxisAligned(approx)) {
            box = cv::boundingRect(approx);
            shape = rectContour(box);
        } else {
            const cv::RotatedRect rr = cv::minAreaRect(contour);
            const double aspect = rr.size.width / std::max(1.f, rr.size.height);
            if (aspect < 0.15f || aspect > 6.5f)
                continue;
            const double ang = std::fmod(std::abs(rr.angle), 90.0);
            const double axisPenalty = std::min(ang, 90.0 - ang) / 45.0;
            if (axisPenalty > 0.40)
                continue;
            box = rr.boundingRect() & cv::Rect(0, 0, ctx.gray.cols, ctx.gray.rows);
            shape = rectContour(box);
        }
        if (box.width < 40 || box.height < 30)
            continue;
        if (box.area() < minArea || box.area() > maxArea)
            continue;
        if (requireContain && !box.contains(*requireContain))
            continue;
        boxes.push_back(box);
    }

    for (const cv::Rect &box : extraBoxes)
        boxes.push_back(box);

    // Deduplicate similar boxes.
    std::sort(boxes.begin(), boxes.end(), [](const cv::Rect &a, const cv::Rect &b) { return a.area() < b.area(); });
    std::vector<cv::Rect> unique;
    for (const cv::Rect &box : boxes) {
        bool dup = false;
        for (const cv::Rect &u : unique) {
            if (rectIou(box, u) > 0.75) {
                dup = true;
                break;
            }
        }
        if (!dup)
            unique.push_back(box);
    }

    for (const cv::Rect &box : unique) {
        const BorderSupport bs = borderSupportFor(ctx, box);
        if (!bs.ok())
            continue;
        const double contrast = interiorExteriorContrast(ctx, box);
        const double texture = interiorTexture(ctx.gray, box);
        if (contrast < 5.0)
            continue;
        if (texture < 4.0)
            continue;

        Candidate c;
        c.box = box;
        c.contour = rectContour(box);
        c.kind = DetectKind::CardOrImage;
        const double areaFrac = box.area() / imageArea;
        // Prefer tight, well-bordered frames. Lower is better.
        // A border-verified card/photo frame with clear interior-exterior contrast should
        // beat a tiny local GrabCut blob inside the card.
        c.score = areaFrac * 5.0 + (1.0 - bs.mean()) * 2.0 + std::max(0.0, (20.0 - contrast) / 20.0) * 1.0
                  - std::min(1.0, texture / 40.0) * 0.8 - 0.65;
        if (requireContain) {
            const cv::Point click = *requireContain;
            const double inset = std::min({click.x - box.x, click.y - box.y, box.x + box.width - click.x,
                                           box.y + box.height - click.y})
                                 / std::max(1.0, std::min(box.width, box.height) / 2.0);
            c.score -= std::min(1.0, inset) * 0.6;
        }
        c.confidence = 1.0 / (1.0 + c.score);
        out.push_back(c);
    }
    return out;
}

Candidate maskToCandidate(const cv::Mat &mask, const cv::Point &click, double imageArea, DetectKind kind)
{
    Candidate c;
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty())
        return c;

    int best = -1;
    double bestScore = std::numeric_limits<double>::infinity();
    for (int i = 0; i < static_cast<int>(contours.size()); ++i) {
        const double area = cv::contourArea(contours[i]);
        if (area < 120.0 || area > imageArea * 0.5)
            continue;
        const double dist = cv::pointPolygonTest(contours[i], cv::Point2f(click.x, click.y), true);
        if (dist < -16.0)
            continue;
        const cv::Rect box = cv::boundingRect(contours[i]);
        const double fill = area / std::max(1.0, static_cast<double>(box.area()));
        // Discourage tiny fragments: make score positive unless the region is a
        // substantial, solid foreground object.
        double s = area / imageArea * 10.0 - fill * 0.2 + 0.3;
        if (dist < 0)
            s += -dist * 0.05;
        if (s < bestScore) {
            bestScore = s;
            best = i;
        }
    }
    if (best < 0)
        return c;

    const cv::Rect box = cv::boundingRect(contours[best]);
    c.box = box;
    c.contour = rectContour(box);
    c.kind = kind;
    c.score = bestScore;
    c.confidence = 1.0 / (1.0 + c.score);
    return c;
}

double maskBoundaryLeak(const cv::Mat &mask, const cv::Rect &roi)
{
    const cv::Rect r = roi & cv::Rect(0, 0, mask.cols, mask.rows);
    if (r.width < 4 || r.height < 4)
        return 1.0;
    int total = 0, fgOnEdge = 0;
    for (int x = r.x; x < r.x + r.width; ++x) {
        ++total;
        if (mask.at<uchar>(r.y, x))
            ++fgOnEdge;
        ++total;
        if (mask.at<uchar>(r.y + r.height - 1, x))
            ++fgOnEdge;
    }
    for (int y = r.y + 1; y < r.y + r.height - 1; ++y) {
        ++total;
        if (mask.at<uchar>(y, r.x))
            ++fgOnEdge;
        ++total;
        if (mask.at<uchar>(y, r.x + r.width - 1))
            ++fgOnEdge;
    }
    return total > 0 ? static_cast<double>(fgOnEdge) / total : 1.0;
}

static cv::Mat buildRingMask(const cv::Size &size, int thickness)
{
    cv::Mat ring(size, CV_8UC1, cv::Scalar(0));
    cv::rectangle(ring, cv::Rect(0, 0, size.width, size.height), cv::Scalar(255), thickness);
    return ring;
}

static cv::Scalar meanLab(const cv::Mat &labRoi, const cv::Mat &mask)
{
    cv::Scalar mean, stddev;
    cv::meanStdDev(labRoi, mean, stddev, mask);
    return mean;
}

Candidate localGrabCutCandidate(const ImageContext &ctx, const cv::Point click, int radius)
{
    Candidate c;
    const double imageArea = static_cast<double>(ctx.lab.cols) * ctx.lab.rows;
    cv::Rect roi(click.x - radius, click.y - radius, radius * 2, radius * 2);
    roi &= cv::Rect(0, 0, ctx.lab.cols, ctx.lab.rows);
    if (roi.width < 40 || roi.height < 40)
        return c;

    const cv::Mat labRoi = ctx.lab(roi);
    const cv::Mat bgrRoi = ctx.bgr(roi);

    const int border = 6;
    cv::Mat ringMask = buildRingMask(roi.size(), border);
    const cv::Scalar bgMean = meanLab(labRoi, ringMask);
    cv::Scalar bgMeanDummy, bgStd;
    cv::meanStdDev(labRoi, bgMeanDummy, bgStd, ringMask);

    // Background must be fairly coherent for GrabCut to make sense.
    if (bgStd[0] + bgStd[1] + bgStd[2] > 50.0)
        return c;

    const cv::Point clickLocal(click.x - roi.x, click.y - roi.y);
    const cv::Mat centerMask = (cv::Mat::zeros(roi.size(), CV_8UC1) == 1);
    cv::circle(centerMask, clickLocal, std::max(8, radius / 4), cv::Scalar(255), -1);
    const cv::Scalar fgMean = meanLab(labRoi, centerMask);

    const double centerDist = std::sqrt(
        std::pow(fgMean[0] - bgMean[0], 2) + std::pow(fgMean[1] - bgMean[1], 2) + std::pow(fgMean[2] - bgMean[2], 2));
    // Require strong contrast between the object's exterior ring and the object itself.
    // On a smooth gradient inside a photo card, the immediate surrounding ring is very
    // close in color to the clicked patch, so GrabCut would only grab a tiny synthetic blob.
    if (centerDist < 18.0)
        return c;

    cv::Mat mask(roi.size(), CV_8UC1, cv::Scalar(cv::GC_PR_BGD));
    mask.setTo(cv::GC_BGD, ringMask);
    cv::circle(mask, clickLocal, std::max(6, radius / 5), cv::Scalar(cv::GC_FGD), -1);

    const double threshold = std::max(12.0, centerDist * 0.45);
    for (int y = 0; y < roi.height; ++y) {
        for (int x = 0; x < roi.width; ++x) {
            if (mask.at<uchar>(y, x) == cv::GC_BGD || mask.at<uchar>(y, x) == cv::GC_FGD)
                continue;
            const cv::Vec3b v = labRoi.at<cv::Vec3b>(y, x);
            const double d = std::sqrt(std::pow(v[0] - bgMean[0], 2) + std::pow(v[1] - bgMean[1], 2)
                                       + std::pow(v[2] - bgMean[2], 2));
            mask.at<uchar>(y, x) = d > threshold ? cv::GC_PR_FGD : cv::GC_PR_BGD;
        }
    }

    cv::Mat bgModel, fgModel;
    try {
        cv::grabCut(bgrRoi, mask, cv::Rect(), bgModel, fgModel, 3, cv::GC_INIT_WITH_MASK);
    } catch (const cv::Exception &) {
        return c;
    }

    cv::Mat fg = (mask == cv::GC_FGD) | (mask == cv::GC_PR_FGD);
    cv::morphologyEx(fg, fg, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
    cv::morphologyEx(fg, fg, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5)));

    const double area = cv::countNonZero(fg);
    if (area < 120.0 || area > imageArea * 0.4)
        return c;

    cv::Mat labels, stats, centroids;
    cv::connectedComponentsWithStats(fg, labels, stats, centroids, 8, CV_32S);
    const int lid = labels.at<int>(clickLocal.y, clickLocal.x);
    if (lid <= 0)
        return c;
    fg = (labels == lid);

    const double leak = maskBoundaryLeak(fg, cv::Rect(0, 0, fg.cols, fg.rows));
    if (leak > 0.25)
        return c;

    Candidate cand = maskToCandidate(fg, clickLocal, roi.area(), DetectKind::Object);
    if (!std::isfinite(cand.score))
        return c;
    cand.box.x += roi.x;
    cand.box.y += roi.y;
    cand.contour = rectContour(cand.box);
    // Prefer coherent foreground-vs-background GrabCut over single-color flood slices:
    // a multi-colored object on a clean background has one continuous non-background
    // silhouette, whereas floodFill stops at internal color boundaries.
    const cv::Rect tightBox = cand.box;
    const double fillRatio = area / std::max(1.0, static_cast<double>(tightBox.area()));
    if (fillRatio < 0.35)
        return c; // sparse/fragmented mask (like scattered text glyphs) — let text detector handle it
    const double perimeter = cv::arcLength(cand.contour, true);
    const double compact = (4.0 * CV_PI * area) / std::max(1.0, perimeter * perimeter);
    cand.score = (tightBox.area() / imageArea) * 2.5 - fillRatio * 0.45 - compact * 0.35 - 0.15;
    cand.confidence = std::clamp(1.0 / (1.0 + std::max(0.0, cand.score)), 0.0, 1.0);
    return cand;
}

Candidate findLocalObjectOrIcon(const ImageContext &ctx, const cv::Point click)
{
    Candidate best;
    const double imageArea = static_cast<double>(ctx.lab.cols) * ctx.lab.rows;

    // Try a few local windows, from tight to slightly wider.
    for (int radius : {40, 80, 140, 220}) {
        cv::Rect roi(click.x - radius, click.y - radius, radius * 2, radius * 2);
        roi &= cv::Rect(0, 0, ctx.lab.cols, ctx.lab.rows);
        if (roi.width < 20 || roi.height < 20)
            continue;

        const cv::Scalar seedColor = ctx.lab.at<cv::Vec3b>(click.y, click.x);
        // Measure average Lab distance from click color across an annulus just outside the seed.
        cv::Mat dist(roi.size(), CV_32F);
        for (int y = 0; y < roi.height; ++y) {
            for (int x = 0; x < roi.width; ++x) {
                const cv::Vec3b v = ctx.lab.at<cv::Vec3b>(roi.y + y, roi.x + x);
                const double dL = v[0] - seedColor[0];
                const double da = v[1] - seedColor[1];
                const double db = v[2] - seedColor[2];
                dist.at<float>(y, x) = static_cast<float>(std::sqrt(dL * dL + da * da + db * db));
            }
        }

        double meanRing = 0, maxRing = 0;
        int ringCount = 0;
        const int innerR = radius / 4;
        const int outerR = radius;
        for (int y = 0; y < roi.height; ++y) {
            for (int x = 0; x < roi.width; ++x) {
                const int dx = x - radius;
                const int dy = y - radius;
                const int d2 = dx * dx + dy * dy;
                if (d2 >= innerR * innerR && d2 <= outerR * outerR) {
                    const float d = dist.at<float>(y, x);
                    meanRing += d;
                    maxRing = std::max<double>(maxRing, d);
                    ++ringCount;
                }
            }
        }
        if (ringCount == 0)
            continue;
        meanRing /= ringCount;

        // Only proceed if the click neighborhood looks like an island on a different background.
        if (meanRing < 8.0 && maxRing < 18.0)
            continue;

        // Flood-fill from the click in Lab space with a distance threshold adapted to the ring.
        const float threshold = std::max(8.0f, std::min(26.0f, static_cast<float>(meanRing * 0.55)));
        cv::Mat floodMask(roi.height + 2, roi.width + 2, CV_8UC1, cv::Scalar(0));
        cv::Rect filled;
        cv::floodFill(ctx.lab(roi), floodMask,
                      cv::Point(click.x - roi.x, click.y - roi.y), cv::Scalar(), &filled,
                      cv::Scalar::all(threshold), cv::Scalar::all(threshold),
                      cv::FLOODFILL_MASK_ONLY | 4 | (255 << 8));

        cv::Mat fg = (floodMask(cv::Rect(1, 1, roi.width, roi.height)) == 255);
        // Clean up small holes and noise.
        cv::morphologyEx(fg, fg, cv::MORPH_OPEN,
                         cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
        cv::morphologyEx(fg, fg, cv::MORPH_CLOSE,
                         cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(5, 5)));

        const double leak = maskBoundaryLeak(fg, cv::Rect(0, 0, fg.cols, fg.rows));
        const double area = cv::countNonZero(fg);
        if (area > imageArea * 0.4 || area < 120.0)
            continue;
        if (leak > 0.40)
            continue;

        // Keep only the connected component containing the click.
        cv::Mat labels, stats, centroids;
        cv::connectedComponentsWithStats(fg, labels, stats, centroids, 8, CV_32S);
        const int lid = labels.at<int>(click.y - roi.y, click.x - roi.x);
        if (lid <= 0)
            continue;
        fg = (labels == lid);

        Candidate c = maskToCandidate(fg, cv::Point(click.x - roi.x, click.y - roi.y), roi.area(), DetectKind::Object);
        if (!std::isfinite(c.score))
            continue;
        // Offset back to image coords.
        c.box.x += roi.x;
        c.box.y += roi.y;
        c.contour = rectContour(c.box);
        // Compactness bonus (scored on imageArea scale so candidates compare fairly).
        const double perimeter = cv::arcLength(c.contour, true);
        const double compact = (4.0 * CV_PI * area) / std::max(1.0, perimeter * perimeter);
        c.score = (c.box.area() / imageArea) * 3.0 - compact * 0.4;
        c.confidence = std::clamp(1.0 / (1.0 + std::max(0.0, c.score)), 0.0, 1.0);
        if (c.score < best.score)
            best = c;
    }

    // Multi-color / textured foreground objects on a cleaner background.
    for (int radius : {90, 160, 260}) {
        Candidate c = localGrabCutCandidate(ctx, click, radius);
        if (std::isfinite(c.score) && c.score < best.score)
            best = c;
    }

    return best;
}

Candidate expandLocalRegion(const ImageContext &ctx, const cv::Point click)
{
    Candidate best;
    const double imageArea = static_cast<double>(ctx.gray.cols) * ctx.gray.rows;

    // Stop at the FIRST strong border around the click, not the furthest edge.
    const cv::Rect box = snapRectByEdges(ctx, click);
    if (box.width < 40 || box.height < 40)
        return best;
    if (box.area() < imageArea * 0.005 || box.area() > imageArea * 0.55)
        return best;

    const BorderSupport bs = borderSupportFor(ctx, box);
    const double texture = interiorTexture(ctx.gray, box);
    if (!bs.ok() || texture < 5.0)
        return best;

    best.box = box;
    best.contour = rectContour(box);
    best.kind = DetectKind::UiRegion;
    best.score = (box.area() / imageArea) * 6.0 + (1.0 - bs.mean()) * 2.0 - std::min(1.0, texture / 40.0);
    best.confidence = 1.0 / (1.0 + best.score);
    return best;
}

Candidate findTextBlock(const ImageContext &ctx, const cv::Point click)
{
    Candidate best;
    const double imageArea = static_cast<double>(ctx.gray.cols) * ctx.gray.rows;

    // Use a local patch around the click so mixed dark/light screens don't
    // confuse global thresholding. Keep a wide horizontal window so full text
    // lines are captured.
    const int patchW = std::min(ctx.gray.cols, 760);
    const int patchH = std::min(ctx.gray.rows, 360);
    cv::Rect patch(click.x - patchW / 2, click.y - patchH / 2, patchW, patchH);
    patch &= cv::Rect(0, 0, ctx.gray.cols, ctx.gray.rows);
    if (patch.width < 40 || patch.height < 40)
        return best;

    cv::Mat localGray = ctx.gray(patch);
    cv::Mat binary;
    // Adaptive thresholding handles local lighting variations (mixed dark/light UI).
    cv::adaptiveThreshold(localGray, binary, 255, cv::ADAPTIVE_THRESH_GAUSSIAN_C,
                          cv::THRESH_BINARY, 21, 12);

    // Text is the minority foreground. After adaptiveThreshold the larger white
    // region is the page background, so invert when white pixels dominate.
    if (cv::countNonZero(binary) > binary.total() * 0.5)
        cv::bitwise_not(binary, binary);

    // Keep raw character-level binary mask before closing so we can verify true text density.
    cv::Mat charMask = binary.clone();

    // Horizontal closing joins words into text lines.
    const int kw = std::max(20, patch.width / 18);
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(kw, 1));
    cv::morphologyEx(binary, binary, cv::MORPH_CLOSE, kernel);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(binary, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    std::vector<cv::Rect> lines;
    for (const auto &c : contours) {
        cv::Rect r = cv::boundingRect(c);
        if (r.height < 4 || r.width < 16 || r.area() < 100)
            continue;
        // Reject massive solid blocks/boxes that aren't text lines.
        if (r.height > 72 && r.width < r.height * 2)
            continue;
        lines.push_back(r);
    }
    if (lines.empty())
        return best;

    std::sort(lines.begin(), lines.end(), [](const cv::Rect &a, const cv::Rect &b) { return a.y < b.y; });

    struct LineBand {
        cv::Rect box;
        int count = 0;
    };
    std::vector<LineBand> bands;
    for (const cv::Rect &r : lines) {
        if (bands.empty()) {
            bands.push_back({r, 1});
            continue;
        }
        LineBand &last = bands.back();
        const int gap = r.y - (last.box.y + last.box.height);
        if (gap <= std::max(4, last.box.height / 2)) {
            last.box |= r;
            ++last.count;
        } else {
            bands.push_back({r, 1});
        }
    }

    // Find the band closest to the click both vertically AND horizontally.
    int centerIdx = -1;
    int bestDist = std::numeric_limits<int>::max();
    for (int i = 0; i < static_cast<int>(bands.size()); ++i) {
        if (click.x < patch.x + bands[i].box.x - 16
            || click.x > patch.x + bands[i].box.x + bands[i].box.width + 16)
            continue; // click is outside this line's horizontal span (blank margin)
        const int cy = patch.y + bands[i].box.y + bands[i].box.height / 2;
        const int dist = std::abs(click.y - cy);
        if (dist < bestDist) {
            bestDist = dist;
            centerIdx = i;
        }
    }
    if (centerIdx < 0 || bestDist > 40)
        return best;

    cv::Rect para = bands[centerIdx].box;
    for (int i = centerIdx - 1; i >= 0; --i) {
        const int gap = bands[i + 1].box.y - (bands[i].box.y + bands[i].box.height);
        if (gap > bands[i].box.height * 2)
            break;
        para |= bands[i].box;
    }
    for (int i = centerIdx + 1; i < static_cast<int>(bands.size()); ++i) {
        const int gap = bands[i].box.y - (bands[i - 1].box.y + bands[i - 1].box.height);
        if (gap > bands[i - 1].box.height * 2)
            break;
        para |= bands[i].box;
    }

    const cv::Rect paraInPatch = para & cv::Rect(0, 0, patch.width, patch.height);
    para.x += patch.x;
    para.y += patch.y;
    para &= cv::Rect(0, 0, ctx.gray.cols, ctx.gray.rows);
    if (para.area() > imageArea * 0.65 || para.area() < 120 || paraInPatch.width < 12 || paraInPatch.height < 6)
        return best;

    // Validate text-like stroke density on the pre-closed character mask:
    // real text has many distinct small glyph components, unlike a solid card/icon.
    cv::Mat paraChars = charMask(paraInPatch);
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(paraChars, labels, stats, centroids, 8, CV_32S);
    int glyphComponents = 0;
    for (int i = 1; i < n; ++i) {
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if (area >= 6 && area <= 1200 && w >= 2 && w <= 48 && h >= 4 && h <= 56)
            ++glyphComponents;
    }
    if (glyphComponents < 6)
        return best;

    best.box = para;
    best.contour = rectContour(para);
    best.kind = DetectKind::TextBlock;
    // A validated multi-glyph text block should beat partial local-object grabs.
    best.score = (para.area() / imageArea) * 2.5 - 1.15;
    best.confidence = std::clamp(1.0 / (1.0 + std::max(0.0, best.score)), 0.0, 1.0);
    return best;
}

// Combine all cues for the clicked point.
std::vector<Candidate> generateCandidates(const ImageContext &ctx, const cv::Point &click)
{
    std::vector<Candidate> all;
    auto frames = findBorderVerifiedFrames(ctx, &click);
    all.insert(all.end(), frames.begin(), frames.end());

    Candidate local = findLocalObjectOrIcon(ctx, click);
    if (std::isfinite(local.score))
        all.push_back(local);

    Candidate expanded = expandLocalRegion(ctx, click);
    if (std::isfinite(expanded.score))
        all.push_back(expanded);

    Candidate text = findTextBlock(ctx, click);
    if (std::isfinite(text.score))
        all.push_back(text);

    return all;
}

// Deduplicate candidates by IoU and sort by score (best first).
std::vector<Candidate> deduplicateAndSort(std::vector<Candidate> candidates)
{
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate &a, const Candidate &b) { return a.score < b.score; });
    std::vector<Candidate> out;
    for (const Candidate &c : candidates) {
        bool dup = false;
        for (const Candidate &u : out) {
            if (rectIou(c.box, u.box) > 0.75) {
                dup = true;
                break;
            }
        }
        if (!dup)
            out.push_back(c);
    }
    return out;
}

ObjectDetectResult buildResult(const Candidate &best, const std::vector<Candidate> &sorted,
                               const ImageContext &ctx)
{
    ObjectDetectResult result;
    if (!std::isfinite(best.score) || best.contour.size() < 3) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "No image or object found under the click — try dragging a box instead.");
        return result;
    }

    cv::Rect box = scaleRectBack(best.box, ctx.scale, ctx.fullW, ctx.fullH);
    box.x = std::max(0, box.x - 2);
    box.y = std::max(0, box.y - 2);
    box.width = std::min(ctx.fullW - box.x, box.width + 4);
    box.height = std::min(ctx.fullH - box.y, box.height + 4);

    if (box.width < 12 || box.height < 12 || box.area() > ctx.fullW * ctx.fullH * 0.95) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "Detection grabbed too much — try dragging a box instead.");
        return result;
    }

    result.bounds = cvRectToQRect(box);
    result.contour = {
        QPointF(box.x, box.y),
        QPointF(box.x + box.width, box.y),
        QPointF(box.x + box.width, box.y + box.height),
        QPointF(box.x, box.y + box.height),
    };
    result.kind = best.kind;
    result.confidence = best.confidence;
    switch (best.kind) {
    case DetectKind::CardOrImage:
        result.label = QStringLiteral("Image");
        break;
    case DetectKind::Object:
        result.label = QStringLiteral("Object");
        break;
    case DetectKind::UiRegion:
        result.label = QStringLiteral("Region");
        break;
    case DetectKind::TextBlock:
        result.label = QStringLiteral("Text");
        break;
    default:
        result.label = QStringLiteral("Region");
        break;
    }

    for (const Candidate &c : sorted) {
        if (rectIou(c.box, best.box) > 0.75)
            continue;
        cv::Rect r = scaleRectBack(c.box, ctx.scale, ctx.fullW, ctx.fullH);
        if (r.width >= 12 && r.height >= 12)
            result.alternatives.append(cvRectToQRect(r));
    }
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

    ImageContext ctx = prepareContext(image, 1280);
    if (ctx.bgr.empty()) {
        result.error = QCoreApplication::translate("ObjectDetect", "Could not prepare the image for detection.");
        return result;
    }

    const cv::Point clickSmall(std::clamp(qRound(click.x() * ctx.scale), 0, ctx.bgr.cols - 1),
                               std::clamp(qRound(click.y() * ctx.scale), 0, ctx.bgr.rows - 1));

    // Prefer a validated multi-glyph text block over an accidental local-object fragment
    // covering a single word/letter cluster inside that text block.
    std::vector<Candidate> all = generateCandidates(ctx, clickSmall);
    const auto textIt = std::find_if(all.begin(), all.end(),
                                     [](const Candidate &c) { return c.kind == DetectKind::TextBlock; });
    if (textIt != all.end()) {
        for (Candidate &c : all) {
            if (c.kind == DetectKind::Object) {
                const cv::Rect inter = c.box & textIt->box;
                if (inter.area() > c.box.area() * 0.5 && c.box.area() < textIt->box.area() * 0.7)
                    c.score += 1.5;
            }
        }
    }
    if (all.empty()) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "No image or object found under the click — try dragging a box instead.");
        return result;
    }

    std::vector<Candidate> sorted = deduplicateAndSort(all);
    // Never snap a single click to essentially the whole screen — that is a
    // window, not the object the user meant.
    const double imageArea = static_cast<double>(ctx.bgr.cols) * ctx.bgr.rows;
    sorted.erase(std::remove_if(sorted.begin(), sorted.end(),
                                [imageArea](const Candidate &c) {
                                    return static_cast<double>(c.box.area())
                                           > kMaxClickSnapAreaFraction * imageArea;
                                }),
                 sorted.end());
    if (sorted.empty() || !std::isfinite(sorted.front().score)) {
        result.error = QCoreApplication::translate("ObjectDetect",
                                                   "No image or object found under the click — try dragging a box instead.");
        return result;
    }

    return buildResult(sorted.front(), sorted, ctx);
}

ObjectDetectResult detectFromLasso(const QImage &image, const QVector<QPointF> &lassoImagePoints)
{
    ObjectDetectResult result;
    if (image.isNull() || lassoImagePoints.size() < 3) {
        result.error = QCoreApplication::translate("ObjectDetect", "Lasso was too small to refine.");
        return result;
    }

    ImageContext ctx = prepareContext(image, 1280);
    if (ctx.bgr.empty()) {
        result.error = QCoreApplication::translate("ObjectDetect", "Could not prepare the image for detection.");
        return result;
    }

    std::vector<cv::Point> lasso;
    lasso.reserve(lassoImagePoints.size());
    for (const QPointF &p : lassoImagePoints) {
        lasso.emplace_back(std::clamp(qRound(p.x() * ctx.scale), 0, ctx.bgr.cols - 1),
                           std::clamp(qRound(p.y() * ctx.scale), 0, ctx.bgr.rows - 1));
    }

    cv::Rect lassoBox = cv::boundingRect(lasso);
    lassoBox.x = std::max(0, lassoBox.x - 2);
    lassoBox.y = std::max(0, lassoBox.y - 2);
    lassoBox.width = std::min(ctx.bgr.cols - lassoBox.x, lassoBox.width + 4);
    lassoBox.height = std::min(ctx.bgr.rows - lassoBox.y, lassoBox.height + 4);

    if (lassoBox.width < 12 || lassoBox.height < 12) {
        result.error = QCoreApplication::translate("ObjectDetect", "Lasso was too small to refine.");
        return result;
    }

    const double lassoArea = static_cast<double>(lassoBox.area());

    cv::Moments m = cv::moments(lasso);
    cv::Point centroid = lasso.front();
    if (m.m00 > 1)
        centroid = cv::Point(static_cast<int>(m.m10 / m.m00), static_cast<int>(m.m01 / m.m00));
    centroid.x = std::clamp(centroid.x, 0, ctx.bgr.cols - 1);
    centroid.y = std::clamp(centroid.y, 0, ctx.bgr.rows - 1);

    std::vector<Candidate> all = generateCandidates(ctx, centroid);
    // Also add local-object and expansion centered on the lasso centroid explicitly.
    Candidate local = findLocalObjectOrIcon(ctx, centroid);
    if (std::isfinite(local.score))
        all.push_back(local);
    Candidate expanded = expandLocalRegion(ctx, centroid);
    if (std::isfinite(expanded.score))
        all.push_back(expanded);

    Candidate best;
    best.score = std::numeric_limits<double>::infinity();

    for (const Candidate &c : all) {
        if (!std::isfinite(c.score) || c.box.area() < 100)
            continue;
        const double candArea = c.box.area();
        // Reject anything wildly larger than the drawn lasso (the whole window is
        // the classic failure): kMaxSnapAreaGrowth is the hard ceiling, and 2.2
        // keeps a small circle from jumping to a big parent frame.
        const double maxSnapArea = std::min(kMaxSnapAreaGrowth, 2.2) * lassoArea;
        if (candArea < lassoArea * 0.35 || candArea > maxSnapArea)
            continue;
        const cv::Rect inter = c.box & lassoBox;
        if (inter.width <= 0 || inter.height <= 0)
            continue;
        const double iou = rectIou(c.box, lassoBox);
        const double coverLasso = inter.area() / std::max(1.0, lassoArea);
        const double coverFrame = inter.area() / std::max(1.0, candArea);

        const bool looseCircleSnap = coverFrame >= 0.78 && candArea >= lassoArea * 0.20;
        const bool closeMatch = iou >= 0.45;
        const bool containedMatch = coverFrame >= 0.80 && coverLasso >= 0.25;

        if (!looseCircleSnap && !closeMatch && !containedMatch)
            continue;

        const BorderSupport bs = borderSupportFor(ctx, c.box);
        double rank = c.score;
        if (closeMatch && bs.ok())
            rank -= 1.2;
        if (looseCircleSnap)
            rank -= 0.8;

        if (rank < best.score) {
            best = c;
            best.score = rank;
        }
    }

    if (!std::isfinite(best.score)) {
        result.error = QCoreApplication::translate("ObjectDetect", "Could not refine the circle.");
        return result;
    }

    std::vector<Candidate> sorted;
    sorted.push_back(best);
    return buildResult(best, sorted, ctx);
}

void applyFreehandFallback(ObjectDetectResult &result, const QVector<QPointF> &lassoImagePoints)
{
    const QRectF r = Lasso::bounds(lassoImagePoints);
    result.bounds = r.toRect();
    result.contour = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
    result.kind = DetectKind::Freehand;
    result.label = QStringLiteral("Region");
    result.confidence = 0.5;
    // The detection error is stale once the raw lasso replaces it, but ok()
    // itself requires an empty error — decide on the bounds alone.
    if (result.hasUsableBounds())
        result.error.clear();
}

void applyWindowFallback(ObjectDetectResult &result, const QRectF &rect)
{
    QRectF r = rect.adjusted(4, 4, -4, -4);
    if (r.width() < 24 || r.height() < 24)
        r = rect;
    result.bounds = r.toRect();
    result.contour = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
    result.kind = DetectKind::UiRegion;
    result.label = QStringLiteral("Region");
    result.confidence = 0.75;
    if (result.hasUsableBounds())
        result.error.clear();
}
