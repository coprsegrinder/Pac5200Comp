#include <cstdio>
#include <cstring>
#include <vector>

#include "pm/rom.hpp"
#include "pm/sha256.hpp"
#include "pm_test.hpp"

static const char *g_rom_path = nullptr;

static bool hex_equals(const std::uint8_t *d, const char *hex) {
    char buf[65];
    for (int i = 0; i < 32; ++i) {
        std::snprintf(buf + 2 * i, 3, "%02x", static_cast<unsigned>(d[i]));
    }
    return std::strcmp(buf, hex) == 0;
}

PM_TEST(sha256_known_vectors) {
    std::uint8_t d[32];
    pm::sha256(nullptr, 0, d);
    PM_CHECK(hex_equals(d, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    const std::uint8_t abc[3] = {0x61, 0x62, 0x63};
    pm::sha256(abc, 3, d);
    PM_CHECK(hex_equals(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    // 56 bytes: the padding needs a second block
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    pm::sha256(reinterpret_cast<const std::uint8_t *>(two), 56, d);
    PM_CHECK(hex_equals(d, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    const std::vector<std::uint8_t> million(1000000, 0x61);
    pm::sha256(million.data(), million.size(), d);
    PM_CHECK(hex_equals(d, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

PM_TEST(rom_validation_rejects_wrong_images) {
    const std::vector<std::uint8_t> zeros(pm::kRomSize, 0);
    PM_CHECK(!pm::rom_is_valid({zeros.data(), zeros.size()}));
    PM_CHECK(!pm::rom_is_valid({zeros.data(), 100}));
    PM_CHECK(!pm::rom_is_valid({nullptr, pm::kRomSize}));
}

PM_TEST(users_rom_is_accepted) {
    if (g_rom_path == nullptr) {
        PM_SKIP("no ROM path given");
    }
    std::FILE *f = std::fopen(g_rom_path, "rb");
    if (f == nullptr) {
        PM_SKIP("ROM file not found");
    }
    std::vector<std::uint8_t> rom(pm::kRomSize + 1);
    const std::size_t n = std::fread(rom.data(), 1, rom.size(), f);
    std::fclose(f);
    PM_CHECK(n == pm::kRomSize);
    PM_CHECK(pm::rom_is_valid({rom.data(), n}));
    rom[0x1234] ^= 1; // one flipped bit is rejected
    PM_CHECK(!pm::rom_is_valid({rom.data(), n}));
}

int main(int argc, char **argv) {
    if (argc > 1) {
        g_rom_path = argv[1];
    }
    return pmt::run_all();
}
