#include "file_display.hpp"

#include <utility>

namespace org { namespace sunflow { namespace core { namespace display {

FileDisplay::FileDisplay(bool saveImage)
    : bitmap_(nullptr), filename_(saveImage ? "output.png" : ""),
      saveImage_(saveImage), saved_(false) {}

FileDisplay::FileDisplay(std::string filename)
    : bitmap_(nullptr), filename_(filename.empty() ? "output.png" : std::move(filename)),
      saveImage_(true), saved_(false) {}

void FileDisplay::imageBegin(int width, int height, int bucketSize) {
    (void) bucketSize;
    bool hdr = saveImage_ && filename_.size() >= 4 &&
               filename_.compare(filename_.size() - 4, 4, ".hdr") == 0;
    if (!bitmap_ || bitmap_->getWidth() != width || bitmap_->getHeight() != height || bitmap_->isHDR() != hdr) {
        bitmap_ = std::make_unique<image::Bitmap>(width, height, hdr);
    }
}

void FileDisplay::imagePrepare(int x, int y, int width, int height, int id) {
    (void) x;
    (void) y;
    (void) width;
    (void) height;
    (void) id;
}

void FileDisplay::imageUpdate(int x, int y, int width, int height,
                              const std::vector<image::Color>& data,
                              const std::vector<float>& alpha) {
    if (!bitmap_ || data.size() != static_cast<std::size_t>(width * height) ||
        alpha.size() != data.size()) {
        return;
    }

    for (int j = 0, index = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i, ++index) {
            (void) alpha[static_cast<std::size_t>(index)];
            bitmap_->setPixel(x + i, bitmap_->getHeight() - 1 - (y + j),
                              data[static_cast<std::size_t>(index)]);
        }
    }
}

void FileDisplay::imageFill(int x, int y, int width, int height,
                            const image::Color& c,
                            float alpha) {
    if (!bitmap_) {
        return;
    }

    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            (void) alpha;
            bitmap_->setPixel(x + i, bitmap_->getHeight() - 1 - (y + j), c);
        }
    }
}

void FileDisplay::imageEnd() {
    saved_ = false;
    if (saveImage_ && bitmap_) {
        saved_ = bitmap_->save(filename_);
    }
}

const image::Bitmap* FileDisplay::bitmap() const {
    return bitmap_.get();
}

bool FileDisplay::saved() const {
    return saved_;
}

}}}}  // namespace org::sunflow::core::display
