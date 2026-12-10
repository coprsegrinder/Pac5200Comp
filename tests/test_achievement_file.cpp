// The sealed achievements file (Step 69): the seal against the published vectors, the format, tampering, and the file
// on the disk with its schedule of writes.
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "../src/port/app/achievement_file.hpp"
#include "pm_test.hpp"

using pm::app::AchievementProgress;
using pm::app::AchievementStore;
using pm::app::decode_achievements;
using pm::app::encode_achievements;
using Load = AchievementStore::Load;
namespace fs = std::filesystem;

namespace {

std::string hex(const pm::app::Seal &seal) {
    std::string out;
    for (const std::uint8_t b : seal) {
        out += "0123456789abcdef"[b >> 4];
        out += "0123456789abcdef"[b & 15];
    }
    return out;
}

std::string seal_of(const std::vector<std::uint8_t> &key, const std::string &data) {
    return hex(
        pm::app::hmac_sha256(key.data(), key.size(), reinterpret_cast<const std::uint8_t *>(data.data()), data.size()));
}

AchievementProgress some() {
    AchievementProgress p;
    p.unlocked = 0x04000005;
    p.dots = 1234;
    p.ghosts = 56;
    p.games = 7;
    p.when[0] = 1700000000;
    p.when[2] = 1700000001;
    p.when[26] = 0xFFFFFFFF;
    p.started = 7;
    p.play_frames = 123456;
    p.pills = 21;
    p.deaths = 9;
    p.most_lives = 4;
    p.longest = 54321;
    p.best = 99990;
    p.stat_dots = 777;
    p.stat_ghosts = 10;
    return p;
}

bool equal(const AchievementProgress &a, const AchievementProgress &b) {
    return a.unlocked == b.unlocked && a.dots == b.dots && a.ghosts == b.ghosts && a.games == b.games &&
           a.when == b.when && a.started == b.started && a.play_frames == b.play_frames && a.pills == b.pills &&
           a.deaths == b.deaths && a.most_lives == b.most_lives && a.longest == b.longest && a.best == b.best &&
           a.stat_dots == b.stat_dots && a.stat_ghosts == b.stat_ghosts;
}

// An empty folder of its own for a test.
fs::path folder(const char *name) {
    const fs::path dir = fs::path("achievement_file_scratch") / name;
    fs::remove_all(dir);
    return dir;
}

std::vector<std::uint8_t> bytes_of(const std::string &path) {
    std::vector<std::uint8_t> out;
    if (std::FILE *f = std::fopen(path.c_str(), "rb")) {
        int c = 0;
        while ((c = std::fgetc(f)) != EOF) {
            out.push_back(static_cast<std::uint8_t>(c));
        }
        std::fclose(f);
    }
    return out;
}

void put_file(const std::string &path, const std::vector<std::uint8_t> &data) {
    fs::create_directories(fs::path(path).parent_path());
    if (std::FILE *f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(data.data(), 1, data.size(), f);
        std::fclose(f);
    }
}

} // namespace

PM_TEST(hmac_sha256_gives_the_published_values) { // RFC 4231, cases 1, 2 and 6
    PM_CHECK(seal_of(std::vector<std::uint8_t>(20, 0x0b), "Hi There") ==
             "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    PM_CHECK(seal_of({'J', 'e', 'f', 'e'}, "what do ya want for nothing?") ==
             "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    PM_CHECK(seal_of(std::vector<std::uint8_t>(131, 0xaa), "Test Using Larger Than Block-Size Key - Hash Key First") ==
             "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
}

PM_TEST(what_is_written_is_read_back) {
    const std::vector<std::uint8_t> file = encode_achievements(some());
    PM_CHECK(file.size() == 200 && file[0] == 'P' && file[3] == 'C' && file[4] == 2 && file[6] == 27);
    PM_CHECK(file[8] == 0x05 && file[11] == 0x04 && file[12] == 0xD2 && file[13] == 0x04); // little-endian
    AchievementProgress read;
    PM_CHECK(decode_achievements(file, read) && equal(read, some()));
}

PM_TEST(a_file_from_before_the_statistics_is_still_read_with_the_statistics_at_zero) {
    std::vector<std::uint8_t> file = encode_achievements(some());
    file.resize(pm::app::kAchievementBodyV1); // version 1: the body up to the statistics, then its own seal
    file[4] = 1;
    const pm::app::Seal seal = pm::app::achievement_seal(file.data(), pm::app::kAchievementBodyV1);
    file.insert(file.end(), seal.begin(), seal.end());
    AchievementProgress read;
    PM_CHECK(decode_achievements(file, read));
    PM_CHECK(read.unlocked == some().unlocked && read.dots == some().dots && read.games == some().games);
    PM_CHECK(read.started == 0 && read.play_frames == 0 && read.pills == 0 && read.deaths == 0 && read.most_lives == 0 &&
             read.longest == 0 && read.best == 0 && read.stat_dots == 0 && read.stat_ghosts == 0);
}

PM_TEST(any_changed_bit_length_or_forged_content_is_refused) {
    const std::vector<std::uint8_t> good = encode_achievements(some());
    AchievementProgress read;
    int refused = 0;
    for (std::size_t i = 0; i < good.size(); ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            std::vector<std::uint8_t> bad = good;
            bad[i] = static_cast<std::uint8_t>(bad[i] ^ (1u << bit));
            refused += decode_achievements(bad, read) ? 0 : 1;
        }
    }
    PM_CHECK(refused == static_cast<int>(good.size() * 8));
    std::vector<std::uint8_t> shorter = good, longer = good;
    shorter.pop_back();
    longer.push_back(0);
    PM_CHECK(!decode_achievements(shorter, read) && !decode_achievements(longer, read) &&
             !decode_achievements({}, read));
    AchievementProgress beyond = some(); // a bit past the last achievement, under a right seal
    beyond.unlocked |= 1u << 27;
    PM_CHECK(!decode_achievements(encode_achievements(beyond), read));
    PM_CHECK(equal(read, AchievementProgress())); // a refused file changes nothing
}

PM_TEST(the_file_is_made_with_its_folder_and_read_again) {
    const std::string path = (folder("round") / "save" / "achievements.pma").string();
    AchievementProgress p;
    AchievementStore first;
    PM_CHECK(first.open(path, p) == Load::kNone && !fs::exists(path));
    PM_CHECK(first.flush(p) && !fs::exists(path)); // nothing earned: nothing written
    PM_CHECK(first.flush(some()) && bytes_of(path) == encode_achievements(some()));
    PM_CHECK(!fs::exists(path + ".tmp"));
    AchievementStore second;
    PM_CHECK(second.open(path, p) == Load::kLoaded && equal(p, some()));
}

PM_TEST(a_file_that_is_not_sealed_is_put_aside_unchanged) {
    const fs::path dir = folder("bad");
    const std::string path = (dir / "achievements.pma").string(), bad = (dir / "achievements.bad").string();
    for (int turn = 0; turn < 2; ++turn) { // the second time an older `.bad` is there already
        std::vector<std::uint8_t> edited = encode_achievements(some());
        edited[12] = static_cast<std::uint8_t>(99 + turn);
        put_file(path, edited);
        AchievementProgress p;
        AchievementStore store;
        PM_CHECK(store.open(path, p) == Load::kPutAside && equal(p, AchievementProgress()));
        PM_CHECK(!fs::exists(path) && bytes_of(bad) == edited);
        PM_CHECK(store.flush(some()) && fs::exists(path) && bytes_of(bad) == edited);
    }
    put_file(path, std::vector<std::uint8_t>(5000, 'x'));
    AchievementProgress p;
    AchievementStore store;
    PM_CHECK(store.open(path, p) == Load::kPutAside && bytes_of(bad).size() == 5000);
}

PM_TEST(what_cannot_be_read_is_left_alone_and_nothing_is_saved) {
    const fs::path dir = folder("unreadable");
    const std::string path = (dir / "achievements.pma").string();
    fs::create_directories(path); // a folder where the file should be
    AchievementProgress p;
    AchievementStore store;
    PM_CHECK(store.open(path, p) == Load::kUnreadable);
    PM_CHECK(store.tick(some()) && store.flush(some()) && fs::is_directory(path));
}

PM_TEST(an_achievement_or_a_finished_game_is_written_at_once_counts_after_ten_seconds) {
    const std::string path = (folder("schedule") / "achievements.pma").string();
    AchievementProgress p;
    AchievementStore store;
    store.open(path, p);
    const auto on_disk = [&path]() {
        AchievementProgress read;
        decode_achievements(bytes_of(path), read);
        return read;
    };
    p.dots = 1;
    for (int i = 1; i < AchievementStore::kCountFrames; ++i) {
        PM_CHECK(store.tick(p) && !fs::exists(path));
        ++p.dots;
    }
    PM_CHECK(store.tick(p) && on_disk().dots == p.dots); // the 600th frame
    p.dots += 1;
    store.tick(p); // a new wait
    p.unlocked = 1;
    PM_CHECK(store.tick(p) && on_disk().unlocked == 1 && on_disk().dots == p.dots); // at once, in the middle of it
    p.games = 1;
    PM_CHECK(store.tick(p) && on_disk().games == 1);
    p.ghosts = 3;
    store.tick(p);
    PM_CHECK(on_disk().ghosts == 0 && store.flush(p) && on_disk().ghosts == 3); // the menu or the end of the program
}

PM_TEST(a_write_that_fails_is_told_and_tried_again_later) {
    const fs::path dir = folder("blocked");
    put_file((dir / "blocker").string(), {'x'}); // a file where a folder should be
    const std::string path = (dir / "blocker" / "achievements.pma").string();
    AchievementProgress p;
    AchievementStore store;
    PM_CHECK(store.open(path, p) == Load::kNone);
    p.unlocked = 1;
    PM_CHECK(!store.tick(p));
    int quiet = 0;
    while (quiet < 2000 && store.tick(p)) {
        ++quiet;
    }
    PM_CHECK(quiet == AchievementStore::kCountFrames - 1); // not on every frame
    fs::remove(dir / "blocker");
    p.unlocked = 3;
    for (int i = 0; i < AchievementStore::kCountFrames; ++i) {
        PM_CHECK(store.tick(p));
    }
    PM_CHECK(fs::exists(path));
}

int main() { return pmt::run_all(); }
