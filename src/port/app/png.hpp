#pragma once
// A small PNG reader for the lookup textures of the CRT shaders (docs/shader-readers.md, Step 73), after the reader of
// the user's 8-bit port. 8-bit grey, grey with alpha, RGB, RGBA and palette images without interlacing, with a zlib
// decoder of its own (RFC 1950 and 1951; no library). Not a general PNG library: anything else is refused, and so is
// a file that is damaged (the compressed data's Adler-32 is checked).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pm::app {

enum class PngResult { kOk, kNotPng, kUnsupported, kDamaged };

struct PngImage {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba; // 4 bytes a pixel, the top row first
};

namespace png_detail {

constexpr int kMaxSide = 4096; // (the lookup textures are 1024 x 32)

// Inflate (RFC 1951): canonical Huffman codes decoded by counting, as zlib's puff.c does it.
class Inflate {
  public:
    Inflate(const std::uint8_t *in, std::size_t size, std::vector<std::uint8_t> &out, std::size_t limit)
        : in_(in), size_(size), out_(out), limit_(limit) {}

    // False when the stream is damaged or gives more than `limit` bytes.
    bool run() {
        bool last = false;
        while (!last) {
            last = bits(1) != 0;
            const unsigned type = bits(2);
            if (failed_) {
                return false;
            }
            const bool ok = type == 0 ? stored() : type == 1 ? fixed() : type == 2 ? dynamic() : false;
            if (!ok || failed_) {
                return false;
            }
        }
        return true;
    }
    std::size_t used() const { return at_; } // the bytes of the input the stream took

  private:
    static constexpr int kMaxBits = 15;
    static constexpr int kLengthCodes = 286, kDistanceCodes = 30, kFixedCodes = 288;
    struct Huffman {
        std::uint16_t count[kMaxBits + 1] = {};
        std::uint16_t symbol[kFixedCodes] = {};
    };

    unsigned bits(unsigned need) {
        std::uint32_t value = buffer_;
        while (held_ < need) {
            if (at_ >= size_) {
                failed_ = true;
                return 0;
            }
            value |= static_cast<std::uint32_t>(in_[at_++]) << held_;
            held_ += 8;
        }
        buffer_ = value >> need;
        held_ -= need;
        return value & ((1u << need) - 1u);
    }

    // The code of `n` symbols with these lengths. The number of unused codes: below 0 when there are too many.
    static int construct(Huffman &h, const std::uint8_t *lengths, int n) {
        h = Huffman();
        for (int s = 0; s < n; ++s) {
            ++h.count[lengths[s]];
        }
        if (h.count[0] == n) {
            return 0;
        }
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left = left * 2 - h.count[len];
            if (left < 0) {
                return left;
            }
        }
        int offset[kMaxBits + 1] = {};
        for (int len = 1; len < kMaxBits; ++len) {
            offset[len + 1] = offset[len] + h.count[len];
        }
        for (int s = 0; s < n; ++s) {
            if (lengths[s] != 0) {
                h.symbol[offset[lengths[s]]++] = static_cast<std::uint16_t>(s);
            }
        }
        return left;
    }

    int decode(const Huffman &h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= static_cast<int>(bits(1));
            if (failed_) {
                return -1;
            }
            const int count = h.count[len];
            if (code - first < count) {
                return h.symbol[index + (code - first)];
            }
            index += count;
            first = (first + count) * 2;
            code *= 2;
        }
        return -1;
    }

    bool stored() {
        buffer_ = 0;
        held_ = 0;
        if (size_ - at_ < 4) {
            return false;
        }
        const unsigned length = static_cast<unsigned>(in_[at_]) | static_cast<unsigned>(in_[at_ + 1]) << 8;
        const unsigned check = static_cast<unsigned>(in_[at_ + 2]) | static_cast<unsigned>(in_[at_ + 3]) << 8;
        at_ += 4;
        if (length != (~check & 0xFFFFu) || size_ - at_ < length || limit_ - out_.size() < length) {
            return false;
        }
        out_.insert(out_.end(), in_ + at_, in_ + at_ + length);
        at_ += length;
        return true;
    }

    bool codes(const Huffman &length_code, const Huffman &distance_code) {
        static const std::uint16_t lengths[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const std::uint8_t length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                      2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const std::uint16_t distances[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                                    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                                    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const std::uint8_t distance_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                                        6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int symbol = decode(length_code);
            if (symbol < 0) {
                return false;
            }
            if (symbol == 256) {
                return true;
            }
            if (symbol < 256) {
                if (out_.size() >= limit_) {
                    return false;
                }
                out_.push_back(static_cast<std::uint8_t>(symbol));
                continue;
            }
            symbol -= 257;
            if (symbol >= 29) {
                return false;
            }
            std::size_t length = lengths[symbol] + bits(length_extra[symbol]);
            const int d = decode(distance_code);
            if (d < 0 || d >= 30) {
                return false;
            }
            const std::size_t distance = distances[d] + bits(distance_extra[d]);
            if (failed_ || distance > out_.size() || limit_ - out_.size() < length) {
                return false;
            }
            while (length-- != 0) {
                const std::uint8_t byte = out_[out_.size() - distance];
                out_.push_back(byte);
            }
        }
    }

    bool fixed() {
        std::uint8_t lengths[kFixedCodes];
        for (int s = 0; s < kFixedCodes; ++s) {
            lengths[s] = s < 144 ? 8 : s < 256 ? 9 : s < 280 ? 7 : 8;
        }
        Huffman length_code, distance_code;
        construct(length_code, lengths, kFixedCodes);
        std::memset(lengths, 5, kDistanceCodes);
        construct(distance_code, lengths, kDistanceCodes);
        return codes(length_code, distance_code);
    }

    bool dynamic() {
        static const std::uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int n_length = static_cast<int>(bits(5)) + 257;
        const int n_distance = static_cast<int>(bits(5)) + 1;
        const int n_code = static_cast<int>(bits(4)) + 4;
        if (failed_ || n_length > kLengthCodes || n_distance > kDistanceCodes) {
            return false;
        }
        std::uint8_t lengths[kLengthCodes + kDistanceCodes] = {};
        for (int i = 0; i < n_code; ++i) {
            lengths[order[i]] = static_cast<std::uint8_t>(bits(3));
        }
        Huffman length_code, distance_code;
        if (construct(length_code, lengths, 19) != 0) {
            return false;
        }
        for (int i = 0; i < n_length + n_distance;) {
            const int symbol = decode(length_code);
            if (symbol < 0) {
                return false;
            }
            if (symbol < 16) {
                lengths[i++] = static_cast<std::uint8_t>(symbol);
                continue;
            }
            std::uint8_t value = 0;
            int repeat = 0;
            if (symbol == 16) {
                if (i == 0) {
                    return false;
                }
                value = lengths[i - 1];
                repeat = 3 + static_cast<int>(bits(2));
            } else if (symbol == 17) {
                repeat = 3 + static_cast<int>(bits(3));
            } else {
                repeat = 11 + static_cast<int>(bits(7));
            }
            if (failed_ || i + repeat > n_length + n_distance) {
                return false;
            }
            while (repeat-- != 0) {
                lengths[i++] = value;
            }
        }
        if (lengths[256] == 0) { // no code to end the block
            return false;
        }
        // an incomplete code is allowed only when it is a single code
        int left = construct(length_code, lengths, n_length);
        if (left < 0 || (left > 0 && n_length - length_code.count[0] != 1)) {
            return false;
        }
        left = construct(distance_code, lengths + n_length, n_distance);
        if (left < 0 || (left > 0 && n_distance - distance_code.count[0] != 1)) {
            return false;
        }
        return codes(length_code, distance_code);
    }

    const std::uint8_t *in_;
    std::size_t size_, at_ = 0;
    std::vector<std::uint8_t> &out_;
    std::size_t limit_;
    std::uint32_t buffer_ = 0;
    unsigned held_ = 0;
    bool failed_ = false;
};

inline std::uint32_t big_endian(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 |
           static_cast<std::uint32_t>(p[2]) << 8 | static_cast<std::uint32_t>(p[3]);
}

inline std::uint32_t adler32(const std::vector<std::uint8_t> &data) {
    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t byte : data) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    return b << 16 | a;
}

// A zlib stream (RFC 1950): the two header bytes, the deflate data, the Adler-32 of what comes out.
inline bool unzlib(const std::vector<std::uint8_t> &in, std::vector<std::uint8_t> &out, std::size_t limit) {
    out.clear();
    if (in.size() < 6 || (in[0] & 0x0F) != 8 || (in[1] & 0x20) != 0 || (in[0] * 256 + in[1]) % 31 != 0) {
        return false;
    }
    Inflate inflate(in.data() + 2, in.size() - 2, out, limit);
    if (!inflate.run() || in.size() - 2 - inflate.used() < 4) {
        return false;
    }
    return big_endian(in.data() + 2 + inflate.used()) == adler32(out);
}

inline int paeth(int left, int up, int corner) {
    const int p = left + up - corner;
    const int a = p > left ? p - left : left - p, b = p > up ? p - up : up - p,
              c = p > corner ? p - corner : corner - p;
    return a <= b && a <= c ? left : b <= c ? up : corner;
}

} // namespace png_detail

// Decodes a whole PNG file. `image` is changed only when the result is kOk.
inline PngResult decode_png(const std::uint8_t *data, std::size_t size, PngImage &image) {
    using png_detail::big_endian;
    static const std::uint8_t signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 8 || std::memcmp(data, signature, 8) != 0) {
        return PngResult::kNotPng;
    }
    std::uint32_t width = 0, height = 0;
    int depth = 0, type = -1, compression = 0, filtering = 0, interlace = 0;
    std::vector<std::uint8_t> compressed, palette;
    bool ended = false;
    for (std::size_t at = 8; !ended;) {
        if (size - at < 12) {
            return PngResult::kDamaged; // cut off before its end
        }
        const std::uint32_t length = big_endian(data + at);
        if (length > size - at - 12) {
            return PngResult::kDamaged;
        }
        const std::uint8_t *name = data + at + 4, *body = data + at + 8;
        if (std::memcmp(name, "IHDR", 4) == 0 && length >= 13) {
            width = big_endian(body);
            height = big_endian(body + 4);
            depth = body[8];
            type = body[9];
            compression = body[10];
            filtering = body[11];
            interlace = body[12];
        } else if (std::memcmp(name, "PLTE", 4) == 0) {
            if (length % 3 != 0 || length > 768) {
                return PngResult::kDamaged;
            }
            palette.assign(body, body + length);
        } else if (std::memcmp(name, "IDAT", 4) == 0) {
            compressed.insert(compressed.end(), body, body + length);
        } else if (std::memcmp(name, "IEND", 4) == 0) {
            ended = true;
        }
        at += 12 + static_cast<std::size_t>(length);
    }
    if (type < 0 || width == 0 || height == 0) {
        return PngResult::kDamaged;
    }
    const bool known_type = type == 0 || type == 2 || type == 3 || type == 4 || type == 6;
    if (depth != 8 || !known_type || compression != 0 || filtering != 0 || interlace != 0 ||
        width > static_cast<std::uint32_t>(png_detail::kMaxSide) ||
        height > static_cast<std::uint32_t>(png_detail::kMaxSide)) {
        return PngResult::kUnsupported;
    }
    const std::size_t channels = type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 1;
    const std::size_t row_bytes = width * channels, total = height * (row_bytes + 1);
    std::vector<std::uint8_t> raw;
    if (!png_detail::unzlib(compressed, raw, total) || raw.size() != total) {
        return PngResult::kDamaged;
    }
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(width) * height * 4);
    for (std::size_t y = 0; y < height; ++y) {
        std::uint8_t *row = raw.data() + y * (row_bytes + 1) + 1;
        const std::uint8_t *above = y > 0 ? row - (row_bytes + 1) : nullptr;
        const int filter = row[-1];
        if (filter > 4) {
            return PngResult::kDamaged;
        }
        for (std::size_t x = 0; x < row_bytes; ++x) { // undo the filter, in place
            const int left = x >= channels ? row[x - channels] : 0;
            const int up = above != nullptr ? above[x] : 0;
            const int corner = above != nullptr && x >= channels ? above[x - channels] : 0;
            const int add = filter == 1   ? left
                            : filter == 2 ? up
                            : filter == 3 ? (left + up) / 2
                            : filter == 4 ? png_detail::paeth(left, up, corner)
                                          : 0;
            row[x] = static_cast<std::uint8_t>(row[x] + add);
        }
        for (std::size_t x = 0; x < width; ++x) {
            const std::uint8_t *s = row + x * channels;
            std::uint8_t *d = &rgba[(y * width + x) * 4];
            if (type == 3) {
                const std::size_t entry = static_cast<std::size_t>(s[0]) * 3;
                if (entry >= palette.size()) {
                    return PngResult::kDamaged;
                }
                std::memcpy(d, &palette[entry], 3);
                d[3] = 255;
            } else {
                const bool grey = type == 0 || type == 4;
                d[0] = s[0];
                d[1] = grey ? s[0] : s[1];
                d[2] = grey ? s[0] : s[2];
                d[3] = type == 4 ? s[1] : type == 6 ? s[3] : 255;
            }
        }
    }
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.rgba = std::move(rgba);
    return PngResult::kOk;
}

} // namespace pm::app
