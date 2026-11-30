#include <cstdio>
#include <cstring>
#include <string>

#include "pm/ram.hpp"
#include "pm_test.hpp"

static const char *g_expect_path = nullptr;
static const char *g_image_dir = nullptr; // directory that holds the recorded images: <dir>/<step>/<name>/ram.bin

static const std::uint8_t *bytes_of(const pm::Ram &r) { return reinterpret_cast<const std::uint8_t *>(&r); }

PM_TEST(field_table_covers_the_image_without_overlap) {
    unsigned next = 0;
    for (std::size_t i = 0; i < pm::kRamFieldCount; ++i) {
        const pm::RamField &f = pm::kRamFields[i];
        PM_CHECK(f.address == next);
        PM_CHECK(f.size >= 1);
        next = f.address + f.size;
    }
    PM_CHECK(next == 0x4000);
}

PM_TEST(named_fields_are_at_the_documented_addresses) {
    pm::Ram r;
    std::memset(&r, 0, sizeof r);
    const std::uint8_t *base = bytes_of(r);
    PM_CHECK(&r.title_state == base + 0x21);
    PM_CHECK(r.player_lives == base + 0x34);
    PM_CHECK(&r.pass_counter == base + 0xDE);
    PM_CHECK(r.maze_master == base + 0x800);
    PM_CHECK(r.screen_buf == base + 0xC00);
    PM_CHECK(r.pm_player0 == base + 0x2400);
    PM_CHECK(r.ram_font_b == base + 0x3000);
}

// Reads every recorded image (if present) into the struct and compares the named fields with the values the Python tool
// read at the addresses of the variable database (tools/gen_ram.py --expect).
PM_TEST(recorded_images_read_through_the_named_fields) {
    if (g_expect_path == nullptr || g_image_dir == nullptr) {
        PM_SKIP("no expectation file given");
    }
    std::FILE *f = std::fopen(g_expect_path, "r");
    if (f == nullptr) {
        PM_SKIP("expectation file not found (run tools/gen_ram.py --expect)");
    }
    static pm::Ram ram;
    std::string current;
    char line[256];
    unsigned rows = 0, images = 0, bad = 0;
    while (std::fgets(line, sizeof line, f) != nullptr) {
        char image[96], field[96];
        unsigned index = 0, value = 0;
        if (std::sscanf(line, "%95[^,],%95[^,],%u,%u", image, field, &index, &value) != 4) {
            continue;
        }
        if (current != image) {
            current = image;
            std::FILE *img = nullptr;
            for (const char *step : {"step28", "step29"}) {
                const std::string path = std::string(g_image_dir) + "/" + step + "/" + image + "/ram.bin";
                img = std::fopen(path.c_str(), "rb");
                if (img != nullptr) {
                    break;
                }
            }
            PM_CHECK(img != nullptr);
            if (img == nullptr) {
                continue;
            }
            const std::size_t n = std::fread(&ram, 1, sizeof ram, img);
            std::fclose(img);
            PM_CHECK(n == sizeof ram);
            ++images;
        }
        for (std::size_t i = 0; i < pm::kRamFieldCount; ++i) {
            if (std::strcmp(pm::kRamFields[i].name, field) == 0) {
                if (bytes_of(ram)[pm::kRamFields[i].address + index] != value) {
                    ++bad;
                }
                break;
            }
        }
        // the same values through the field names of the struct (a sample the compiler checks by name)
        if (std::strcmp(field, "title_state") == 0) {
            PM_CHECK(ram.title_state == value);
        } else if (std::strcmp(field, "pass_counter") == 0) {
            PM_CHECK(ram.pass_counter == value);
        } else if (std::strcmp(field, "frame_wait") == 0) {
            PM_CHECK(ram.frame_wait == value);
        } else if (std::strcmp(field, "player_lives") == 0) {
            PM_CHECK(ram.player_lives[index] == value);
        } else if (std::strcmp(field, "actor_x") == 0) {
            PM_CHECK(ram.actor_x[index] == value);
        } else if (std::strcmp(field, "actor_y") == 0) {
            PM_CHECK(ram.actor_y[index] == value);
        }
        ++rows;
    }
    std::fclose(f);
    std::printf("  %u images, %u rows, %u differences\n", images, rows, bad);
    PM_CHECK(images >= 30);
    PM_CHECK(rows > 5000);
    PM_CHECK(bad == 0);
}

int main(int argc, char **argv) {
    if (argc > 2) {
        g_expect_path = argv[1];
        g_image_dir = argv[2];
    }
    return pmt::run_all();
}
