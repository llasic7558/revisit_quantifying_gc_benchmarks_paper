#include "MonotonicBlockPackedWriter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "DirectWriter.hpp"

namespace lucene::util::packed {

MonotonicBlockPackedWriter::MonotonicBlockPackedWriter(lucene::store::DataOutput* out,
                                                       int blockSize)
    : out_(out), blockSize_(blockSize) {
  values_.reserve(static_cast<size_t>(blockSize));
}

void MonotonicBlockPackedWriter::add(int64_t v) {
  values_.push_back(v);
  totalCount_++;
  if (static_cast<int>(values_.size()) == blockSize_) flush();
}

void MonotonicBlockPackedWriter::finish() {
  if (!values_.empty()) flush();
}

void MonotonicBlockPackedWriter::flush() {
  int n = static_cast<int>(values_.size());
  int64_t minv = values_[0];
  for (int i = 1; i < n; i++) minv = std::min(minv, values_[i]);
  float avg = (n == 1) ? 0.0f
                       : static_cast<float>(values_[n - 1] - values_[0]) /
                             static_cast<float>(n - 1);
  int64_t maxRes = 0;
  for (int i = 0; i < n; i++) {
    int64_t expected = minv + static_cast<int64_t>(avg * static_cast<float>(i));
    int64_t res = values_[i] - expected;
    int64_t absRes = res < 0 ? -res : res;
    if (absRes > maxRes) maxRes = absRes;
  }
  int bpv = 0;
  if (maxRes > 0) bpv = DirectWriter::roundBits(DirectWriter::bitsRequired(maxRes * 2 + 1));

  out_->writeZLong(minv);
  uint32_t avgBits;
  std::memcpy(&avgBits, &avg, sizeof(uint32_t));
  out_->writeInt(static_cast<int32_t>(avgBits));
  out_->writeVInt(bpv);
  if (bpv > 0) {
    DirectWriter dw(out_, n, bpv);
    for (int i = 0; i < n; i++) {
      int64_t expected = minv + static_cast<int64_t>(avg * static_cast<float>(i));
      int64_t res = values_[i] - expected;
      // offset to unsigned: store (res + maxRes)
      dw.add(res + maxRes);
    }
    dw.finish();
  }
  values_.clear();
}

}  // namespace lucene::util::packed
