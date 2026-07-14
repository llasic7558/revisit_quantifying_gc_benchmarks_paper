#ifndef CPP_SUNFLOW_CORE_DISPLAY_FILE_DISPLAY_HPP
#define CPP_SUNFLOW_CORE_DISPLAY_FILE_DISPLAY_HPP

#include "../display.hpp"
#include "../../image/bitmap.hpp"

#include <memory>
#include <string>
#include <vector>

namespace org { namespace sunflow { namespace core { namespace display {

class FileDisplay final : public Display {
public:
    explicit FileDisplay(bool saveImage);
    explicit FileDisplay(std::string filename);

    void imageBegin(int width, int height, int bucketSize) override;
    void imagePrepare(int x, int y, int width, int height, int id) override;
    void imageUpdate(int x, int y, int width, int height,
                     const std::vector<image::Color>& data,
                     const std::vector<float>& alpha) override;
    void imageFill(int x, int y, int width, int height,
                   const image::Color& c,
                   float alpha) override;
    void imageEnd() override;

    const image::Bitmap* bitmap() const;
    bool saved() const;

private:
    std::unique_ptr<image::Bitmap> bitmap_;
    std::string filename_;
    bool saveImage_;
    bool saved_;
};

}}}}  // namespace org::sunflow::core::display

#endif
