#include "benchmark_validation.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <zlib.h>

namespace org { namespace sunflow { namespace benchmark {

namespace {

std::uint32_t readU32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint16_t readU16LE(const unsigned char* p) {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(p[1] << 8);
}

std::uint32_t readU32LE(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

int bytesPerPixel(int colorType) {
    switch (colorType) {
        case 0: return 1;
        case 2: return 3;
        case 6: return 4;
        default: return 0;
    }
}

unsigned char paeth(unsigned char a, unsigned char b, unsigned char c) {
    int p = static_cast<int>(a) + static_cast<int>(b) - static_cast<int>(c);
    int pa = std::abs(p - static_cast<int>(a));
    int pb = std::abs(p - static_cast<int>(b));
    int pc = std::abs(p - static_cast<int>(c));
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

bool inflateZlib(const std::vector<unsigned char>& compressed,
                 std::vector<unsigned char>& raw) {
    z_stream stream{};
    if (inflateInit(&stream) != Z_OK) {
        return false;
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed.data()));
    stream.avail_in = static_cast<uInt>(compressed.size());
    stream.next_out = reinterpret_cast<Bytef*>(raw.data());
    stream.avail_out = static_cast<uInt>(raw.size());
    int status = inflate(&stream, Z_FINISH);
    bool ok = status == Z_STREAM_END && stream.total_out == raw.size();
    inflateEnd(&stream);
    return ok;
}

bool inflateRaw(const unsigned char* compressed,
                std::size_t compressedSize,
                std::vector<unsigned char>& raw) {
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return false;
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed));
    stream.avail_in = static_cast<uInt>(compressedSize);
    stream.next_out = reinterpret_cast<Bytef*>(raw.data());
    stream.avail_out = static_cast<uInt>(raw.size());
    int status = inflate(&stream, Z_FINISH);
    bool ok = status == Z_STREAM_END && stream.total_out == raw.size();
    inflateEnd(&stream);
    return ok;
}

ImageData parse_png_argb(const std::vector<unsigned char>& file) {
    ImageData image;
    const std::array<unsigned char, 8> signature = {{137, 80, 78, 71, 13, 10, 26, 10}};
    if (file.size() < signature.size() ||
        !std::equal(signature.begin(), signature.end(), file.begin())) {
        return image;
    }

    int colorType = -1;
    int bitDepth = 0;
    int interlace = 0;
    std::vector<unsigned char> idat;
    std::size_t pos = signature.size();
    while (pos + 12 <= file.size()) {
        std::uint32_t length = readU32(&file[pos]);
        pos += 4;
        if (pos + 4 + length + 4 > file.size()) {
            return ImageData();
        }
        const unsigned char* type = &file[pos];
        pos += 4;
        const unsigned char* data = &file[pos];
        pos += length;
        pos += 4;

        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (length != 13) {
                return ImageData();
            }
            image.width = static_cast<int>(readU32(data));
            image.height = static_cast<int>(readU32(data + 4));
            bitDepth = data[8];
            colorType = data[9];
            interlace = data[12];
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), data, data + length);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
    }

    int bpp = bytesPerPixel(colorType);
    if (image.width <= 0 || image.height <= 0 || bitDepth != 8 ||
        interlace != 0 || bpp == 0 || idat.empty()) {
        return ImageData();
    }
    if (image.width > std::numeric_limits<int>::max() / bpp) {
        return ImageData();
    }
    int rowBytes = image.width * bpp;
    std::size_t rawSize = static_cast<std::size_t>(rowBytes + 1) *
                          static_cast<std::size_t>(image.height);
    std::vector<unsigned char> raw(rawSize);
    if (!inflateZlib(idat, raw)) {
        return ImageData();
    }

    std::vector<unsigned char> pixels(static_cast<std::size_t>(rowBytes) *
                                      static_cast<std::size_t>(image.height));
    std::vector<unsigned char> prior(static_cast<std::size_t>(rowBytes), 0);
    std::size_t rawPos = 0;
    std::size_t outPos = 0;
    for (int y = 0; y < image.height; ++y) {
        int filter = raw[rawPos++];
        for (int x = 0; x < rowBytes; ++x) {
            unsigned char value = raw[rawPos++];
            unsigned char left = x >= bpp ? pixels[outPos + static_cast<std::size_t>(x - bpp)] : 0;
            unsigned char up = prior[static_cast<std::size_t>(x)];
            unsigned char upLeft = x >= bpp ? prior[static_cast<std::size_t>(x - bpp)] : 0;
            switch (filter) {
                case 0:
                    break;
                case 1:
                    value = static_cast<unsigned char>(value + left);
                    break;
                case 2:
                    value = static_cast<unsigned char>(value + up);
                    break;
                case 3:
                    value = static_cast<unsigned char>(value + ((static_cast<int>(left) + static_cast<int>(up)) >> 1));
                    break;
                case 4:
                    value = static_cast<unsigned char>(value + paeth(left, up, upLeft));
                    break;
                default:
                    return ImageData();
            }
            pixels[outPos + static_cast<std::size_t>(x)] = value;
        }
        std::copy(pixels.begin() + static_cast<std::ptrdiff_t>(outPos),
                  pixels.begin() + static_cast<std::ptrdiff_t>(outPos + rowBytes),
                  prior.begin());
        outPos += static_cast<std::size_t>(rowBytes);
    }

    image.argb.reserve(static_cast<std::size_t>(image.width * image.height));
    for (int y = 0; y < image.height; ++y) {
        std::size_t row = static_cast<std::size_t>(y * rowBytes);
        for (int x = 0; x < image.width; ++x) {
            std::size_t p = row + static_cast<std::size_t>(x * bpp);
            unsigned char r = 0;
            unsigned char g = 0;
            unsigned char b = 0;
            unsigned char a = 0xFF;
            if (colorType == 0) {
                r = g = b = pixels[p];
            } else {
                r = pixels[p];
                g = pixels[p + 1];
                b = pixels[p + 2];
                if (colorType == 6) {
                    a = pixels[p + 3];
                }
            }
            image.argb.push_back((static_cast<std::uint32_t>(a) << 24) |
                                 (static_cast<std::uint32_t>(r) << 16) |
                                 (static_cast<std::uint32_t>(g) << 8) |
                                 static_cast<std::uint32_t>(b));
        }
    }
    return image;
}

void record_top_delta(std::array<PixelDelta, 5>& top,
                      int x,
                      int y,
                      int diff,
                      std::uint32_t validationRgb,
                      std::uint32_t referenceRgb) {
    if (diff <= 0) {
        return;
    }
    PixelDelta delta{x, y, diff, validationRgb & 0x00FFFFFFU, referenceRgb & 0x00FFFFFFU};
    for (std::size_t i = 0; i < top.size(); ++i) {
        if (diff <= top[i].diff) {
            continue;
        }
        for (std::size_t j = top.size() - 1; j > i; --j) {
            top[j] = top[j - 1];
        }
        top[i] = delta;
        return;
    }
}

}  // namespace

bool ImageData::valid() const {
    return width > 0 && height > 0 &&
           argb.size() == static_cast<std::size_t>(width * height);
}

ImageData load_png_argb(const std::string& filename) {
    std::ifstream in(filename, std::ios::binary);
    if (!in) {
        return ImageData();
    }
    std::vector<unsigned char> file((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    return parse_png_argb(file);
}

ImageData load_png_argb_from_zip_entry(const std::string& zip_filename,
                                       const std::string& entry_name) {
    std::ifstream in(zip_filename, std::ios::binary);
    if (!in) {
        return ImageData();
    }
    std::vector<unsigned char> zip((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    if (zip.size() < 22) {
        return ImageData();
    }

    std::size_t eocd = zip.size();
    std::size_t minSearch = zip.size() > (0xFFFFU + 22U) ? zip.size() - (0xFFFFU + 22U) : 0;
    for (std::size_t p = zip.size() - 22; p + 4 <= zip.size() && p >= minSearch; --p) {
        if (readU32LE(&zip[p]) == 0x06054b50U) {
            eocd = p;
            break;
        }
        if (p == 0) {
            break;
        }
    }
    if (eocd == zip.size() || eocd + 22 > zip.size()) {
        return ImageData();
    }

    std::uint16_t entries = readU16LE(&zip[eocd + 10]);
    std::uint32_t centralOffset = readU32LE(&zip[eocd + 16]);
    std::size_t pos = centralOffset;
    for (std::uint16_t i = 0; i < entries && pos + 46 <= zip.size(); ++i) {
        if (readU32LE(&zip[pos]) != 0x02014b50U) {
            return ImageData();
        }
        std::uint16_t method = readU16LE(&zip[pos + 10]);
        std::uint32_t compressedSize = readU32LE(&zip[pos + 20]);
        std::uint32_t uncompressedSize = readU32LE(&zip[pos + 24]);
        std::uint16_t nameLength = readU16LE(&zip[pos + 28]);
        std::uint16_t extraLength = readU16LE(&zip[pos + 30]);
        std::uint16_t commentLength = readU16LE(&zip[pos + 32]);
        std::uint32_t localOffset = readU32LE(&zip[pos + 42]);
        if (pos + 46U + nameLength + extraLength + commentLength > zip.size()) {
            return ImageData();
        }
        std::string name(reinterpret_cast<const char*>(&zip[pos + 46]), nameLength);
        if (name == entry_name) {
            if (localOffset + 30 > zip.size() ||
                readU32LE(&zip[localOffset]) != 0x04034b50U) {
                return ImageData();
            }
            std::uint16_t localNameLength = readU16LE(&zip[localOffset + 26]);
            std::uint16_t localExtraLength = readU16LE(&zip[localOffset + 28]);
            std::size_t dataOffset = static_cast<std::size_t>(localOffset) + 30U +
                                     localNameLength + localExtraLength;
            if (dataOffset + compressedSize > zip.size()) {
                return ImageData();
            }
            std::vector<unsigned char> bytes;
            if (method == 0) {
                bytes.assign(zip.begin() + static_cast<std::ptrdiff_t>(dataOffset),
                             zip.begin() + static_cast<std::ptrdiff_t>(dataOffset + compressedSize));
            } else if (method == 8) {
                bytes.resize(uncompressedSize);
                if (!inflateRaw(&zip[dataOffset], compressedSize, bytes)) {
                    return ImageData();
                }
            } else {
                return ImageData();
            }
            return parse_png_argb(bytes);
        }
        pos += 46U + nameLength + extraLength + commentLength;
    }
    return ImageData();
}

ValidationResult validate_rgb(const std::vector<std::uint32_t>& validation,
                              const std::vector<std::uint32_t>& reference,
                              int error_threshold,
                              int width,
                              int height) {
    ValidationResult result;
    if (validation.size() != reference.size()) {
        result.passed = false;
        result.diff = -1;
        return result;
    }

    bool haveDimensions = width > 0 &&
                          height > 0 &&
                          validation.size() == static_cast<std::size_t>(width * height);
    int halfWidth = haveDimensions ? width / 2 : 0;
    int halfHeight = haveDimensions ? height / 2 : 0;
    long long diff = 0;
    for (std::size_t i = 0; i < validation.size(); ++i) {
        std::uint32_t a = validation[i];
        std::uint32_t b = reference[i];
        int blueDiff = std::abs(static_cast<int>(a & 0xff) -
                                static_cast<int>(b & 0xff));
        int greenDiff = std::abs(static_cast<int>((a >> 8) & 0xff) -
                                 static_cast<int>((b >> 8) & 0xff));
        int redDiff = std::abs(static_cast<int>((a >> 16) & 0xff) -
                               static_cast<int>((b >> 16) & 0xff));
        result.signed_blue_diff += static_cast<int>(a & 0xff) - static_cast<int>(b & 0xff);
        result.signed_green_diff += static_cast<int>((a >> 8) & 0xff) - static_cast<int>((b >> 8) & 0xff);
        result.signed_red_diff += static_cast<int>((a >> 16) & 0xff) - static_cast<int>((b >> 16) & 0xff);
        int pixelDiff = blueDiff + greenDiff + redDiff;
        diff += pixelDiff;

        if (pixelDiff <= 0) {
            continue;
        }

        ++result.differing_pixels;
        if (pixelDiff > result.max_pixel_diff) {
            result.max_pixel_diff = pixelDiff;
            if (haveDimensions) {
                result.max_pixel_x = static_cast<int>(i % static_cast<std::size_t>(width));
                result.max_pixel_y = static_cast<int>(i / static_cast<std::size_t>(width));
            }
        }

        if (!haveDimensions) {
            continue;
        }

        int x = static_cast<int>(i % static_cast<std::size_t>(width));
        int y = static_cast<int>(i / static_cast<std::size_t>(width));
        if (result.min_diff_x < 0) {
            result.min_diff_x = result.max_diff_x = x;
            result.min_diff_y = result.max_diff_y = y;
        } else {
            result.min_diff_x = std::min(result.min_diff_x, x);
            result.min_diff_y = std::min(result.min_diff_y, y);
            result.max_diff_x = std::max(result.max_diff_x, x);
            result.max_diff_y = std::max(result.max_diff_y, y);
        }

        int region = (y < halfHeight ? 0 : 2) + (x < halfWidth ? 0 : 1);
        result.region_diff[static_cast<std::size_t>(region)] += pixelDiff;
        ++result.region_differing_pixels[static_cast<std::size_t>(region)];
        record_top_delta(result.largest_pixel_deltas, x, y, pixelDiff, a, b);
    }

    result.diff = diff;
    result.passed = diff <= error_threshold;
    return result;
}

std::vector<std::uint32_t> flip_rows_argb(const std::vector<std::uint32_t>& argb,
                                          int width,
                                          int height) {
    if (width <= 0 || height <= 0 ||
        argb.size() != static_cast<std::size_t>(width * height)) {
        return {};
    }

    std::vector<std::uint32_t> flipped(argb.size());
    std::size_t out = 0;
    for (int y = 0; y < height; ++y) {
        int source_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            flipped[out++] = argb[static_cast<std::size_t>(source_y * width + x)];
        }
    }
    return flipped;
}

}}}  // namespace org::sunflow::benchmark
