#include "core/image.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

// Define this macro only in this file.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

static std::size_t value_count(int size, int channels) {
    if (size < 1 || size > Image::kMaxSize) {
        throw std::invalid_argument("image size must be 1 to 8192, got " + std::to_string(size));
    }
    if (channels < 1 || channels > 4) {
        throw std::invalid_argument("image channels must be 1 to 4, got " +
                                    std::to_string(channels));
    }
    const std::size_t side = static_cast<std::size_t>(size);
    return side * side * static_cast<std::size_t>(channels);
}

Image::Image(int size, int channels)
    : size_(size), channels_(channels), data_(value_count(size, channels)) {}

std::uint8_t to_byte(float value) {
    // NaN fails each comparison, so it gives 0 here.
    if (!(value > 0.0f)) {
        return 0;
    }
    if (value >= 1.0f) {
        return 255;
    }
    return static_cast<std::uint8_t>(value * 255.0f + 0.5f);
}

bool write_png(const Image& image, const std::string& path) {
    std::vector<std::uint8_t> bytes(image.data().size());
    std::transform(image.data().begin(), image.data().end(), bytes.begin(), to_byte);

    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    // stbi_write_png ignores fwrite and fclose errors, so this code checks them.
    const auto write = [](void* context, void* data, int size) {
        std::fwrite(data, 1, static_cast<std::size_t>(size), static_cast<std::FILE*>(context));
    };
    const int encoded = stbi_write_png_to_func(write, file, image.size(), image.size(),
                                               image.channels(), bytes.data(), 0);
    const bool written = encoded != 0 && std::ferror(file) == 0;
    const bool closed = std::fclose(file) == 0;
    return written && closed;
}
