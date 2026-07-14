#ifndef CPP_SUNFLOW_CORE_RENDERER_BUCKET_RENDERER_HPP
#define CPP_SUNFLOW_CORE_RENDERER_BUCKET_RENDERER_HPP

#include "../bucket_order.hpp"
#include "../filter.hpp"
#include "../image_sampler.hpp"
#include "image_sample.hpp"

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace org { namespace sunflow { namespace core { namespace renderer {

class BucketRenderer final : public ImageSampler {
public:
    struct BucketSampleLayout {
        int x0;
        int y0;
        int bucketWidth;
        int bucketHeight;
        int sx0;
        int sy0;
        int sampleWidth;
        int sampleHeight;

        int sampleCount() const;
    };

    BucketRenderer();

    bool prepare(Options& options, Scene& scene, int width, int height) override;
    void render(Display& display) override;

    int imageWidth() const;
    int imageHeight() const;
    int bucketSize() const;
    int numBucketsX() const;
    int numBucketsY() const;
    int minAADepth() const;
    int maxAADepth() const;
    int superSampling() const;
    int subPixelSize() const;
    int minStepSize() const;
    int maxStepSize() const;
    int filterSampleRadius() const;
    float filterHalfSize() const;
    float threshold() const;
    bool useJitter() const;
    bool progressEnabled() const;
    const std::string& filterName() const;
    const std::string& bucketOrderName() const;
    const std::vector<int>& bucketCoords() const;
    const std::vector<int>& sigma() const;
    BucketSampleLayout sampleLayoutForBucket(int bx, int by) const;
    std::vector<ImageSample> createSamples(const BucketSampleLayout& layout) const;

private:
    Scene* scene_;
    Display* display_;
    int imageWidth_;
    int imageHeight_;
    std::string bucketOrderName_;
    std::shared_ptr<BucketOrder> bucketOrder_;
    int bucketSize_;
    int bucketCounter_;
    std::vector<int> bucketCoords_;
    int numBucketsX_;
    int numBucketsY_;

    int minAADepth_;
    int maxAADepth_;
    int superSampling_;
    float contrastThreshold_;
    bool jitter_;
    bool displayAA_;

    double invSuperSampling_;
    int subPixelSize_;
    int minStepSize_;
    int maxStepSize_;
    std::vector<int> sigma_;
    float thresh_;
    bool useJitter_;

    std::string filterName_;
    std::shared_ptr<Filter> filter_;
    int fs_;
    float fhs_;
    bool progressEnabled_;
    int totalBuckets_;
    int completedBuckets_;
    int lastReportedBuckets_;
    std::chrono::steady_clock::time_point renderStart_;
    std::chrono::steady_clock::time_point nextProgressReport_;
    std::vector<std::pair<int, int>> activeBuckets_;
    mutable std::mutex progressMutex_;

    void renderBucket(int bx, int by, int threadID);
    void startProgress(int threads);
    void markBucketAssigned(int threadID, int bx, int by);
    void markBucketCompleted(int threadID);
    void reportProgress(bool force);
    void computeSubPixel(ImageSample& sample, IntersectionState& istate);
    void refineSamples(std::vector<ImageSample>& samples, int sampleWidth,
                       int x, int y, int stepSize, float thresh,
                       IntersectionState& istate);
    void filterSamplesToBucket(const BucketSampleLayout& layout,
                               const std::vector<ImageSample>& samples,
                               std::vector<image::Color>& bucketRGB,
                               std::vector<float>& bucketAlpha) const;
    void displayAABucket(const BucketSampleLayout& layout,
                         const std::vector<ImageSample>& samples,
                         std::vector<image::Color>& bucketRGB,
                         std::vector<float>& bucketAlpha) const;
    static std::string aaDepthToString(int depth);
};

}}}}  // namespace org::sunflow::core::renderer

#endif
