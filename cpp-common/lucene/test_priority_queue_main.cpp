#include "PriorityQueue.hpp"
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

// Concrete IntMinQueue: lowest int floats to top.
class IntMinQueue : public lucene::PriorityQueue<int> {
public:
    explicit IntMinQueue(int maxSize) : lucene::PriorityQueue<int>(maxSize) {}
protected:
    bool lessThan(const int& a, const int& b) const override { return a < b; }
};

int main() {
    IntMinQueue q(5);
    CHECK(q.size() == 0);

    // add under capacity
    q.add(3);
    q.add(1);
    q.add(4);
    q.add(1);
    q.add(5);
    CHECK(q.size() == 5);
    CHECK(q.top() == 1);  // smallest

    // pop drains in ascending order
    CHECK(q.pop() == 1);
    CHECK(q.pop() == 1);
    CHECK(q.pop() == 3);
    CHECK(q.pop() == 4);
    CHECK(q.pop() == 5);
    CHECK(q.size() == 0);

    // insertWithOverflow: when full, evict the smallest (because we're min-heap on "lessThan=a<b",
    // so the TOP is the smallest — insertWithOverflow replaces the top with the new element
    // if the new element is larger, returning the evicted smaller element).
    IntMinQueue q2(3);
    q2.add(5);
    q2.add(3);
    q2.add(7);  // heap now has {3, 5, 7}; top is 3
    int evicted = q2.insertWithOverflow(4);
    CHECK(evicted == 3);  // 4 > 3, so 3 is evicted and 4 takes its place
    CHECK(q2.size() == 3);
    CHECK(q2.top() == 4);

    evicted = q2.insertWithOverflow(2);
    CHECK(evicted == 2);  // 2 is not > top(4), so 2 itself is evicted
    CHECK(q2.top() == 4);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
