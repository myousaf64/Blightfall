#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Square image with interleaved float channels. All values start at 0.
class Image {
public:
    static constexpr int kMaxSize = 8192;

    // Throws std::invalid_argument if size is not 1 to 8192 or channels is not 1 to 4.
    Image(int size, int channels);

    int size() const { return size_; }
    int channels() const { return channels_; }

    // There is no bounds check. x and y are 0 to size - 1. c is 0 to channels - 1.
    float& at(int x, int y, int c) { return data_[index(x, y, c)]; }
    float at(int x, int y, int c) const { return data_[index(x, y, c)]; }

    const std::vector<float>& data() const { return data_; }

private:
    std::size_t index(int x, int y, int c) const {
        const std::size_t pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(size_) +
                                  static_cast<std::size_t>(x);
        return pixel * static_cast<std::size_t>(channels_) + static_cast<std::size_t>(c);
    }

    int size_;
    int channels_;
    std::vector<float> data_;
};

// Clamps to 0..1 and rounds to 0..255. NaN gives 0.
std::uint8_t to_byte(float value);

// Writes an 8-bit PNG. Returns false if the file cannot be opened or written.
[[nodiscard]] bool write_png(const Image& image, const std::string& path);
