// The PNG reader of the CRT shaders' lookup textures (Step 73, `png.hpp`): made-up files of every kind it takes and the
// four real textures against what Pillow reads from them (`png_vectors.hpp`), refusals, and damaged files.
//
//   test_png <third-party/crt-shaders folder>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/port/app/png.hpp"
#include "pm/sha256.hpp"
#include "pm_test.hpp"
#include "png_vectors.hpp"

using pm::app::decode_png;
using pm::app::PngImage;
using pm::app::PngResult;

namespace {

std::string shader_folder;

std::vector<std::uint8_t> read(const std::string &path) {
    std::vector<std::uint8_t> data;
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f != nullptr) {
        std::uint8_t buffer[4096];
        for (std::size_t n = 0; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) {
            data.insert(data.end(), buffer, buffer + n);
        }
        std::fclose(f);
    }
    return data;
}

std::string hex_of_sha256(const std::vector<std::uint8_t> &data) {
    std::uint8_t digest[32];
    pm::sha256(data.data(), data.size(), digest);
    std::string out;
    for (const std::uint8_t byte : digest) {
        out += "0123456789abcdef"[byte >> 4];
        out += "0123456789abcdef"[byte & 15];
    }
    return out;
}

PngResult decode(const std::vector<std::uint8_t> &file, PngImage &image) {
    return decode_png(file.data(), file.size(), image);
}

std::vector<std::uint8_t> file_of(const png_vectors::Case &c) { return {c.png, c.png + c.png_size}; }

} // namespace

PM_TEST(every_kind_of_file_it_takes_gives_the_pixels_pillow_reads) {
    for (const png_vectors::Case &c : png_vectors::cases) {
        PngImage image;
        const bool ok = decode(file_of(c), image) == PngResult::kOk && image.rgba.size() == c.rgba_size &&
                        std::memcmp(image.rgba.data(), c.rgba, c.rgba_size) == 0 &&
                        image.rgba.size() == static_cast<std::size_t>(image.width * image.height) * 4;
        if (!ok) {
            std::printf("  case %s\n", c.name);
        }
        PM_CHECK(ok);
    }
}

PM_TEST(the_lookup_textures_of_the_shaders_give_the_pixels_pillow_reads) {
    for (const png_vectors::Lut &lut : png_vectors::luts) {
        PngImage image;
        const std::vector<std::uint8_t> file = read(shader_folder + "/crt/shaders/guest/advanced/lut/" + lut.name);
        PM_CHECK(!file.empty() && decode(file, image) == PngResult::kOk);
        PM_CHECK(image.width == 1024 && image.height == 32);
        PM_CHECK(hex_of_sha256(image.rgba) == lut.sha256_of_rgba);
    }
}

PM_TEST(other_files_and_other_kinds_are_refused_and_change_nothing) {
    PngImage image;
    image.width = 7;
    const std::vector<std::uint8_t> text = {'n', 'o', 't', ' ', 'a', ' ', 'p', 'n', 'g'};
    PM_CHECK(decode(text, image) == PngResult::kNotPng && decode({}, image) == PngResult::kNotPng);
    const std::vector<std::uint8_t> good = file_of(png_vectors::cases[1]);
    // IHDR begins at 8: its body at 16 (width), 20 (height), 24 (depth), 25 (type), 28 (interlace)
    // (and 26 the compression method, 27 the filter method: only 0 is defined)
    const std::size_t offsets[] = {24, 25, 26, 27, 28};
    const std::uint8_t values[] = {16, 5, 1, 1, 1};
    for (std::size_t i = 0; i < 5; ++i) {
        std::vector<std::uint8_t> other = good;
        other[offsets[i]] = values[i];
        PM_CHECK(decode(other, image) == PngResult::kUnsupported);
    }
    std::vector<std::uint8_t> huge = good;
    huge[18] = 0x20; // 8,192 wide and more
    PM_CHECK(decode(huge, image) == PngResult::kUnsupported);
    PM_CHECK(image.width == 7 && image.rgba.empty());
}

PM_TEST(files_that_are_wrong_inside_are_refused_though_their_checksums_are_right) {
    for (const png_vectors::Refused &r : png_vectors::refused) {
        PngImage image;
        const bool refused = pm::app::decode_png(r.png, r.png_size, image) == PngResult::kDamaged;
        if (!refused) {
            std::printf("  case %s\n", r.name);
        }
        PM_CHECK(refused && image.rgba.empty());
    }
}

PM_TEST(a_file_cut_short_anywhere_is_refused) {
    for (const png_vectors::Case &c : png_vectors::cases) {
        for (std::size_t length = 0; length < c.png_size; ++length) {
            const std::vector<std::uint8_t> cut(c.png, c.png + length);
            PngImage image;
            PM_CHECK(decode(cut, image) != PngResult::kOk);
        }
    }
}

PM_TEST(damaged_compressed_data_is_never_taken_for_the_picture) {
    // every bit of the file turned over in turn: no crash, and whatever is still accepted is the right size
    for (const png_vectors::Case &c : png_vectors::cases) {
        const std::vector<std::uint8_t> good = file_of(c);
        std::size_t changed = 0;
        for (std::size_t bit = 0; bit < good.size() * 8; ++bit) {
            std::vector<std::uint8_t> bad = good;
            bad[bit / 8] = static_cast<std::uint8_t>(bad[bit / 8] ^ (1u << (bit % 8)));
            PngImage image;
            if (decode(bad, image) == PngResult::kOk) {
                PM_CHECK(image.rgba.size() == static_cast<std::size_t>(image.width * image.height) * 4);
                changed += image.rgba.size() != c.rgba_size || std::memcmp(image.rgba.data(), c.rgba, c.rgba_size) != 0;
            }
        }
        if (std::string(c.name) != "palette_dynamic") { // (a changed palette is a changed picture: no checksum of it)
            // only the header's width and height can still make another picture that passes
            PM_CHECK(changed <= 8);
        }
    }
}

PM_TEST(a_wrong_checksum_is_noticed) {
    std::vector<std::uint8_t> file = file_of(png_vectors::cases[0]);
    // the last IDAT ends with the Adler-32, then the chunk's own CRC (4) and the IEND chunk (12)
    file[file.size() - 17] = static_cast<std::uint8_t>(file[file.size() - 17] ^ 1);
    PngImage image;
    PM_CHECK(decode(file, image) == PngResult::kDamaged);
}

int main(int argc, char **argv) {
    if (argc > 1) {
        shader_folder = argv[1];
    }
    return pmt::run_all();
}
