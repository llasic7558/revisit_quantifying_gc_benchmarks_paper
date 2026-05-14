#include "BytesRef.hpp"
#include "util/BytesRefHash.hpp"
#include "util/ByteBlockPool.hpp"

#include <cassert>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <memory>

using namespace lucene;
using namespace lucene::util;

static BytesRef make_ref(const std::string& s) {
  BytesRef r;
  r.bytes.assign(s.begin(), s.end());
  r.offset = 0;
  r.length = static_cast<int>(s.size());
  return r;
}

static void test_basic_add_find() {
  auto alloc = std::make_shared<ByteBlockPool::DirectAllocator>();
  auto pool = std::make_shared<ByteBlockPool>(alloc);
  pool->nextBuffer();
  BytesRefHash hash(pool);

  auto r1 = make_ref("hello");
  auto r2 = make_ref("world");
  auto r3 = make_ref("hello");

  int id1 = hash.add(r1);
  int id2 = hash.add(r2);
  int id3 = hash.add(r3);

  assert(id1 >= 0);
  assert(id2 >= 0);
  assert(id2 != id1);
  assert(id3 == -id1 - 1);

  assert(hash.find(r1) == id1);
  assert(hash.find(r2) == id2);
  assert(hash.find(make_ref("missing")) == -1);
}

static void test_10k_unique_terms() {
  auto alloc = std::make_shared<ByteBlockPool::DirectAllocator>();
  auto pool = std::make_shared<ByteBlockPool>(alloc);
  pool->nextBuffer();
  BytesRefHash hash(pool);

  std::mt19937 rng(1234);
  std::uniform_int_distribution<int> len_dist(4, 40);
  std::uniform_int_distribution<int> byte_dist(0, 255);

  std::vector<std::string> terms;
  std::set<std::string> seen;
  while (terms.size() < 10000) {
    std::string t;
    int L = len_dist(rng);
    for (int i = 0; i < L; i++) t.push_back(static_cast<char>(byte_dist(rng)));
    if (seen.insert(t).second) terms.push_back(t);
  }

  std::vector<int> ids;
  for (auto& t : terms) {
    auto r = make_ref(t);
    int id = hash.add(r);
    assert(id >= 0);
    ids.push_back(id);
  }

  for (size_t i = 0; i < terms.size(); i++) {
    auto r = make_ref(terms[i]);
    int id = hash.find(r);
    assert(id == ids[i]);
  }

  for (size_t i = 0; i < terms.size(); i++) {
    auto r = make_ref(terms[i]);
    int id = hash.add(r);
    assert(id == -ids[i] - 1);
  }

  assert(hash.size() == 10000);
}

int main() {
  test_basic_add_find();
  test_10k_unique_terms();
  std::printf("test_bytes_ref_hash_main: all 2 tests passed\n");
  return 0;
}
