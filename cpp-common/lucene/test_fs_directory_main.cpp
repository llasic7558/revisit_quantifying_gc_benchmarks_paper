#include "store/IOContext.hpp"
#include "store/NIOFSDirectory.hpp"
#include "store/IndexInput.hpp"
#include "store/IndexOutput.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace lucene::store;

static fs::path make_scratch_dir() {
  fs::path base = fs::temp_directory_path() / "test_fs_directory_main";
  fs::remove_all(base);
  fs::create_directories(base);
  return base;
}

static void test_write_read_roundtrip() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  {
    auto out = dir->createOutput("hello.dat", IOContext::DEFAULT_CTX());
    for (int i = 0; i < 1000; i++) out->writeInt(i);
    out->close();
  }

  {
    auto in = dir->openInput("hello.dat", IOContext::DEFAULT_CTX());
    assert(in->length() == 4000);
    for (int i = 0; i < 1000; i++) assert(in->readInt() == i);
    in->close();
  }

  dir->close();
  fs::remove_all(path);
}

static void test_list_files() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  for (const char* n : {"a.dat", "b.dat", "c.dat"}) {
    auto out = dir->createOutput(n, IOContext::DEFAULT_CTX());
    out->writeByte(0x42);
    out->close();
  }

  auto files = dir->listAll();
  std::set<std::string> got(files.begin(), files.end());
  assert(got == std::set<std::string>({"a.dat", "b.dat", "c.dat"}));

  dir->close();
  fs::remove_all(path);
}

static void test_file_length_and_delete() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  auto out = dir->createOutput("x.dat", IOContext::DEFAULT_CTX());
  for (int i = 0; i < 100; i++) out->writeByte(0xAB);
  out->close();

  assert(dir->fileLength("x.dat") == 100);
  dir->deleteFile("x.dat");

  auto files = dir->listAll();
  for (const auto& f : files) assert(f != "x.dat");

  dir->close();
  fs::remove_all(path);
}

static void test_rename() {
  auto path = make_scratch_dir();
  auto dir = std::make_shared<NIOFSDirectory>(path.string());

  auto out = dir->createOutput("old.dat", IOContext::DEFAULT_CTX());
  out->writeInt(static_cast<int32_t>(0xDEADBEEF));
  out->close();

  dir->rename("old.dat", "new.dat");

  auto in = dir->openInput("new.dat", IOContext::DEFAULT_CTX());
  assert(in->readInt() == static_cast<int32_t>(0xDEADBEEF));
  in->close();

  dir->close();
  fs::remove_all(path);
}

int main() {
  test_write_read_roundtrip();
  test_list_files();
  test_file_length_and_delete();
  test_rename();
  std::printf("test_fs_directory_main: all 4 tests passed\n");
  return 0;
}
