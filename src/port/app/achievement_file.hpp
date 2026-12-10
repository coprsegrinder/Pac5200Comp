#pragma once
// The achievements kept between runs (Step 69, docs/achievements.md section 4): `save/achievements.pma` in the
// program's folder, sealed with HMAC-SHA-256 so that a file edited by hand is not taken. Such a file is put aside as
// `achievements.bad` and the achievements start again. The seal's key is in this source: it keeps out editing by hand,
// not somebody who reads the source. Portable (no SDL): the program decides where the file is.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "achievements.hpp"
#include "pm/sha256.hpp"

namespace pm::app {

using Seal = std::array<std::uint8_t, 32>;

inline Seal hmac_sha256(const std::uint8_t *key, std::size_t key_size, const std::uint8_t *data, std::size_t size) {
    std::array<std::uint8_t, 64> block{};
    if (key_size > block.size()) {
        pm::sha256(key, key_size, block.data());
    } else {
        std::copy(key, key + key_size, block.begin());
    }
    std::vector<std::uint8_t> inner(block.size() + size);
    std::array<std::uint8_t, 64 + 32> outer{};
    for (std::size_t i = 0; i < block.size(); ++i) {
        inner[i] = static_cast<std::uint8_t>(block[i] ^ 0x36);
        outer[i] = static_cast<std::uint8_t>(block[i] ^ 0x5C);
    }
    std::copy(data, data + size, inner.begin() + static_cast<std::ptrdiff_t>(block.size()));
    pm::sha256(inner.data(), inner.size(), outer.data() + block.size());
    Seal seal{};
    pm::sha256(outer.data(), outer.size(), seal.data());
    return seal;
}

// The file: "PMAC", the version, 0, the number of achievements, 0; then 32-bit little-endian numbers: the bits of what
// is earned, the dots, the ghosts, the games, the time of each achievement; then the seal over all of that.
constexpr std::size_t kAchievementBodyV1 = 8 + 4 * (4 + kAchievementCount);   // version 1: the achievements and their counts
constexpr std::size_t kStatisticsFields = 9;                                  // version 2 adds the statistics (G9): seven more numbers
constexpr std::size_t kAchievementBody = kAchievementBodyV1 + 4 * kStatisticsFields;
constexpr std::size_t kAchievementFile = kAchievementBody + 32;
constexpr std::uint8_t kAchievementVersion = 2;
constexpr char kAchievementKey[] = "Pac-Man Atari 5200 achievements";

inline Seal achievement_seal(const std::uint8_t *body, std::size_t size = kAchievementBody) {
    return hmac_sha256(reinterpret_cast<const std::uint8_t *>(kAchievementKey), sizeof kAchievementKey - 1, body, size);
}

inline std::vector<std::uint8_t> encode_achievements(const AchievementProgress &progress) {
    std::vector<std::uint8_t> out = {
        'P', 'M', 'A', 'C', kAchievementVersion, 0, static_cast<std::uint8_t>(kAchievementCount), 0};
    const auto put = [&out](std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i) {
            out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        }
    };
    put(progress.unlocked);
    put(progress.dots);
    put(progress.ghosts);
    put(progress.games);
    for (const std::uint32_t when : progress.when) {
        put(when);
    }
    put(progress.started);
    put(progress.play_frames);
    put(progress.pills);
    put(progress.deaths);
    put(progress.most_lives);
    put(progress.longest);
    put(progress.best);
    put(progress.stat_dots);
    put(progress.stat_ghosts);
    const Seal seal = achievement_seal(out.data());
    out.insert(out.end(), seal.begin(), seal.end());
    return out;
}

// False, with `progress` untouched, when `file` is not a file this program sealed.
inline bool decode_achievements(const std::vector<std::uint8_t> &file, AchievementProgress &progress) {
    if (file.size() < 8 || file[0] != 'P' || file[1] != 'M' || file[2] != 'A' || file[3] != 'C' || file[5] != 0 ||
        file[6] != kAchievementCount || file[7] != 0) {
        return false;
    }
    // version 1 (before the statistics) is still read, its statistics start at 0
    const bool v1 = file[4] == 1 && file.size() == kAchievementBodyV1 + 32;
    const bool v2 = file[4] == kAchievementVersion && file.size() == kAchievementFile;
    if (!v1 && !v2) {
        return false;
    }
    const std::size_t body = v1 ? kAchievementBodyV1 : kAchievementBody;
    const Seal seal = achievement_seal(file.data(), body);
    if (!std::equal(seal.begin(), seal.end(), file.begin() + static_cast<std::ptrdiff_t>(body))) {
        return false;
    }
    std::size_t at = 8;
    const auto take = [&file, &at]() {
        std::uint32_t v = 0;
        for (unsigned i = 0; i < 4; ++i) {
            v |= static_cast<std::uint32_t>(file[at++]) << (8 * i);
        }
        return v;
    };
    AchievementProgress read;
    read.unlocked = take();
    read.dots = take();
    read.ghosts = take();
    read.games = take();
    for (std::uint32_t &when : read.when) {
        when = take();
    }
    if (v2) {
        read.started = take();
        read.play_frames = take();
        read.pills = take();
        read.deaths = take();
        read.most_lives = take();
        read.longest = take();
        read.best = take();
        read.stat_dots = take();
        read.stat_ghosts = take();
    }
    if (read.unlocked >> kAchievementCount != 0) {
        return false;
    }
    progress = read;
    return true;
}

// The file of one run: read once, then written as things change.
class AchievementStore {
  public:
    enum class Load : std::uint8_t {
        kNone,       // no file yet
        kLoaded,     // read
        kPutAside,   // not a sealed file: now `*.bad`
        kUnreadable, // there is something that cannot be read or moved: it is left alone and nothing is saved
    };

    // Counts of dots and ghosts alone are written at most this often (10 seconds of play).
    static constexpr int kCountFrames = 600;

    Load open(const std::string &path, AchievementProgress &progress) {
        namespace fs = std::filesystem;
        path_ = path;
        saved_ = progress;
        wait_ = 0;
        std::error_code ec;
        const bool exists = fs::exists(fs::path(path), ec);
        if (ec || !exists) { // (a folder that cannot be made shows at the first write)
            return Load::kNone;
        }
        std::vector<std::uint8_t> file;
        if (!read(file)) {
            path_.clear();
            return Load::kUnreadable;
        }
        if (decode_achievements(file, progress)) {
            saved_ = progress;
            return Load::kLoaded;
        }
        fs::rename(fs::path(path), fs::path(bad_path(path)), ec);
        if (ec) {
            path_.clear();
            return Load::kUnreadable;
        }
        return Load::kPutAside;
    }

    static std::string bad_path(const std::string &path) {
        return std::filesystem::path(path).replace_extension(".bad").string();
    }

    // Once for every frame watched. An achievement earned or a game finished is written at once, counts alone after
    // `kCountFrames`. False when a write failed; the next try is `kCountFrames` later.
    bool tick(const AchievementProgress &progress) {
        if (path_.empty() || same(progress)) {
            return true;
        }
        if (wait_ == 0) {
            const bool now = progress.unlocked != saved_.unlocked || progress.games != saved_.games;
            wait_ = now ? 1 : kCountFrames;
        } else if (!failed_ && (progress.unlocked != saved_.unlocked || progress.games != saved_.games)) {
            wait_ = 1;
        }
        return --wait_ > 0 || write(progress);
    }

    // Writes what has not been written yet (the menu opens, the program ends). False when that failed.
    bool flush(const AchievementProgress &progress) { return path_.empty() || same(progress) || write(progress); }

  private:
    bool same(const AchievementProgress &p) const {
        return p.unlocked == saved_.unlocked && p.dots == saved_.dots && p.ghosts == saved_.ghosts &&
               p.games == saved_.games && p.when == saved_.when && p.started == saved_.started &&
               p.play_frames == saved_.play_frames && p.pills == saved_.pills && p.deaths == saved_.deaths &&
               p.most_lives == saved_.most_lives && p.longest == saved_.longest && p.best == saved_.best &&
               p.stat_dots == saved_.stat_dots && p.stat_ghosts == saved_.stat_ghosts;
    }

    bool read(std::vector<std::uint8_t> &file) const {
        std::FILE *f = std::fopen(path_.c_str(), "rb");
        if (f == nullptr) {
            return false;
        }
        std::array<std::uint8_t, kAchievementFile + 1> buffer{}; // one more: a longer file is not taken
        const std::size_t n = std::fread(buffer.data(), 1, buffer.size(), f);
        const bool ok = std::ferror(f) == 0;
        std::fclose(f);
        file.assign(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(n));
        return ok;
    }

    // Through a temporary file and a rename: a power cut never leaves half a file.
    bool write(const AchievementProgress &progress) {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path target(path_);
        if (target.has_parent_path()) {
            fs::create_directories(target.parent_path(), ec);
        }
        const std::string temporary = path_ + ".tmp";
        std::FILE *f = ec ? nullptr : std::fopen(temporary.c_str(), "wb");
        bool ok = f != nullptr;
        if (ok) {
            const std::vector<std::uint8_t> file = encode_achievements(progress);
            ok = std::fwrite(file.data(), 1, file.size(), f) == file.size();
            ok = std::fclose(f) == 0 && ok;
            if (ok) {
                fs::rename(temporary, target, ec);
                ok = !ec;
            }
            if (!ok) {
                fs::remove(temporary, ec);
            }
        }
        failed_ = !ok;
        wait_ = ok ? 0 : kCountFrames;
        if (ok) {
            saved_ = progress;
        }
        return ok;
    }

    std::string path_;
    AchievementProgress saved_;
    int wait_ = 0; // frames until the next write, 0 when none is due
    bool failed_ = false;
};

} // namespace pm::app
