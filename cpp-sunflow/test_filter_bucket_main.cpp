#include "core/bucket/hilbert_bucket_order.hpp"
#include "core/bucket/bucket_order_factory.hpp"
#include "core/filter/box_filter.hpp"
#include "core/filter/filter_factory.hpp"
#include "core/filter/triangle_filter.hpp"

#include <cmath>
#include <iostream>
#include <vector>

using org::sunflow::core::bucket::HilbertBucketOrder;
using org::sunflow::core::filter::BoxFilter;
using org::sunflow::core::filter::TriangleFilter;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-6f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    TriangleFilter f(2.0f);
    require(close(f.getSize(), 2.0f), "triangle filter size");
    require(close(f.get(0.0f, 0.0f), 1.0f), "triangle filter center");
    require(close(f.get(0.5f, 0.5f), 0.25f), "triangle filter half offset");
    require(close(f.get(1.0f, 0.0f), 0.0f), "triangle filter edge");

    BoxFilter box(1.0f);
    require(close(box.getSize(), 1.0f), "box filter size");
    require(close(box.get(100.0f, -100.0f), 1.0f), "box filter constant");

    HilbertBucketOrder order;
    std::vector<int> seq22 = order.getBucketSequence(2, 2);
    std::vector<int> expected22{0, 0, 0, 1, 1, 1, 1, 0};
    require(seq22 == expected22, "hilbert 2x2 sequence");

    std::vector<int> seq32 = order.getBucketSequence(3, 2);
    std::vector<int> expected32{0, 0, 1, 0, 1, 1, 0, 1, 2, 1, 2, 0};
    require(seq32 == expected32, "hilbert 3x2 clipped sequence");

    auto factoryFilter = org::sunflow::core::filter::FilterFactory::get("triangle");
    require(factoryFilter && close(factoryFilter->getSize(), 2.0f), "filter factory triangle");
    auto factoryBox = org::sunflow::core::filter::FilterFactory::get("box");
    require(factoryBox && close(factoryBox->getSize(), 1.0f), "filter factory box");

    auto factoryOrder = org::sunflow::core::bucket::BucketOrderFactory::create("hilbert");
    require(factoryOrder->getBucketSequence(2, 2) == expected22, "bucket factory hilbert");
    auto reverseOrder = org::sunflow::core::bucket::BucketOrderFactory::create("reverse hilbert");
    std::vector<int> expectedReverse22{1, 0, 1, 1, 0, 1, 0, 0};
    require(reverseOrder->getBucketSequence(2, 2) == expectedReverse22, "bucket factory reverse hilbert");
    require(org::sunflow::core::bucket::BucketOrderFactory::create("unknown")->getBucketSequence(2, 2) == expected22,
            "bucket factory fallback");

    return 0;
}
