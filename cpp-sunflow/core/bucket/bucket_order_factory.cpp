#include "bucket_order_factory.hpp"

#include "hilbert_bucket_order.hpp"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <vector>

namespace org { namespace sunflow { namespace core { namespace bucket {

namespace {

class InvertedBucketOrder final : public BucketOrder {
public:
    explicit InvertedBucketOrder(std::shared_ptr<BucketOrder> order)
        : order_(std::move(order)) {}

    std::vector<int> getBucketSequence(int nbw, int nbh) const override {
        std::vector<int> coords = order_->getBucketSequence(nbw, nbh);
        int n = nbw * nbh;
        for (int i = 0; i < n / 2; ++i) {
            int src = 2 * i;
            int dst = 2 * (n - 1 - i);
            std::swap(coords[static_cast<std::size_t>(src)], coords[static_cast<std::size_t>(dst)]);
            std::swap(coords[static_cast<std::size_t>(src + 1)], coords[static_cast<std::size_t>(dst + 1)]);
        }
        return coords;
    }

private:
    std::shared_ptr<BucketOrder> order_;
};

}  // namespace

namespace BucketOrderFactory {

std::shared_ptr<BucketOrder> create(const std::string& input) {
    bool flip = false;
    std::string order = input;
    if (order.rfind("inverse", 0) == 0 ||
        order.rfind("invert", 0) == 0 ||
        order.rfind("reverse", 0) == 0) {
        std::istringstream in(order);
        std::string token0;
        std::string token1;
        if ((in >> token0 >> token1) && !(in >> token0)) {
            order = token1;
            flip = true;
        }
    }

    std::shared_ptr<BucketOrder> out;
    if (order == "hilbert") {
        out = std::make_shared<HilbertBucketOrder>();
    }

    if (!out) {
        std::cerr << "Unrecognized bucket ordering: \"" << order << "\" - using hilbert\n";
        out = std::make_shared<HilbertBucketOrder>();
    }
    if (flip) {
        out = std::make_shared<InvertedBucketOrder>(out);
    }
    return out;
}

}  // namespace BucketOrderFactory

}}}}  // namespace org::sunflow::core::bucket
