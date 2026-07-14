#ifndef CPP_SUNFLOW_CORE_BUCKET_ORDER_HPP
#define CPP_SUNFLOW_CORE_BUCKET_ORDER_HPP

#include <vector>

namespace org { namespace sunflow { namespace core {

class BucketOrder {
public:
    virtual ~BucketOrder() = default;
    virtual std::vector<int> getBucketSequence(int nbw, int nbh) const = 0;
};

}}}  // namespace org::sunflow::core

#endif
