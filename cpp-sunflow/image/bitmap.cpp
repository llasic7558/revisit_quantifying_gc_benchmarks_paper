#include "bitmap.hpp"

#include "rgb_space.hpp"

#include <array>
#include <fstream>
#include <zlib.h>

namespace org { namespace sunflow { namespace image {

namespace {

void writeU32(std::ostream& out, std::uint32_t value) {
    out.put(static_cast<char>((value >> 24) & 0xFFU));
    out.put(static_cast<char>((value >> 16) & 0xFFU));
    out.put(static_cast<char>((value >> 8) & 0xFFU));
    out.put(static_cast<char>(value & 0xFFU));
}

bool writeChunk(std::ostream& out, const char type[4], const std::vector<unsigned char>& data) {
    writeU32(out, static_cast<std::uint32_t>(data.size()));
    out.write(type, 4);
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef*>(type), 4);
    if (!data.empty()) {
        crc = crc32(crc, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size()));
    }
    writeU32(out, static_cast<std::uint32_t>(crc));
    return static_cast<bool>(out);
}

}  // namespace

Bitmap::Bitmap(int width, int height, bool isHDR)
    : width_(width), height_(height), isHDR_(isHDR),
      pixels_(width > 0 && height > 0 ? static_cast<std::size_t>(width * height) : 0U, 0U) {}

void Bitmap::setPixel(int x, int y, const Color& c) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return;
    }

    Color stored(c);
    std::uint32_t encoded = isHDR_ ?
        static_cast<std::uint32_t>(stored.toRGBE()) :
        static_cast<std::uint32_t>(stored.toNonLinear().toRGB());
    pixels_[static_cast<std::size_t>(y * width_ + x)] = encoded;
}

Color Bitmap::getPixel(int x, int y) const {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return *Color::BLACK;
    }

    std::uint32_t encoded = pixels_[static_cast<std::size_t>(y * width_ + x)];
    if (isHDR_) {
        return Color().setRGBE(static_cast<int>(encoded));
    }
    return Color(static_cast<int>(encoded));
}

int Bitmap::getWidth() const {
    return width_;
}

int Bitmap::getHeight() const {
    return height_;
}

bool Bitmap::isHDR() const {
    return isHDR_;
}

const std::vector<std::uint32_t>& Bitmap::pixels() const {
    return pixels_;
}

std::vector<std::uint32_t> Bitmap::argbPixels() const {
    std::vector<std::uint32_t> out;
    out.reserve(pixels_.size());
    for (std::uint32_t pixel : pixels_) {
        if (isHDR_) {
            out.push_back(0xFF000000U | static_cast<std::uint32_t>(Color().setRGBE(static_cast<int>(pixel)).toRGB()));
        } else {
            out.push_back(0xFF000000U | (pixel & 0x00FFFFFFU));
        }
    }
    return out;
}

bool Bitmap::save(const std::string& filename) const {
    if (filename.size() >= 4 && filename.compare(filename.size() - 4, 4, ".hdr") == 0) {
        return saveHDR(filename);
    }
    if (filename.size() >= 4 && filename.compare(filename.size() - 4, 4, ".png") == 0) {
        return savePNG(filename);
    }
    if (filename.size() >= 4 && filename.compare(filename.size() - 4, 4, ".tga") == 0) {
        return saveTGA(filename);
    }
    return false;
}

bool Bitmap::saveHDR(const std::string& filename) const {
    std::ofstream out(filename, std::ios::binary);
    if (!out) {
        return false;
    }

    out << "#?RGBE\n";
    out << "FORMAT=32-bit_rle_rgbe\n\n";
    out << "-Y " << height_ << " +X " << width_ << "\n";
    for (int y = height_ - 1; y >= 0; --y) {
        for (int x = 0; x < width_; ++x) {
            std::uint32_t rgbe = pixels_[static_cast<std::size_t>(y * width_ + x)];
            if (!isHDR_) {
                rgbe = static_cast<std::uint32_t>(Color(static_cast<int>(rgbe)).toRGBE());
            }
            out.put(static_cast<char>((rgbe >> 24) & 0xFFU));
            out.put(static_cast<char>((rgbe >> 16) & 0xFFU));
            out.put(static_cast<char>((rgbe >> 8) & 0xFFU));
            out.put(static_cast<char>(rgbe & 0xFFU));
        }
    }
    return static_cast<bool>(out);
}

bool Bitmap::savePNG(const std::string& filename) const {
    if (width_ <= 0 || height_ <= 0) {
        return false;
    }

    std::ofstream out(filename, std::ios::binary);
    if (!out) {
        return false;
    }

    const std::array<unsigned char, 8> signature = {{137, 80, 78, 71, 13, 10, 26, 10}};
    out.write(reinterpret_cast<const char*>(signature.data()), static_cast<std::streamsize>(signature.size()));

    std::vector<unsigned char> ihdr(13, 0);
    ihdr[0] = static_cast<unsigned char>((width_ >> 24) & 0xFF);
    ihdr[1] = static_cast<unsigned char>((width_ >> 16) & 0xFF);
    ihdr[2] = static_cast<unsigned char>((width_ >> 8) & 0xFF);
    ihdr[3] = static_cast<unsigned char>(width_ & 0xFF);
    ihdr[4] = static_cast<unsigned char>((height_ >> 24) & 0xFF);
    ihdr[5] = static_cast<unsigned char>((height_ >> 16) & 0xFF);
    ihdr[6] = static_cast<unsigned char>((height_ >> 8) & 0xFF);
    ihdr[7] = static_cast<unsigned char>(height_ & 0xFF);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    if (!writeChunk(out, "IHDR", ihdr)) {
        return false;
    }

    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>((width_ * 3 + 1) * height_));
    for (int y = 0; y < height_; ++y) {
        raw.push_back(0);
        for (int x = 0; x < width_; ++x) {
            std::uint32_t pix = pixels_[static_cast<std::size_t>(y * width_ + x)];
            if (isHDR_) {
                pix = static_cast<std::uint32_t>(Color().setRGBE(static_cast<int>(pix)).toRGB());
            }
            raw.push_back(static_cast<unsigned char>((pix >> 16) & 0xFFU));
            raw.push_back(static_cast<unsigned char>((pix >> 8) & 0xFFU));
            raw.push_back(static_cast<unsigned char>(pix & 0xFFU));
        }
    }

    uLongf compressedSize = compressBound(static_cast<uLong>(raw.size()));
    std::vector<unsigned char> compressed(static_cast<std::size_t>(compressedSize));
    int status = compress2(compressed.data(), &compressedSize,
                           reinterpret_cast<const Bytef*>(raw.data()),
                           static_cast<uLong>(raw.size()), Z_BEST_SPEED);
    if (status != Z_OK) {
        return false;
    }
    compressed.resize(static_cast<std::size_t>(compressedSize));
    if (!writeChunk(out, "IDAT", compressed)) {
        return false;
    }

    std::vector<unsigned char> empty;
    return writeChunk(out, "IEND", empty);
}

bool Bitmap::saveTGA(const std::string& filename) const {
    std::ofstream out(filename, std::ios::binary);
    if (!out) {
        return false;
    }

    const unsigned char header[12] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
    out.put(static_cast<char>(width_ & 0xFF));
    out.put(static_cast<char>((width_ >> 8) & 0xFF));
    out.put(static_cast<char>(height_ & 0xFF));
    out.put(static_cast<char>((height_ >> 8) & 0xFF));
    out.put(32);
    out.put(0);

    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            std::uint32_t pix = pixels_[static_cast<std::size_t>(y * width_ + x)];
            if (isHDR_) {
                pix = static_cast<std::uint32_t>(Color().setRGBE(static_cast<int>(pix)).toRGB());
            }
            out.put(static_cast<char>(pix & 0xFFU));
            out.put(static_cast<char>((pix >> 8) & 0xFFU));
            out.put(static_cast<char>((pix >> 16) & 0xFFU));
            out.put(static_cast<char>(0xFF));
        }
    }
    return static_cast<bool>(out);
}

}}}  // namespace org::sunflow::image
