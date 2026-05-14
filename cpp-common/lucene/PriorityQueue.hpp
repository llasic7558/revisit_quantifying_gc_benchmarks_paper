#ifndef CPP_COMMON_LUCENE_PRIORITY_QUEUE_HPP
#define CPP_COMMON_LUCENE_PRIORITY_QUEUE_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/PriorityQueue.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <vector>

namespace lucene {

template <typename T>
class PriorityQueue {
public:
    explicit PriorityQueue(int maxSize)
        : heap_(static_cast<std::size_t>(maxSize) + 1, T{}),
          size_(0), maxSize_(maxSize) {}
    virtual ~PriorityQueue() = default;

    int size() const { return size_; }

    T top() const {
        return size_ > 0 ? heap_[1] : T{};
    }

    T pop() {
        if (size_ == 0) return T{};
        T result = heap_[1];
        heap_[1] = heap_[static_cast<std::size_t>(size_)];
        heap_[static_cast<std::size_t>(size_)] = T{};
        size_--;
        downHeap(1);
        return result;
    }

    T add(const T& element) {
        size_++;
        heap_[static_cast<std::size_t>(size_)] = element;
        upHeap(size_);
        return heap_[1];
    }

    T insertWithOverflow(const T& element) {
        if (size_ < maxSize_) {
            add(element);
            return T{};
        }
        // Full — if new element "beats" current top (i.e. top.lessThan(element)),
        // replace top. Otherwise return element itself as evicted.
        if (size_ > 0 && lessThan(heap_[1], element)) {
            T evicted = heap_[1];
            heap_[1] = element;
            downHeap(1);
            return evicted;
        }
        return element;
    }

    void clear() {
        for (std::size_t i = 0; i <= static_cast<std::size_t>(size_); i++) {
            heap_[i] = T{};
        }
        size_ = 0;
    }

protected:
    virtual bool lessThan(const T& a, const T& b) const = 0;

    std::vector<T> heap_;
    int size_;
    int maxSize_;

    void downHeap(int i) {
        T node = heap_[static_cast<std::size_t>(i)];
        int j = i * 2;
        int k = j + 1;
        if (k <= size_ && lessThan(heap_[static_cast<std::size_t>(k)],
                                   heap_[static_cast<std::size_t>(j)])) {
            j = k;
        }
        while (j <= size_ && lessThan(heap_[static_cast<std::size_t>(j)], node)) {
            heap_[static_cast<std::size_t>(i)] = heap_[static_cast<std::size_t>(j)];
            i = j;
            j = i * 2;
            k = j + 1;
            if (k <= size_ && lessThan(heap_[static_cast<std::size_t>(k)],
                                       heap_[static_cast<std::size_t>(j)])) {
                j = k;
            }
        }
        heap_[static_cast<std::size_t>(i)] = node;
    }

    void upHeap(int i) {
        T node = heap_[static_cast<std::size_t>(i)];
        int j = i >> 1;
        while (j > 0 && lessThan(node, heap_[static_cast<std::size_t>(j)])) {
            heap_[static_cast<std::size_t>(i)] = heap_[static_cast<std::size_t>(j)];
            i = j;
            j = j >> 1;
        }
        heap_[static_cast<std::size_t>(i)] = node;
    }
};

}  // namespace lucene

#endif
