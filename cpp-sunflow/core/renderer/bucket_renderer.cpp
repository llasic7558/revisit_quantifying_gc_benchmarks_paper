#include "bucket_renderer.hpp"

#include "../bucket/bucket_order_factory.hpp"
#include "../display.hpp"
#include "../filter/filter_factory.hpp"
#include "../intersection_state.hpp"
#include "../options.hpp"
#include "../../image/color.hpp"
#include "../../math/math_utils.hpp"
#include "../../math/qmc.hpp"
#include "render_object_map.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

namespace org { namespace sunflow { namespace core { namespace renderer {

namespace {

constexpr auto kProgressInterval = std::chrono::seconds(5);

}  // namespace

int BucketRenderer::BucketSampleLayout::sampleCount() const {
    return sampleWidth * sampleHeight;
}

BucketRenderer::BucketRenderer()
    : scene_(nullptr), display_(nullptr), imageWidth_(0), imageHeight_(0),
      bucketOrderName_("hilbert"), bucketOrder_(), bucketSize_(32),
      bucketCounter_(0), bucketCoords_(),
      numBucketsX_(0), numBucketsY_(0), minAADepth_(0), maxAADepth_(0),
      superSampling_(0), contrastThreshold_(0.1f), jitter_(false),
      displayAA_(false), invSuperSampling_(0.0), subPixelSize_(1),
      minStepSize_(1), maxStepSize_(1), sigma_(), thresh_(0.0f),
      useJitter_(false), filterName_("box"), filter_(), fs_(0), fhs_(0.5f),
      progressEnabled_(false), totalBuckets_(0), completedBuckets_(0), lastReportedBuckets_(-1),
      renderStart_(), nextProgressReport_(), activeBuckets_(), progressMutex_() {}

bool BucketRenderer::prepare(Options& options, Scene& scene, int width, int height) {
    scene_ = &scene;
    imageWidth_ = width;
    imageHeight_ = height;

    bucketSize_ = options.getInt("bucket.size", bucketSize_);
    bucketOrderName_ = options.getString("bucket.order", bucketOrderName_);
    minAADepth_ = options.getInt("aa.min", minAADepth_);
    maxAADepth_ = options.getInt("aa.max", maxAADepth_);
    superSampling_ = options.getInt("aa.samples", superSampling_);
    displayAA_ = options.getBoolean("aa.display", displayAA_);
    jitter_ = options.getBoolean("aa.jitter", jitter_);
    contrastThreshold_ = options.getFloat("aa.contrast", contrastThreshold_);
    progressEnabled_ = options.getBoolean("bench.progress", false);

    bucketSize_ = math::MathUtils::clamp(bucketSize_, 16, 512);
    numBucketsX_ = (imageWidth_ + bucketSize_ - 1) / bucketSize_;
    numBucketsY_ = (imageHeight_ + bucketSize_ - 1) / bucketSize_;
    bucketOrder_ = bucket::BucketOrderFactory::create(bucketOrderName_);
    bucketCoords_ = bucketOrder_->getBucketSequence(numBucketsX_, numBucketsY_);
    totalBuckets_ = static_cast<int>(bucketCoords_.size() / 2);

    minAADepth_ = math::MathUtils::clamp(minAADepth_, -4, 5);
    maxAADepth_ = math::MathUtils::clamp(maxAADepth_, minAADepth_, 5);
    superSampling_ = math::MathUtils::clamp(superSampling_, 1, 256);
    invSuperSampling_ = 1.0 / static_cast<double>(superSampling_);
    subPixelSize_ = maxAADepth_ > 0 ? (1 << maxAADepth_) : 1;
    minStepSize_ = maxAADepth_ >= 0 ? 1 : (1 << (-maxAADepth_));
    maxStepSize_ = minAADepth_ == maxAADepth_
        ? minStepSize_
        : (minAADepth_ > 0 ? (1 << minAADepth_) : (subPixelSize_ << (-minAADepth_)));
    useJitter_ = jitter_ && maxAADepth_ > 0;
    contrastThreshold_ = math::MathUtils::clamp(contrastThreshold_, 0.0f, 1.0f);
    thresh_ = contrastThreshold_ * static_cast<float>(std::pow(2.0f, static_cast<float>(minAADepth_)));

    filterName_ = options.getString("filter", filterName_);
    filter_ = filter::FilterFactory::get(filterName_);
    if (!filter_) {
        std::cerr << "Unrecognized filter type: \"" << filterName_ << "\" - defaulting to box\n";
        filter_ = filter::FilterFactory::get("box");
        filterName_ = "box";
    }
    fhs_ = filter_->getSize() * 0.5f;
    fs_ = static_cast<int>(std::ceil(subPixelSize_ * (fhs_ - 0.5f)));

    sigma_ = math::QMC::generateSigmaTable(subPixelSize_ << 7);
    return true;
}

void BucketRenderer::render(Display& display) {
    display_ = &display;
    display.imageBegin(imageWidth_, imageHeight_, bucketSize_);
    bucketCounter_ = 0;

    int threads = scene_ ? scene_->getThreads() : 1;
    threads = math::MathUtils::clamp(threads, 1, std::max(1, static_cast<int>(bucketCoords_.size() / 2)));
    startProgress(threads);
    std::mutex mutex;
    std::vector<std::thread> workers;
    workers.reserve(static_cast<std::size_t>(threads));
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([this, t, &mutex]() {
            while (true) {
                int bx = 0;
                int by = 0;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (bucketCounter_ >= static_cast<int>(bucketCoords_.size())) {
                        return;
                    }
                    bx = bucketCoords_[static_cast<std::size_t>(bucketCounter_)];
                    by = bucketCoords_[static_cast<std::size_t>(bucketCounter_ + 1)];
                    bucketCounter_ += 2;
                }
                markBucketAssigned(t, bx, by);
                renderBucket(bx, by, t);
                markBucketCompleted(t);
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    reportProgress(true);
    display.imageEnd();
}

int BucketRenderer::imageWidth() const { return imageWidth_; }
int BucketRenderer::imageHeight() const { return imageHeight_; }
int BucketRenderer::bucketSize() const { return bucketSize_; }
int BucketRenderer::numBucketsX() const { return numBucketsX_; }
int BucketRenderer::numBucketsY() const { return numBucketsY_; }
int BucketRenderer::minAADepth() const { return minAADepth_; }
int BucketRenderer::maxAADepth() const { return maxAADepth_; }
int BucketRenderer::superSampling() const { return superSampling_; }
int BucketRenderer::subPixelSize() const { return subPixelSize_; }
int BucketRenderer::minStepSize() const { return minStepSize_; }
int BucketRenderer::maxStepSize() const { return maxStepSize_; }
int BucketRenderer::filterSampleRadius() const { return fs_; }
float BucketRenderer::filterHalfSize() const { return fhs_; }
float BucketRenderer::threshold() const { return thresh_; }
bool BucketRenderer::useJitter() const { return useJitter_; }
bool BucketRenderer::progressEnabled() const { return progressEnabled_; }
const std::string& BucketRenderer::filterName() const { return filterName_; }
const std::string& BucketRenderer::bucketOrderName() const { return bucketOrderName_; }
const std::vector<int>& BucketRenderer::bucketCoords() const { return bucketCoords_; }
const std::vector<int>& BucketRenderer::sigma() const { return sigma_; }

void BucketRenderer::startProgress(int threads) {
    std::lock_guard<std::mutex> lock(progressMutex_);
    completedBuckets_ = 0;
    lastReportedBuckets_ = -1;
    renderStart_ = std::chrono::steady_clock::now();
    nextProgressReport_ = renderStart_ + kProgressInterval;
    activeBuckets_.assign(static_cast<std::size_t>(threads), std::make_pair(-1, -1));
}

void BucketRenderer::markBucketAssigned(int threadID, int bx, int by) {
    if (!progressEnabled_) {
        return;
    }
    std::lock_guard<std::mutex> lock(progressMutex_);
    if (threadID >= 0 && threadID < static_cast<int>(activeBuckets_.size())) {
        activeBuckets_[static_cast<std::size_t>(threadID)] = std::make_pair(bx, by);
    }
}

void BucketRenderer::markBucketCompleted(int threadID) {
    if (!progressEnabled_) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(progressMutex_);
        if (threadID >= 0 && threadID < static_cast<int>(activeBuckets_.size())) {
            activeBuckets_[static_cast<std::size_t>(threadID)] = std::make_pair(-1, -1);
        }
        ++completedBuckets_;
    }
    reportProgress(false);
}

void BucketRenderer::reportProgress(bool force) {
    if (!progressEnabled_) {
        return;
    }

    std::lock_guard<std::mutex> lock(progressMutex_);
    auto now = std::chrono::steady_clock::now();
    bool finished = completedBuckets_ >= totalBuckets_;
    if (force && finished && lastReportedBuckets_ == completedBuckets_) {
        return;
    }
    if (!force && !finished && now < nextProgressReport_) {
        return;
    }
    if (!force && !finished) {
        do {
            nextProgressReport_ += kProgressInterval;
        } while (nextProgressReport_ <= now);
    }

    double elapsedSeconds =
        std::chrono::duration<double>(now - renderStart_).count();
    double bucketsPerSecond =
        elapsedSeconds > 0.0 ? static_cast<double>(completedBuckets_) / elapsedSeconds : 0.0;

    std::ostringstream active;
    bool first = true;
    for (const auto& bucket : activeBuckets_) {
        if (bucket.first < 0 || bucket.second < 0) {
            continue;
        }
        if (first) {
            active << " active=";
            first = false;
        } else {
            active << ",";
        }
        active << "(" << bucket.first << "," << bucket.second << ")";
    }

    std::fprintf(stderr,
                 "progress: buckets=%d/%d elapsed=%.1fs rate=%.2f buckets/s%s\n",
                 completedBuckets_,
                 totalBuckets_,
                 elapsedSeconds,
                 bucketsPerSecond,
                 active.str().c_str());
    lastReportedBuckets_ = completedBuckets_;
}

BucketRenderer::BucketSampleLayout BucketRenderer::sampleLayoutForBucket(int bx, int by) const {
    BucketSampleLayout layout{};
    layout.x0 = bx * bucketSize_;
    layout.y0 = by * bucketSize_;
    layout.bucketWidth = std::min(bucketSize_, imageWidth_ - layout.x0);
    layout.bucketHeight = std::min(bucketSize_, imageHeight_ - layout.y0);
    if (layout.bucketWidth <= 0 || layout.bucketHeight <= 0) {
        layout.bucketWidth = 0;
        layout.bucketHeight = 0;
        layout.sampleWidth = 0;
        layout.sampleHeight = 0;
        return layout;
    }

    layout.sx0 = layout.x0 * subPixelSize_ - fs_;
    layout.sy0 = layout.y0 * subPixelSize_ - fs_;
    layout.sampleWidth = layout.bucketWidth * subPixelSize_ + fs_ * 2;
    layout.sampleHeight = layout.bucketHeight * subPixelSize_ + fs_ * 2;

    layout.sampleWidth = (layout.sampleWidth + (maxStepSize_ - 1)) & (~(maxStepSize_ - 1));
    layout.sampleHeight = (layout.sampleHeight + (maxStepSize_ - 1)) & (~(maxStepSize_ - 1));
    if (maxStepSize_ > 1) {
        ++layout.sampleWidth;
        ++layout.sampleHeight;
    }
    return layout;
}

std::vector<ImageSample> BucketRenderer::createSamples(const BucketSampleLayout& layout) const {
    std::vector<ImageSample> samples;
    if (layout.sampleWidth <= 0 || layout.sampleHeight <= 0 || sigma_.empty()) {
        return samples;
    }

    samples.reserve(static_cast<std::size_t>(layout.sampleCount()));
    float invSubPixelSize = 1.0f / static_cast<float>(subPixelSize_);
    int mask = static_cast<int>(sigma_.size()) - 1;
    for (int y = 0; y < layout.sampleHeight; ++y) {
        for (int x = 0; x < layout.sampleWidth; ++x) {
            int sx = layout.sx0 + x;
            int sy = layout.sy0 + y;
            int j = sx & mask;
            int k = sy & mask;
            int instance = j * static_cast<int>(sigma_.size()) + sigma_[static_cast<std::size_t>(k)];
            float dx = useJitter_ ? static_cast<float>(sigma_[static_cast<std::size_t>(k)]) /
                                     static_cast<float>(sigma_.size())
                                  : 0.5f;
            float dy = useJitter_ ? static_cast<float>(sigma_[static_cast<std::size_t>(j)]) /
                                     static_cast<float>(sigma_.size())
                                  : 0.5f;
            float rx = (static_cast<float>(sx) + dx) * invSubPixelSize;
            float ry = (static_cast<float>(sy) + dy) * invSubPixelSize;
            ry = static_cast<float>(imageHeight_) - ry - 1.0f;
            samples.emplace_back(rx, ry, instance);
        }
    }
    return samples;
}

void BucketRenderer::renderBucket(int bx, int by, int threadID) {
    BucketSampleLayout layout = sampleLayoutForBucket(bx, by);
    if (layout.bucketWidth <= 0 || layout.bucketHeight <= 0 || !display_) {
        return;
    }

    display_->imagePrepare(layout.x0, layout.y0, layout.bucketWidth, layout.bucketHeight, threadID);

    std::vector<ImageSample> samples = createSamples(layout);
    IntersectionState istate;
    for (int x = 0; x < layout.sampleWidth - 1; x += maxStepSize_) {
        for (int y = 0; y < layout.sampleHeight - 1; y += maxStepSize_) {
            refineSamples(samples, layout.sampleWidth, x, y, maxStepSize_, thresh_, istate);
        }
    }

    std::vector<image::Color> bucketRGB;
    std::vector<float> bucketAlpha;
    if (displayAA_) {
        displayAABucket(layout, samples, bucketRGB, bucketAlpha);
    } else {
        filterSamplesToBucket(layout, samples, bucketRGB, bucketAlpha);
    }
    display_->imageUpdate(layout.x0, layout.y0, layout.bucketWidth, layout.bucketHeight,
                          bucketRGB, bucketAlpha);
}

void BucketRenderer::computeSubPixel(ImageSample& sample, IntersectionState& istate) {
    float x = sample.rx;
    float y = sample.ry;
    double q0 = math::QMC::halton(1, sample.i);
    double q1 = math::QMC::halton(2, sample.i);
    double q2 = math::QMC::halton(3, sample.i);

    if (superSampling_ > 1) {
        auto state = scene_ ? scene_->getRadiance(istate, x, y, q1, q2, q0, sample.i) : ShadingStatePtr();
        sample.add(state.get());
        for (int i = 1; i < superSampling_; ++i) {
            double time = math::QMC::mod1(q0 + i * invSuperSampling_);
            double lensU = math::QMC::mod1(q1 + math::QMC::halton(0, i));
            double lensV = math::QMC::mod1(q2 + math::QMC::halton(1, i));
            state = scene_ ? scene_->getRadiance(istate, x, y, lensU, lensV, time, sample.i + i) : ShadingStatePtr();
            sample.add(state.get());
        }
        sample.scale(static_cast<float>(invSuperSampling_));
    } else {
        auto state = scene_ ? scene_->getRadiance(istate, x, y, q1, q2, q0, sample.i) : ShadingStatePtr();
        sample.set(state.get());
    }
}

void BucketRenderer::refineSamples(std::vector<ImageSample>& samples, int sampleWidth,
                                   int x, int y, int stepSize, float thresh,
                                   IntersectionState& istate) {
    int dx = stepSize;
    int dy = stepSize * sampleWidth;
    int i00 = x + y * sampleWidth;
    ImageSample& s00 = samples[static_cast<std::size_t>(i00)];
    ImageSample& s01 = samples[static_cast<std::size_t>(i00 + dy)];
    ImageSample& s10 = samples[static_cast<std::size_t>(i00 + dx)];
    ImageSample& s11 = samples[static_cast<std::size_t>(i00 + dx + dy)];
    if (!s00.sampled()) computeSubPixel(s00, istate);
    if (!s01.sampled()) computeSubPixel(s01, istate);
    if (!s10.sampled()) computeSubPixel(s10, istate);
    if (!s11.sampled()) computeSubPixel(s11, istate);

    if (stepSize > minStepSize_) {
        if (s00.isDifferent(s01, thresh) || s00.isDifferent(s10, thresh) ||
            s00.isDifferent(s11, thresh) || s01.isDifferent(s11, thresh) ||
            s10.isDifferent(s11, thresh) || s01.isDifferent(s10, thresh)) {
            stepSize >>= 1;
            thresh *= 2.0f;
            refineSamples(samples, sampleWidth, x, y, stepSize, thresh, istate);
            refineSamples(samples, sampleWidth, x + stepSize, y, stepSize, thresh, istate);
            refineSamples(samples, sampleWidth, x, y + stepSize, stepSize, thresh, istate);
            refineSamples(samples, sampleWidth, x + stepSize, y + stepSize, stepSize, thresh, istate);
            return;
        }
    }

    float ds = 1.0f / static_cast<float>(stepSize);
    for (int i = 0; i <= stepSize; ++i) {
        for (int j = 0; j <= stepSize; ++j) {
            ImageSample& sample = samples[static_cast<std::size_t>(x + i + (y + j) * sampleWidth)];
            if (!sample.processed()) {
                ImageSample::bilerp(sample, s00, s01, s10, s11,
                                    static_cast<float>(i) * ds,
                                    static_cast<float>(j) * ds);
            }
        }
    }
}

void BucketRenderer::filterSamplesToBucket(
    const BucketSampleLayout& layout,
    const std::vector<ImageSample>& samples,
    std::vector<image::Color>& bucketRGB,
    std::vector<float>& bucketAlpha) const {
    bucketRGB.clear();
    bucketAlpha.clear();
    bucketRGB.reserve(static_cast<std::size_t>(layout.bucketWidth * layout.bucketHeight));
    bucketAlpha.reserve(static_cast<std::size_t>(layout.bucketWidth * layout.bucketHeight));

    float cy = static_cast<float>(imageHeight_ - 1) - (static_cast<float>(layout.y0) + 0.5f);
    for (int y = 0; y < layout.bucketHeight; ++y, cy -= 1.0f) {
        float cx = static_cast<float>(layout.x0) + 0.5f;
        for (int x = 0; x < layout.bucketWidth; ++x, cx += 1.0f) {
            image::Color c = *image::Color::BLACK;
            float weight = 0.0f;
            int sy = y * subPixelSize_;
            for (int j = -fs_; j <= fs_; ++j, ++sy) {
                int sx = x * subPixelSize_;
                int s = sx + sy * layout.sampleWidth;
                for (int i = -fs_; i <= fs_; ++i, ++sx, ++s) {
                    const ImageSample& sample = samples[static_cast<std::size_t>(s)];
                    float dx = sample.rx - cx;
                    if (std::fabs(dx) > fhs_) {
                        continue;
                    }
                    float dy = sample.ry - cy;
                    if (std::fabs(dy) > fhs_) {
                        continue;
                    }
                    float f = filter_->get(dx, dy);
                    c.madd(f, sample.c);
                    weight += f;
                }
            }
            if (weight > 0.0f) {
                c.mul(1.0f / weight);
            }
            bucketRGB.push_back(c);
            bucketAlpha.push_back(1.0f);
        }
    }
}

void BucketRenderer::displayAABucket(
    const BucketSampleLayout& layout,
    const std::vector<ImageSample>& samples,
    std::vector<image::Color>& bucketRGB,
    std::vector<float>& bucketAlpha) const {
    bucketRGB.clear();
    bucketAlpha.clear();
    bucketRGB.reserve(static_cast<std::size_t>(layout.bucketWidth * layout.bucketHeight));
    bucketAlpha.reserve(static_cast<std::size_t>(layout.bucketWidth * layout.bucketHeight));
    float invArea = 1.0f / static_cast<float>(subPixelSize_ * subPixelSize_);
    for (int y = 0; y < layout.bucketHeight; ++y) {
        for (int x = 0; x < layout.bucketWidth; ++x) {
            int sampled = 0;
            for (int i = 0; i < subPixelSize_; ++i) {
                for (int j = 0; j < subPixelSize_; ++j) {
                    int sx = x * subPixelSize_ + fs_ + i;
                    int sy = y * subPixelSize_ + fs_ + j;
                    int s = sx + sy * layout.sampleWidth;
                    sampled += samples[static_cast<std::size_t>(s)].sampled() ? 1 : 0;
                }
            }
            bucketRGB.emplace_back(static_cast<float>(sampled) * invArea);
            bucketAlpha.push_back(1.0f);
        }
    }
}

std::string BucketRenderer::aaDepthToString(int depth) {
    int pixelAA = depth < 0 ? -(1 << (-depth)) : (1 << depth);
    return (depth < 0 ? "1/" : "") + std::to_string(pixelAA * pixelAA) +
           " sample" + (depth == 0 ? "" : "s");
}

}}}}  // namespace org::sunflow::core::renderer
