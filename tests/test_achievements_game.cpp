// The achievements (Step 68) against the real game (the user's cartridge image; skips without it): a simple player of
// the machine eats the maze, avoids the ghosts, chases the blue ones and the fruit. What the tracker counts is compared
// with what is known of the game otherwise. To play many boards the test keeps the lives up by writing them (the only
// thing written), then lets the game end.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "../src/port/app/achievements.hpp"
#include "pm/hw/controls.hpp"
#include "pm/hw/machine.hpp"
#include "pm/rom.hpp"
#include "pm_test.hpp"

namespace {

using pm::app::Achievement;
using pm::app::Achievements;

const char *g_rom_path = nullptr;

constexpr int kRows = 23;
constexpr int kColumns = 40;

std::uint8_t byte_of(const pm::Ram &ram, std::size_t address) {
    return reinterpret_cast<const std::uint8_t *>(&ram)[address & 0x3FFF];
}

// A player good enough to clear boards: the shortest way to a target that keeps away from the dangerous ghosts.
struct Player {
    const pm::Tables &tables;
    pm::hw::Stick stick;

    std::uint8_t cell(const pm::Ram &ram, int row, int column) const {
        const unsigned r = static_cast<unsigned>(row);
        const std::size_t base =
            static_cast<std::size_t>(pm::row_address_high(tables, r)) << 8 | pm::row_address_low(tables, r);
        return byte_of(ram, base + static_cast<std::size_t>(column));
    }

    void play(const pm::Ram &ram) {
        const int x = ram.actor_x[pm::kPlayerObject], y = ram.actor_y[pm::kPlayerObject];
        // decide for the square ahead when between two squares
        const int ahead_x = stick.right ? 3 : stick.left ? 0 : 2;
        const int ahead_y = stick.down ? 7 : stick.up ? 0 : 4;
        const int column = (x - static_cast<int>(pm::kMazeLeft) + ahead_x - 2 + 2) / 4;
        const int row = (y - static_cast<int>(pm::kMazeTop) + ahead_y - 4 + 4) / 8;
        if (row < 0 || row >= kRows || column < 0 || column >= kColumns) {
            return;
        }
        std::array<int, kRows * kColumns> danger{}, target{};
        for (unsigned i = 0; i < pm::kGhostCount; ++i) {
            const int gc = (ram.actor_x[i] - static_cast<int>(pm::kMazeLeft) + 2) / 4;
            const int gr = (ram.actor_y[i] - static_cast<int>(pm::kMazeTop) + 4) / 8;
            for (int r = 0; r < kRows; ++r) {
                for (int c = 0; c < kColumns; ++c) {
                    const int away = std::abs(r - gr) + std::abs(c - gc);
                    const std::size_t k = static_cast<std::size_t>(r * kColumns + c);
                    if (ram.ghost_mode[i] == pm::ghost_mode::kNormal && away <= 3) {
                        danger[k] = 1;
                    }
                    if ((ram.ghost_mode[i] & 0xC0) == 0x80 && ram.ghost_mode[i] != 0x80 && away == 0) {
                        target[k] = 3;
                    }
                }
            }
        }
        for (int r = 0; r < kRows; ++r) {
            for (int c = 0; c < kColumns; ++c) {
                const std::uint8_t g = cell(ram, r, c);
                const std::size_t k = static_cast<std::size_t>(r * kColumns + c);
                if (g == pm::kGlyphDot || g == pm::kGlyphPellet) {
                    target[k] = target[k] > 1 ? target[k] : 1;
                }
            }
        }
        if (ram.var_007d != 0) { // the fruit is shown: two cells of the maze
            target[0x1F3] = 2;
            target[0x1F4] = 2;
        }
        // the first step of the shortest way to the best kind of target that can be reached safely
        for (int wanted = 3; wanted >= 1; --wanted) {
            if (go(ram, row, column, danger, target, wanted)) {
                return;
            }
        }
        flee(ram, row, column);
    }

    bool open(const pm::Ram &ram, int r, int c) const {
        if (r < 0 || r >= kRows || c < 0 || c >= kColumns) {
            return false;
        }
        const std::uint8_t g = cell(ram, r, c);
        const int at = r * kColumns + c;
        return g == pm::kGlyphEmpty || g == pm::kGlyphDot || g == pm::kGlyphPellet || at == 0x1F3 || at == 0x1F4;
    }

    void steer(int direction) {
        stick = pm::hw::Stick();
        stick.left = direction == 0;
        stick.right = direction == 1;
        stick.up = direction == 2;
        stick.down = direction == 3;
    }

    bool go(const pm::Ram &ram, int row, int column, const std::array<int, kRows * kColumns> &danger,
            const std::array<int, kRows * kColumns> &target, int wanted) {
        const int dr[4] = {0, 0, -1, 1}, dc[4] = {-1, 1, 0, 0};
        std::array<int, kRows * kColumns> first{};
        first.fill(-1);
        std::deque<int> queue = {row * kColumns + column};
        first[static_cast<std::size_t>(queue.front())] = 4;
        while (!queue.empty()) {
            const int at = queue.front();
            queue.pop_front();
            const std::size_t k = static_cast<std::size_t>(at);
            if (target[k] == wanted && first[k] != 4) {
                steer(first[k]);
                return true;
            }
            for (int d = 0; d < 4; ++d) {
                const int r = at / kColumns + dr[d], c = at % kColumns + dc[d];
                const std::size_t n = static_cast<std::size_t>(r * kColumns + c);
                if (open(ram, r, c) && first[n] < 0 && (danger[n] == 0 || target[n] == 3)) {
                    first[n] = first[k] == 4 ? d : first[k];
                    queue.push_back(r * kColumns + c);
                }
            }
        }
        return false;
    }

    void flee(const pm::Ram &ram, int row, int column) {
        const int dr[4] = {0, 0, -1, 1}, dc[4] = {-1, 1, 0, 0};
        int best = -1, best_away = -1;
        for (int d = 0; d < 4; ++d) {
            const int r = row + dr[d], c = column + dc[d];
            if (!open(ram, r, c)) {
                continue;
            }
            int away = 1000;
            for (unsigned i = 0; i < pm::kGhostCount; ++i) {
                if (ram.ghost_mode[i] != pm::ghost_mode::kNormal) {
                    continue;
                }
                const int gc = (ram.actor_x[i] - static_cast<int>(pm::kMazeLeft) + 2) / 4;
                const int gr = (ram.actor_y[i] - static_cast<int>(pm::kMazeTop) + 4) / 8;
                const int a = std::abs(r - gr) + std::abs(c - gc);
                away = a < away ? a : away;
            }
            if (away > best_away) {
                best = d;
                best_away = away;
            }
        }
        if (best >= 0) {
            steer(best);
        }
    }
};

// What the test counts itself while it watches.
struct Seen {
    int boards = 0;
    int boards_with_all_dots = 0; // the tracker counted exactly 256 dots on them
    int ghosts = 0;       // the game's count of ghosts since the pellet went up by one and the score by 200 or more
    int round_resets = 0; // the game's count reset by a new round, not a ghost
    int fruits = 0;
    int fruits_paid = 0; // the score rose by at least 100 with them
    int deaths = 0;
    bool over = false;
};

struct Game {
    std::vector<std::uint8_t> rom;
    std::unique_ptr<pm::Tables> tables;
    std::unique_ptr<pm::hw::Machine> machine;

    bool load() {
        std::ifstream f(g_rom_path != nullptr ? g_rom_path : "", std::ios::binary);
        rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (rom.size() != pm::kRomSize) {
            return false;
        }
        tables = std::make_unique<pm::Tables>(pm::Tables{rom.data()});
        machine = std::make_unique<pm::hw::Machine>(*tables, nullptr);
        machine->use_shadow(false);
        machine->power_on();
        return true;
    }

    void frame(const pm::hw::Stick &stick, std::uint8_t key) {
        machine->run_frame(pm::hw::make_input(stick, key), key, nullptr, 0);
    }

    void start(bool two_players) {
        for (int i = 0; i < 3000 && machine->ram().title_state != 2 && machine->ram().title_state != 4; ++i) {
            frame(pm::hw::Stick(), pm::hw::kNoKey);
        }
        for (int i = 0; i < 200; ++i) {
            frame(pm::hw::Stick(), i == 100 && two_players ? 0x0A : pm::hw::kNoKey);
        }
        frame(pm::hw::Stick(), 0x0C);
    }

    // Plays to the game over; the lives are kept up until `boards` boards are cleared or `frames` have passed.
    Seen play(Achievements &achievements, int boards, long frames) {
        Seen seen;
        Player player{*tables, {}};
        pm::app::AchievementSnapshot was;
        std::uint32_t dots_at_start = achievements.progress().dots;
        for (long n = 0; n < frames + 200000 && !seen.over; ++n) {
            const pm::Ram &ram = machine->ram();
            if (seen.boards < boards && n < frames && ram.title_state == 0 && ram.var_0029 != 0 &&
                ram.death_phase == 0) {
                machine->poke(static_cast<std::uint16_t>(0x34 + (ram.current_player & 1)), 3);
            }
            player.play(ram);
            frame(player.stick, pm::hw::kNoKey);
            if (machine->in_intermission()) {
                continue;
            }
            const pm::app::AchievementSnapshot s = pm::app::snapshot_of(machine->ram(), machine->settled());
            achievements.step(s, 1);
            seen.over = s.game_over;
            if (s.playing && was.playing && s.player == was.player) {
                if (s.board_cleared && !was.board_cleared) {
                    ++seen.boards;
                    seen.boards_with_all_dots += achievements.progress().dots - dots_at_start == 256 ? 1 : 0;
                }
                if (s.level != was.level) {
                    dots_at_start = achievements.progress().dots;
                }
                seen.ghosts += s.combo == was.combo + 1 && s.score >= was.score + 200 ? 1 : 0;
                seen.round_resets += s.combo != was.combo && s.combo == 1 && s.score == was.score ? 1 : 0;
                if (s.fruit_caught && !was.fruit_caught) {
                    ++seen.fruits;
                    seen.fruits_paid += s.score >= was.score + 100 ? 1 : 0;
                }
                seen.deaths += s.dying && !was.dying ? 1 : 0;
            }
            was = s;
        }
        return seen;
    }
};

void report(const char *name, const Seen &seen, const Achievements &achievements) {
    const auto &p = achievements.progress();
    std::printf("%s: boards %d (%d with 256 dots counted), ghosts %d / %u, fruits %d (%d paid), deaths %d, round "
                "resets %d, dots %u, "
                "games %u, over %d\n",
                name, seen.boards, seen.boards_with_all_dots, seen.ghosts, p.ghosts, seen.fruits, seen.fruits_paid,
                seen.deaths, seen.round_resets, p.dots, p.games, seen.over ? 1 : 0);
    std::printf("  statistics: started %u, play frames %u, pills %u, deaths %u, most lives %u, longest %u, best %u\n", p.started,
                p.play_frames, p.pills, p.deaths, p.most_lives, p.longest, p.best);
    for (std::size_t i = 0; i < pm::app::kAchievementCount; ++i) {
        if (achievements.has(static_cast<Achievement>(i))) {
            std::printf("  %s\n", pm::app::kAchievements[i].name);
        }
    }
}

} // namespace

PM_TEST(a_long_one_player_game) {
    Game game;
    if (!game.load()) {
        PM_SKIP("ROM not found");
    }
    Achievements a;
    game.start(false);
    const Seen seen = game.play(a, 2, 30000);
    report("one player", seen, a);
    PM_CHECK(seen.over && a.progress().games == 1);
    PM_CHECK(seen.boards >= 2 && seen.boards_with_all_dots == seen.boards);
    PM_CHECK(static_cast<std::uint32_t>(seen.ghosts) == a.progress().ghosts && seen.ghosts > 0);
    PM_CHECK(seen.fruits > 0 && seen.fruits_paid == seen.fruits);
    PM_CHECK(a.has(Achievement::kFirstBite) && a.has(Achievement::kPowerUp) && a.has(Achievement::kGhostBuster));
    PM_CHECK(a.has(Achievement::kWarmingUp) && !a.has(Achievement::kTwosCompany));
    const auto &p = a.progress();   // G9: the statistics of a whole real game
    PM_CHECK(p.started == 1 && p.play_frames > 1000 && p.play_frames == p.longest && p.pills > 0 && p.deaths >= 1);
    PM_CHECK(p.most_lives >= 2 && p.best > 1000 && p.stat_dots == p.dots && p.stat_ghosts == p.ghosts && p.stat_dots > 0);
}

PM_TEST(the_saved_best_score_is_the_high_score_after_a_start) {
    Game game;
    if (!game.load()) {
        PM_SKIP("no cartridge image");
    }
    const pm::hw::Stick idle;
    for (int i = 0; i < 120; ++i) {
        game.frame(idle, pm::hw::kNoKey);
    }
    pm::app::restore_high_score(*game.machine, 0);
    PM_CHECK(pm::app::score_at(game.machine->ram(), 0x39) == 0);
    pm::app::restore_high_score(*game.machine, 40960);
    PM_CHECK(pm::app::score_at(game.machine->ram(), 0x39) == 40960);
    PM_CHECK(game.machine->ram().score_line[0x39] == 0); // a leading blank, as the game writes it
    for (int i = 0; i < 600; ++i) { // START: a new game keeps the high score
        game.frame(idle, static_cast<std::uint8_t>(i == 60 ? 0x0C : pm::hw::kNoKey));
    }
    PM_CHECK(game.machine->in_game());
    PM_CHECK(pm::app::score_at(game.machine->ram(), 0x39) == 40960);
}

PM_TEST(a_two_player_game) {
    Game game;
    if (!game.load()) {
        PM_SKIP("ROM not found");
    }
    Achievements a;
    game.start(true);
    const Seen seen = game.play(a, 0, 0);
    report("two players", seen, a);
    PM_CHECK(seen.over && a.progress().games == 1 && a.has(Achievement::kTwosCompany));
    PM_CHECK(a.has(Achievement::kFirstBite) && a.progress().dots > 0 && !a.has(Achievement::kWarmingUp));
}

PM_TEST(a_level_setting_and_a_restart_in_the_middle_of_a_game) {
    Game game;
    if (!game.load()) {
        PM_SKIP("ROM not found");
    }
    Achievements a;
    for (int i = 0; i < 3000 && game.machine->ram().title_state != 2; ++i) {
        game.frame(pm::hw::Stick(), pm::hw::kNoKey);
    }
    for (int i = 0; i < 300; ++i) { // `#` twice: level 3
        game.frame(pm::hw::Stick(), i == 100 || i == 200 ? 0x0B : pm::hw::kNoKey);
    }
    Player player{*game.tables, {}};
    int restarts_seen = 0;
    bool was_playing = false;
    for (int n = 0; n < 6000; ++n) {
        player.play(game.machine->ram());
        game.frame(player.stick, n == 0 || n == 3000 ? 0x0C : pm::hw::kNoKey);
        const pm::app::AchievementSnapshot s = pm::app::snapshot_of(game.machine->ram(), game.machine->settled());
        a.step(s, 1);
        PM_CHECK(!s.playing || (s.start_level == 2 && s.level >= 2));
        restarts_seen += was_playing && !s.playing && n >= 3000 && n < 3010 ? 1 : 0;
        was_playing = s.playing;
    }
    // level 3 was never earned although the game is on it; the game left unfinished is not counted
    PM_CHECK(was_playing && restarts_seen == 1);
    PM_CHECK(a.has(Achievement::kFirstBite) && !a.has(Achievement::kWarmingUp) && a.progress().games == 0);
}

int main(int argc, char **argv) {
    g_rom_path = argc > 1 ? argv[1] : nullptr;
    return pmt::run_all();
}
