#pragma once
// The achievements (Step 68, docs/achievements.md): the list, and how each is found by watching the game's state after
// every frame. The game is only read, never written. `snapshot_of` takes what is watched out of the RAM and
// `Achievements::step` compares it with the frame before. Nothing here knows SDL, so `tests/test_achievements.cpp` can
// check it with made-up states and with real games.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pm/ram.hpp"
#include "pm/types.hpp"

namespace pm::app {

// In the order of the list; the number is the bit in `AchievementProgress::unlocked`, so entries are only added at the
// end.
enum class Achievement : std::uint8_t {
    kFirstBite,
    kPowerUp,
    kGhostBuster,
    kDoubleTrouble,
    kTripleThreat,
    kGhostSweep,
    kCleanSweep,
    kCloseCall,
    kFruitSalad,
    kBonusLife,
    kHighRoller,
    kSixFigures,
    kArcadeLegend,
    kNewRecord,
    kWarmingUp,
    kFiveAlive,
    kVeteran,
    kUnstoppable,
    kMarathon,
    kSurvivor,
    kDotCollector,
    kDotHoarder,
    kGhostHunter,
    kRegular,
    kTwosCompany,
    kSecondHelping,
    kQuickDraw,
    kCount
};

constexpr std::size_t kAchievementCount = static_cast<std::size_t>(Achievement::kCount);

enum class Counter : std::uint8_t { kNone, kDots, kGhosts, kGames };

struct AchievementDef {
    const char *name; // at most 20 characters
    const char *desc; // at most 40 characters
    bool hidden;      // not told until earned
    Counter counter;  // the lifetime count its progress is of
    std::uint32_t target;
    bool level_one; // score and level achievements: only in a game started at level 1
};

constexpr std::array<AchievementDef, kAchievementCount> kAchievements = {{
    {"FIRST BITE", "EAT A DOT", false, Counter::kNone, 0, false},
    {"POWER UP", "EAT A POWER PELLET", false, Counter::kNone, 0, false},
    {"GHOST BUSTER", "EAT A GHOST", false, Counter::kNone, 0, false},
    {"DOUBLE TROUBLE", "EAT 2 GHOSTS WITH ONE PELLET", false, Counter::kNone, 0, false},
    {"TRIPLE THREAT", "EAT 3 GHOSTS WITH ONE PELLET", false, Counter::kNone, 0, false},
    {"GHOST SWEEP", "EAT ALL 4 GHOSTS WITH ONE PELLET", false, Counter::kNone, 0, false},
    {"CLEAN SWEEP", "CLEAR A BOARD WITHOUT DYING", false, Counter::kNone, 0, false},
    {"CLOSE CALL", "EAT A GHOST WITH ANOTHER CLOSE BY", false, Counter::kNone, 0, false},
    {"FRUIT SALAD", "EAT THE FRUIT ON 3 BOARDS IN A GAME", false, Counter::kNone, 0, false},
    {"BONUS LIFE", "EARN THE EXTRA LIFE AT 10,000", false, Counter::kNone, 0, true},
    {"HIGH ROLLER", "SCORE 50,000 POINTS", false, Counter::kNone, 0, true},
    {"SIX FIGURES", "SCORE 100,000 POINTS", false, Counter::kNone, 0, true},
    {"ARCADE LEGEND", "SCORE 250,000 POINTS", false, Counter::kNone, 0, true},
    {"NEW RECORD", "BEAT A HIGH SCORE OVER 1,000", false, Counter::kNone, 0, true},
    {"WARMING UP", "REACH LEVEL 3", false, Counter::kNone, 0, true},
    {"FIVE ALIVE", "REACH LEVEL 5", false, Counter::kNone, 0, true},
    {"VETERAN", "REACH LEVEL 8", false, Counter::kNone, 0, true},
    {"UNSTOPPABLE", "REACH LEVEL 12", false, Counter::kNone, 0, true},
    {"MARATHON", "PLAY ONE GAME FOR 15 MINUTES", false, Counter::kNone, 0, false},
    {"SURVIVOR", "CLEAR 3 BOARDS IN A ROW, NO DEATHS", false, Counter::kNone, 0, false},
    {"DOT COLLECTOR", "EAT 1,000 DOTS IN TOTAL", false, Counter::kDots, 1000, false},
    {"DOT HOARDER", "EAT 10,000 DOTS IN TOTAL", false, Counter::kDots, 10000, false},
    {"GHOST HUNTER", "EAT 100 GHOSTS IN TOTAL", false, Counter::kGhosts, 100, false},
    {"REGULAR", "FINISH 10 GAMES", false, Counter::kGames, 10, false},
    {"TWO'S COMPANY", "FINISH A TWO-PLAYER GAME", false, Counter::kNone, 0, false},
    {"SECOND HELPING", "EAT BOTH FRUITS OF ONE BOARD", true, Counter::kNone, 0, false},
    {"QUICK DRAW", "EAT A GHOST WITHIN 2 SECONDS OF A PELLET", true, Counter::kNone, 0, false},
}};

constexpr std::uint32_t kMarathonFrames = 53928; // 15 minutes at 59.92 frames a second
constexpr std::uint32_t kQuickFrames = 120;      // 2 seconds
// "Close by": about two squares of the maze. A square is 4 units wide and 8 high.
constexpr int kCloseX = 8;
constexpr int kCloseY = 16;
constexpr std::uint32_t kRecordAtLeast = 1000;

// What the player has earned, kept from game to game.
struct AchievementProgress {
    std::uint32_t unlocked = 0; // a bit per `Achievement`
    std::uint32_t dots = 0;     // eaten in all games (power pellets are not dots)
    std::uint32_t ghosts = 0;
    std::uint32_t games = 0;                             // finished
    // The statistics page (G9): lifetime totals, kept in the same sealed file, counted from the day the page began (the achievements
    // keep their own `dots` and `ghosts` above, which an older file already held).
    std::uint32_t stat_dots = 0;
    std::uint32_t stat_ghosts = 0;
    std::uint32_t started = 0;     // games started
    std::uint32_t play_frames = 0; // frames of play (not paused)
    std::uint32_t pills = 0;       // power pellets eaten
    std::uint32_t deaths = 0;
    std::uint32_t most_lives = 0;  // the most spare lives (the ones waiting, not the one in play) held at once
    std::uint32_t longest = 0;     // the longest game, in frames (one still going counts)
    std::uint32_t best = 0;        // the best score seen in play
    std::array<std::uint32_t, kAchievementCount> when{}; // when each was earned (seconds since 1970), else 0
};

// The game's state after a frame, as far as the achievements watch it.
struct AchievementSnapshot {
    bool playing = false;   // a game is being played (past its start tune, not over)
    bool game_over = false; // the game-over message is up
    bool paused = false;
    bool switching = false; // the turn is being handed to the other player
    bool two_players = false;
    int start_level = 0; // the level setting, 0 = level 1
    int player = 0;
    int level = 0;            // the board of that player, 0 = level 1
    std::uint8_t pellets = 0; // power pellets left, a bit each
    std::uint32_t dots = 0;   // dots and pellets eaten on this board
    bool dying = false;
    bool board_cleared = false;
    int combo = 0; // ghosts eaten since the last power pellet
    std::array<std::uint8_t, pm::kGhostCount> ghost_mode{};
    std::array<int, pm::kGhostCount> ghost_x{};
    std::array<int, pm::kGhostCount> ghost_y{};
    int x = 0; // Pac-Man
    int y = 0;
    bool fruit_caught = false; // the score of a caught fruit is shown
    int fruit_number = 0;      // which fruit of the board has appeared last: 1 or 2
    bool extra_life = false;
    std::uint32_t score = 0;
    std::uint32_t high_score = 0;
    int lives = 0; // the spare lives of this player (the one in play is already taken off)
};

constexpr std::uint8_t kGhostEyesBit = 0x40;

// A score as the game draws it: six cells, `$10` + digit, 0 for a leading blank.
inline std::uint32_t score_at(const pm::Ram &ram, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < pm::kScoreDigits; ++i) {
        const std::uint8_t cell = ram.score_line[offset + i];
        value = value * 10 + (cell >= 0x10 && cell <= 0x19 ? cell - 0x10u : 0u);
    }
    return value;
}

// `settled` is `Machine::settled()`: false while the game is starting up or starting a new game.
inline AchievementSnapshot snapshot_of(const pm::Ram &ram, bool settled) {
    constexpr std::size_t kHighScore = 0x39; // in `score_line`
    AchievementSnapshot s;
    const int p = ram.current_player & 1;
    s.playing = settled && ram.title_state == 0 && ram.var_0029 != 0 && ram.var_0028 == 0;
    s.game_over = settled && ram.title_state == 3;
    s.paused = ram.pause_flag != 0;
    s.switching = ram.var_002b != 0;
    s.two_players = ram.two_player_flag != 0;
    s.start_level = ram.game_level;
    s.player = p;
    s.level = ram.level_count[p];
    s.pellets = ram.pellet_mask[p];
    s.dots = static_cast<std::uint32_t>(ram.dots_eaten_lo[p]) | static_cast<std::uint32_t>(ram.dots_eaten_hi[p]) << 8;
    s.dying = ram.death_phase != 0;
    s.board_cleared = ram.board_cleared != 0;
    s.combo = (ram.eaten_count + 1) & 0xFF;
    for (unsigned i = 0; i < pm::kGhostCount; ++i) {
        s.ghost_mode[i] = ram.ghost_mode[i];
        s.ghost_x[i] = ram.actor_x[i];
        s.ghost_y[i] = ram.actor_y[i];
    }
    s.x = ram.actor_x[pm::kPlayerObject];
    s.y = ram.actor_y[pm::kPlayerObject];
    s.fruit_caught = ram.var_007f != 0;
    s.fruit_number = p == 0 ? ram.var_0048 : ram.gap_0049; // `$48` + player
    s.extra_life = ram.extra_life_awarded[p] != 0;
    s.score = score_at(ram, pm::kScoreLineOffset[p]);
    s.high_score = score_at(ram, kHighScore);
    s.lives = ram.player_lives[p];
    return s;
}

// G10: the best score of earlier runs, put back as the game's high score. The one place the program writes to the
// game's memory for a feature; called once after each power-on, when the game's own start-up (which clears the six
// cells) is over. The cells are as the game writes them: `$10` + digit, blank for a leading zero.
template <class Machine> void restore_high_score(Machine &machine, std::uint32_t best) {
    if (best == 0 || best <= score_at(machine.ram(), 0x39)) {
        return;
    }
    std::uint32_t rest = best % 1000000u;
    for (std::size_t i = pm::kScoreDigits; i-- > 0;) {
        machine.poke(static_cast<std::uint16_t>(0x2000 + 0x39 + i),
                     static_cast<std::uint8_t>(rest != 0 ? 0x10 + rest % 10 : 0));
        rest /= 10;
    }
}

class Achievements {
  public:
    // One frame of the game has run. `now` (seconds since 1970) is the time given to what is earned. Not to be called
    // for the frames of an intermission.
    void step(const AchievementSnapshot &s, std::uint32_t now) {
        now_ = now;
        if (s.game_over) {
            if (watching_) {
                finish_game();
            }
            watching_ = false;
            return;
        }
        if (!s.playing) { // the title, a game that is starting, or one left unfinished
            watching_ = false;
            return;
        }
        if (!watching_) {
            game_ = Game();
            game_.assisted = s.start_level != 0;
            game_.two_players = s.two_players;
            game_.high_at_start = s.high_score;
            ++progress_.started;
            watching_ = true;
        }
        if (s.paused) {
            return;
        }
        ++progress_.play_frames;
        if (game_.frames + 1 > progress_.longest) {
            progress_.longest = game_.frames + 1;
        }
        if (++game_.frames >= kMarathonFrames) {
            unlock(Achievement::kMarathon);
        }
        if (s.score > progress_.best) {
            progress_.best = s.score;
        }
        if (s.lives > 0 && static_cast<std::uint32_t>(s.lives) > progress_.most_lives) { // (the game takes the life in play off when it starts)
            progress_.most_lives = static_cast<std::uint32_t>(s.lives);
        }
        const std::size_t p = static_cast<std::size_t>(s.player & 1);
        Board &board = game_.board[p];
        if (board.level != s.level) { // a new board for this player
            board.level = s.level;
            board.deaths = 0;
            board.fruits = 0;
            game_.pellet_seen = false;
        }
        // the first frame of a game or of a turn: nothing to compare with yet
        if (!game_.have_previous || game_.previous.player != s.player || s.switching) {
            game_.have_previous = !s.switching;
            game_.previous = s;
            return;
        }
        events(s, board);
        game_.previous = s;
    }

    const AchievementProgress &progress() const { return progress_; }
    void set_progress(const AchievementProgress &progress) { progress_ = progress; }
    bool has(Achievement a) const { return (progress_.unlocked >> static_cast<unsigned>(a) & 1u) != 0; }
    // The achievements earned since the last call, oldest first.
    std::vector<Achievement> take() {
        std::vector<Achievement> out;
        out.swap(new_);
        return out;
    }

  private:
    struct Board {
        int level = -1;
        int deaths = 0;
        unsigned fruits = 0; // which of the board's two fruits were eaten, a bit each
        int streak = 0;      // boards cleared in a row without dying
        int fruit_boards = 0;
    };
    struct Game {
        bool assisted = false;
        bool two_players = false;
        bool have_previous = false;
        bool pellet_seen = false;
        std::uint32_t frames = 0;
        std::uint32_t pellet_frame = 0;
        std::uint32_t high_at_start = 0;
        std::array<Board, pm::kPlayerCount> board{};
        AchievementSnapshot previous;
    };

    static int bits(std::uint8_t v) {
        int n = 0;
        for (unsigned i = 0; i < 4; ++i) {
            n += (v >> i) & 1;
        }
        return n;
    }

    void unlock(Achievement a) {
        if (has(a)) {
            return;
        }
        progress_.unlocked |= 1u << static_cast<unsigned>(a);
        progress_.when[static_cast<std::size_t>(a)] = now_;
        new_.push_back(a);
    }

    // The achievements of a lifetime count.
    void reached(Counter counter, std::uint32_t value) {
        for (std::size_t i = 0; i < kAchievementCount; ++i) {
            if (kAchievements[i].counter == counter && value >= kAchievements[i].target) {
                unlock(static_cast<Achievement>(i));
            }
        }
    }

    void finish_game() {
        reached(Counter::kGames, ++progress_.games);
        if (game_.two_players) {
            unlock(Achievement::kTwosCompany);
        }
    }

    void events(const AchievementSnapshot &s, Board &board) {
        const AchievementSnapshot &was = game_.previous;
        const bool same_board = s.level == was.level;
        if (s.dying && !was.dying) {
            ++progress_.deaths;
            ++board.deaths;
            board.streak = 0;
            game_.pellet_seen = false;
        }
        const bool pellet = same_board && bits(was.pellets) - bits(s.pellets) == 1;
        if (pellet) {
            unlock(Achievement::kPowerUp);
            ++progress_.pills;
            game_.pellet_seen = true;
            game_.pellet_frame = game_.frames;
        }
        // the game's count takes the power pellets with it
        if (same_board && s.dots > was.dots && s.dots - was.dots <= 2) {
            const std::uint32_t dots = s.dots - was.dots - (pellet ? 1u : 0u);
            if (dots > 0) {
                progress_.dots += dots;
                progress_.stat_dots += dots;
                unlock(Achievement::kFirstBite);
                reached(Counter::kDots, progress_.dots);
            }
        }
        ghosts_eaten(s, was);
        if (s.fruit_caught && !was.fruit_caught && s.fruit_number >= 1 && s.fruit_number <= 2) {
            if (board.fruits == 0 && ++board.fruit_boards >= 3) {
                unlock(Achievement::kFruitSalad);
            }
            board.fruits |= 1u << static_cast<unsigned>(s.fruit_number - 1);
            if (board.fruits == 3u) {
                unlock(Achievement::kSecondHelping);
            }
        }
        if (s.board_cleared && !was.board_cleared && board.deaths == 0) {
            unlock(Achievement::kCleanSweep);
            if (++board.streak >= 3) {
                unlock(Achievement::kSurvivor);
            }
        }
        if (!game_.assisted) {
            score_and_level(s, was);
        }
    }

    void ghosts_eaten(const AchievementSnapshot &s, const AchievementSnapshot &was) {
        for (unsigned i = 0; i < pm::kGhostCount; ++i) {
            if ((s.ghost_mode[i] & kGhostEyesBit) == 0 || (was.ghost_mode[i] & kGhostEyesBit) != 0) {
                continue;
            }
            ++progress_.stat_ghosts;
            reached(Counter::kGhosts, ++progress_.ghosts);
            unlock(Achievement::kGhostBuster);
            if (s.combo >= 2 && s.combo <= 4) {
                unlock(Achievement::kDoubleTrouble);
            }
            if (s.combo >= 3 && s.combo <= 4) {
                unlock(Achievement::kTripleThreat);
            }
            if (s.combo == 4) {
                unlock(Achievement::kGhostSweep);
            }
            if (game_.pellet_seen && game_.frames - game_.pellet_frame <= kQuickFrames) {
                unlock(Achievement::kQuickDraw);
            }
            for (unsigned j = 0; j < pm::kGhostCount; ++j) { // another ghost that can still catch Pac-Man
                const int dx = s.ghost_x[j] - s.x, dy = s.ghost_y[j] - s.y;
                if (j != i && s.ghost_mode[j] == pm::ghost_mode::kNormal && dx >= -kCloseX && dx <= kCloseX &&
                    dy >= -kCloseY && dy <= kCloseY) {
                    unlock(Achievement::kCloseCall);
                }
            }
        }
    }

    void score_and_level(const AchievementSnapshot &s, const AchievementSnapshot &was) {
        if (s.extra_life && !was.extra_life) {
            unlock(Achievement::kBonusLife);
        }
        if (s.score >= 50000) {
            unlock(Achievement::kHighRoller);
        }
        if (s.score >= 100000) {
            unlock(Achievement::kSixFigures);
        }
        if (s.score >= 250000) {
            unlock(Achievement::kArcadeLegend);
        }
        if (game_.high_at_start >= kRecordAtLeast && s.score > game_.high_at_start) {
            unlock(Achievement::kNewRecord);
        }
        const int level = s.level + 1;
        if (level >= 3) {
            unlock(Achievement::kWarmingUp);
        }
        if (level >= 5) {
            unlock(Achievement::kFiveAlive);
        }
        if (level >= 8) {
            unlock(Achievement::kVeteran);
        }
        if (level >= 12) {
            unlock(Achievement::kUnstoppable);
        }
    }

    AchievementProgress progress_;
    Game game_;
    bool watching_ = false;
    std::uint32_t now_ = 0;
    std::vector<Achievement> new_;
};

} // namespace pm::app
