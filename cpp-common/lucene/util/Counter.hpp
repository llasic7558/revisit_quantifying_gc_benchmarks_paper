#pragma once

#include <cstdint>
#include <memory>

namespace lucene::util {

/**
 * Simple RAM-usage counter.
 * Mirrors org.apache.lucene.util.Counter — single-threaded variant
 * (no AtomicLong; Phase 5 is single-threaded).
 */
class Counter {
 public:
  Counter() : value_(0) {}

  void addAndGet(int64_t delta) { value_ += delta; }
  int64_t get() const { return value_; }

  static std::shared_ptr<Counter> newCounter() {
    return std::make_shared<Counter>();
  }

 private:
  int64_t value_;
};

}  // namespace lucene::util
