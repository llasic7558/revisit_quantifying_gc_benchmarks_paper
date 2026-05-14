#include "DirectoryReader.hpp"
#include "PostingsEnum.hpp"
#include "Term.hpp"
#include <cassert>
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <fixture-dir>\n", argv[0]);
    return 2;
  }
  auto reader = cpplusearch::DirectoryReader::open(argv[1]);

  // multi_segment fixture has 20 docs / 4 segments.
  assert(reader->numDocs() == 20);
  assert(reader->leaves().size() == 4);
  assert(reader->docBases().size() == 4);
  assert(reader->docBases()[0] == 0);

  // Last segment's last doc should land at global doc 19.
  int lastBase = reader->docBases().back();
  int lastSize = reader->leaves().back()->maxDoc();
  assert(lastBase + lastSize == 20);

  // path field is stored on each doc.
  auto p0  = reader->storedField(0,  "path");
  auto p19 = reader->storedField(19, "path");
  assert(p0.has_value());
  assert(p19.has_value());

  std::printf("test_directory_reader_main: 7 tests passed\n");
  return 0;
}
