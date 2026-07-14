#ifndef CPP_SUNFLOW_CORE_BUCKET_BUCKET_ORDER_FACTORY_HPP
#define CPP_SUNFLOW_CORE_BUCKET_BUCKET_ORDER_FACTORY_HPP

#include "../bucket_order.hpp"

#include <memory>
#include <string>

namespace org { namespace sunflow { namespace core { namespace bucket { namespace BucketOrderFactory {

std::shared_ptr<BucketOrder> create(const std::string& order);

}}}}}  // namespace org::sunflow::core::bucket::BucketOrderFactory

#endif
