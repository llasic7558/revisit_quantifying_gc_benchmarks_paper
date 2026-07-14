#ifndef CPP_SUNFLOW_CORE_BUCKET_HILBERT_BUCKET_ORDER_HPP
#define CPP_SUNFLOW_CORE_BUCKET_HILBERT_BUCKET_ORDER_HPP

#include "../bucket_order.hpp"

namespace org { namespace sunflow { namespace core { namespace bucket {

class HilbertBucketOrder final : public BucketOrder {
public:
    std::vector<int> getBucketSequence(int nbw, int nbh) const override;
};

}}}}  // namespace org::sunflow::core::bucket

#endif
