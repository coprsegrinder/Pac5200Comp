// The achievements (Step 68): each from made-up states of the game, and the snapshot taken from the RAM.
#include <cstdint>
#include <cstdio>

#include "../src/port/app/achievements.hpp"
#include "pm_test.hpp"

using pm::app::Achievement;
using pm::app::AchievementProgress;
using pm::app::Achievements;
using pm::app::AchievementSnapshot;

namespace {

constexpr std::uint8_t kNormal = 0x02, kFright = 0x82, kEyes = 0x42;

// A one-player game at level 1 in play, nothing happening.
AchievementSnapshot quiet() {
    AchievementSnapshot s;
    s.playing = true;
    s.pellets = 0x0F;
    s.x = 0x7C;
    s.y = 0xA4;
    for (unsigned i = 0; i < 4; ++i) {
        s.ghost_mode[i] = kNormal;
        s.ghost_x[i] = 0x30;
        s.ghost_y[i] = 0x24;
    }
    return s;
}

// The tracker has seen two quiet frames, so that the next one can hold an event.
struct Run {
    Achievements a;
    AchievementSnapshot s = quiet();
    explicit Run(const AchievementSnapshot &first = quiet()) : s(first) {
        step();
        step();
    }
    void step() { a.step(s, 1000); }
    bool has(Achievement x) const { return a.has(x); }
};

void die(Run &r) {
    r.s.dying = true;
    r.step();
    r.s.dying = false;
    r.step();
}

// The board is cleared and the next one begins.
void clear_board(Run &r) {
    r.s.board_cleared = true;
    r.step();
    r.s.board_cleared = false;
    ++r.s.level;
    r.s.dots = 0;
    r.s.pellets = 0x0F;
    r.step();
}

void eat_fruit(Run &r, int number) {
    r.s.fruit_number = number;
    r.s.fruit_caught = true;
    r.step();
    r.s.fruit_caught = false;
    r.step();
}

// Ghost `i` is eaten as the `combo`th since the pellet.
void eat_ghost(Run &r, unsigned i, int combo) {
    r.s.ghost_mode[i] = kFright;
    r.step();
    r.s.ghost_mode[i] = kEyes;
    r.s.combo = combo;
    r.step();
}

} // namespace

PM_TEST(the_list_has_27_entries_with_short_texts) {
    PM_CHECK(pm::app::kAchievementCount == 27);
    unsigned hidden = 0;
    for (const auto &d : pm::app::kAchievements) {
        std::size_t name = 0, desc = 0;
        while (d.name[name] != '\0') {
            ++name;
        }
        while (d.desc[desc] != '\0') {
            ++desc;
        }
        PM_CHECK(name > 0 && name <= 20 && desc > 0 && desc <= 40);
        hidden += d.hidden ? 1u : 0u;
    }
    PM_CHECK(hidden == 2);
}

PM_TEST(a_quiet_game_earns_nothing) {
    Run r;
    for (int i = 0; i < 100; ++i) {
        r.step();
    }
    PM_CHECK(r.a.progress().unlocked == 0 && r.a.take().empty());
}

PM_TEST(the_statistics_of_a_game_are_counted_and_kept_over_games) {   // G9
    Run r;   // Run() has played 2 frames
    PM_CHECK(r.a.progress().started == 1 && r.a.progress().play_frames == 2 && r.a.progress().longest == 2);
    r.s.pellets = 0x0E;
    r.s.dots = 1;
    r.step();
    r.s.dots = 2;
    r.s.score = 30;
    r.s.lives = 3;
    r.step();
    die(r);
    eat_ghost(r, 0, 1);
    const AchievementProgress& p = r.a.progress();
    PM_CHECK(p.pills == 1 && p.dots == 1 && p.deaths == 1 && p.ghosts == 1);
    PM_CHECK(p.best == 30 && p.most_lives == 3);
    PM_CHECK(p.play_frames == 8 && p.longest == 8);
    r.s.paused = true;   // a paused frame is not play time
    r.step();
    PM_CHECK(r.a.progress().play_frames == 8);
    r.s.paused = false;
    r.s.playing = false;
    r.s.game_over = true;
    r.step();
    PM_CHECK(r.a.progress().games == 1 && r.a.progress().started == 1);
    // a second game: games started 2, the longest stays the longer one, the totals add up
    Achievements again;
    again.set_progress(r.a.progress());
    AchievementSnapshot s = quiet();
    again.step(s, 1000);
    again.step(s, 1000);
    PM_CHECK(again.progress().started == 2 && again.progress().play_frames == 10 && again.progress().longest == 8);
}

PM_TEST(a_dot_is_counted_and_a_pellet_is_not_a_dot) {
    Run r;
    r.s.pellets = 0x0E;
    r.s.dots = 1;
    r.step();
    PM_CHECK(r.has(Achievement::kPowerUp) && !r.has(Achievement::kFirstBite) && r.a.progress().dots == 0);
    r.s.dots = 2;
    r.step();
    PM_CHECK(r.has(Achievement::kFirstBite) && r.a.progress().dots == 1);
    PM_CHECK(r.a.progress().when[static_cast<std::size_t>(Achievement::kFirstBite)] == 1000);
    const auto earned = r.a.take();
    PM_CHECK(earned.size() == 2 && earned[0] == Achievement::kPowerUp && r.a.take().empty());
    r.s.dots = 200; // a jump (not eating) is not counted
    r.step();
    r.s.dots = 0;
    r.step();
    PM_CHECK(r.a.progress().dots == 1);
}

PM_TEST(the_lifetime_counts_reach_their_achievements) {
    Run r;
    AchievementProgress p;
    p.dots = 999;
    p.ghosts = 99;
    r.a.set_progress(p);
    r.s.dots = 1;
    r.step();
    PM_CHECK(r.has(Achievement::kDotCollector) && !r.has(Achievement::kDotHoarder));
    eat_ghost(r, 0, 1);
    PM_CHECK(r.has(Achievement::kGhostHunter) && r.a.progress().ghosts == 100);
    p = r.a.progress();
    p.dots = 9999;
    r.a.set_progress(p);
    r.s.dots = 2;
    r.step();
    PM_CHECK(r.has(Achievement::kDotHoarder));
}

PM_TEST(ghosts_with_one_pellet) {
    Run r;
    eat_ghost(r, 0, 1);
    PM_CHECK(r.has(Achievement::kGhostBuster) && !r.has(Achievement::kDoubleTrouble));
    eat_ghost(r, 1, 2);
    PM_CHECK(r.has(Achievement::kDoubleTrouble) && !r.has(Achievement::kTripleThreat));
    eat_ghost(r, 2, 3);
    PM_CHECK(r.has(Achievement::kTripleThreat) && !r.has(Achievement::kGhostSweep));
    eat_ghost(r, 3, 4);
    PM_CHECK(r.has(Achievement::kGhostSweep) && r.a.progress().ghosts == 4);
    r.step(); // eyes that stay eyes are not eaten again
    PM_CHECK(r.a.progress().ghosts == 4);
}

PM_TEST(close_call_needs_a_dangerous_ghost_nearby) {
    const auto call = [](std::uint8_t mode, int dx, int dy) {
        Run r;
        r.s.ghost_mode[1] = mode;
        r.s.ghost_x[1] = r.s.x + dx;
        r.s.ghost_y[1] = r.s.y + dy;
        eat_ghost(r, 0, 1);
        return r.has(Achievement::kCloseCall);
    };
    PM_CHECK(call(kNormal, 8, 16) && call(kNormal, -8, -16));
    PM_CHECK(!call(kNormal, 9, 0) && !call(kNormal, 0, 17) && !call(kNormal, -9, 0) && !call(kNormal, 0, -17));
    PM_CHECK(!call(kFright, 4, 0) && !call(kEyes, 4, 0) && !call(0x00, 4, 0));
}

PM_TEST(quick_draw_is_within_two_seconds_of_the_pellet) {
    const auto draw = [](int wait, bool died) {
        Run r;
        r.s.pellets = 0x0E;
        r.step();
        if (died) {
            die(r);
        }
        for (int i = 0; i < wait; ++i) {
            r.step();
        }
        eat_ghost(r, 0, 1); // two frames
        return r.has(Achievement::kQuickDraw);
    };
    PM_CHECK(draw(118, false) && !draw(119, false) && !draw(0, true));
}

PM_TEST(clean_sweep_and_survivor) {
    Run r;
    die(r);
    clear_board(r);
    PM_CHECK(!r.has(Achievement::kCleanSweep));
    clear_board(r);
    clear_board(r);
    PM_CHECK(r.has(Achievement::kCleanSweep) && !r.has(Achievement::kSurvivor));
    die(r); // ends the run of boards
    clear_board(r);
    clear_board(r);
    clear_board(r);
    PM_CHECK(!r.has(Achievement::kSurvivor));
    clear_board(r);
    PM_CHECK(r.has(Achievement::kSurvivor));
}

PM_TEST(the_fruits) {
    Run r;
    eat_fruit(r, 1);
    clear_board(r);
    eat_fruit(r, 2);
    PM_CHECK(!r.has(Achievement::kSecondHelping)); // one fruit on each of two boards
    clear_board(r);
    PM_CHECK(!r.has(Achievement::kFruitSalad));
    eat_fruit(r, 1);
    PM_CHECK(r.has(Achievement::kFruitSalad));
    eat_fruit(r, 1);
    PM_CHECK(!r.has(Achievement::kSecondHelping)); // the same fruit twice
    eat_fruit(r, 2);
    PM_CHECK(r.has(Achievement::kSecondHelping));

    Run two; // two fruits of one board are one board
    eat_fruit(two, 1);
    eat_fruit(two, 2);
    clear_board(two);
    eat_fruit(two, 1);
    PM_CHECK(!two.has(Achievement::kFruitSalad));
}

PM_TEST(score_level_and_extra_life) {
    Run r;
    r.s.extra_life = true;
    r.s.score = 49990;
    r.step();
    PM_CHECK(r.has(Achievement::kBonusLife) && !r.has(Achievement::kHighRoller));
    r.s.score = 100000;
    r.step();
    PM_CHECK(r.has(Achievement::kHighRoller) && r.has(Achievement::kSixFigures) && !r.has(Achievement::kArcadeLegend));
    r.s.score = 250000;
    r.step();
    PM_CHECK(r.has(Achievement::kArcadeLegend) && !r.has(Achievement::kNewRecord)); // no record to beat
    clear_board(r);
    PM_CHECK(!r.has(Achievement::kWarmingUp));
    clear_board(r);
    PM_CHECK(r.has(Achievement::kWarmingUp) && !r.has(Achievement::kFiveAlive)); // level 3
    for (int i = 0; i < 2; ++i) {
        clear_board(r);
    }
    PM_CHECK(r.has(Achievement::kFiveAlive) && !r.has(Achievement::kVeteran));
    for (int i = 0; i < 3; ++i) {
        clear_board(r);
    }
    PM_CHECK(r.has(Achievement::kVeteran) && !r.has(Achievement::kUnstoppable));
    for (int i = 0; i < 4; ++i) {
        clear_board(r);
    }
    PM_CHECK(r.has(Achievement::kUnstoppable));
}

PM_TEST(new_record_beats_a_high_score_of_a_thousand_or_more) {
    const auto record = [](std::uint32_t high, std::uint32_t score) {
        AchievementSnapshot first = quiet();
        first.high_score = high;
        Run r(first);
        r.s.score = score;
        r.s.high_score = score > high ? score : high; // the game raises its high score at once
        r.step();
        return r.has(Achievement::kNewRecord);
    };
    PM_CHECK(record(1000, 1010) && !record(1000, 1000) && !record(990, 5000));
}

PM_TEST(a_game_started_above_level_1_earns_no_score_or_level_achievement) {
    AchievementSnapshot first = quiet();
    first.start_level = 2;
    first.level = 12;
    first.high_score = 2000;
    Run r(first);
    r.s.score = 300000;
    r.s.extra_life = true;
    r.s.dots = 1;
    r.step();
    PM_CHECK(r.has(Achievement::kFirstBite));
    for (std::size_t i = 0; i < pm::app::kAchievementCount; ++i) {
        PM_CHECK(!pm::app::kAchievements[i].level_one || !r.has(static_cast<Achievement>(i)));
    }
    r.s.playing = false;
    r.step();
    r.s = quiet(); // the next game, from level 1, counts again
    r.step();
    r.step();
    r.s.score = 50000;
    r.step();
    PM_CHECK(r.has(Achievement::kHighRoller));
}

PM_TEST(marathon_does_not_count_the_pause) {
    Run r; // two frames so far
    r.s.paused = true;
    for (std::uint32_t i = 0; i < pm::app::kMarathonFrames; ++i) {
        r.step();
    }
    r.s.paused = false;
    for (std::uint32_t i = 3; i < pm::app::kMarathonFrames; ++i) {
        r.step();
    }
    PM_CHECK(!r.has(Achievement::kMarathon));
    r.step();
    PM_CHECK(r.has(Achievement::kMarathon));
}

PM_TEST(finished_games_are_counted_once_and_abandoned_ones_not) {
    Run r;
    r.s.playing = false; // left for the title, or restarted
    r.step();
    PM_CHECK(r.a.progress().games == 0);
    for (int game = 1; game <= 10; ++game) {
        r.s = quiet();
        r.step();
        r.s.playing = false;
        r.s.game_over = true;
        r.step();
        r.step();
        r.step();
        PM_CHECK(r.a.progress().games == static_cast<std::uint32_t>(game));
        PM_CHECK(r.has(Achievement::kRegular) == (game == 10));
    }
    PM_CHECK(!r.has(Achievement::kTwosCompany));
    r.s = quiet();
    r.s.two_players = true;
    r.step();
    r.s.playing = false;
    r.s.game_over = true;
    r.step();
    PM_CHECK(r.has(Achievement::kTwosCompany));
}

PM_TEST(a_change_of_turn_is_not_an_event_and_each_player_has_a_board) {
    AchievementSnapshot first = quiet();
    first.two_players = true;
    Run r(first);
    die(r); // player 1
    r.s.switching = true;
    r.s.player = 1;
    r.s.dots = 1; // the other player's counts differ: nothing is eaten
    r.s.pellets = 0x07;
    r.step();
    r.s.switching = false;
    r.step();
    r.step();
    PM_CHECK(r.a.progress().unlocked == 0 && r.a.progress().dots == 0);
    r.s.board_cleared = true; // player 2 has not died on the board
    r.step();
    PM_CHECK(r.has(Achievement::kCleanSweep));

    Run back(first); // player 1 comes back to a board with a death on it
    die(back);
    back.s.player = 1;
    back.step();
    back.step();
    back.s.player = 0;
    back.step();
    back.step();
    back.s.board_cleared = true;
    back.step();
    PM_CHECK(!back.has(Achievement::kCleanSweep));
}

PM_TEST(the_snapshot_is_read_from_the_ram) {
    static pm::Ram ram{};
    ram.var_0029 = 1;
    ram.current_player = 1;
    ram.level_count[1] = 4;
    ram.dots_eaten_lo[1] = 2;
    ram.dots_eaten_hi[1] = 1;
    ram.eaten_count = 0xFF;
    ram.gap_0049 = 2;
    ram.actor_x[4] = 100;
    ram.player_lives[1] = 3;
    const std::uint8_t digits[6] = {0x00, 0x11, 0x12, 0x13, 0x14, 0x10};
    for (unsigned i = 0; i < 6; ++i) {
        ram.score_line[0x47 + i] = digits[i];
        ram.score_line[0x39 + i] = digits[i];
    }
    AchievementSnapshot s = pm::app::snapshot_of(ram, true);
    PM_CHECK(s.playing && !s.game_over && s.player == 1 && s.level == 4 && s.dots == 258 && s.combo == 0);
    PM_CHECK(s.score == 12340 && s.high_score == 12340 && s.fruit_number == 2 && s.x == 100 && s.lives == 3);
    PM_CHECK(!pm::app::snapshot_of(ram, false).playing);
    PM_CHECK(!s.board_cleared);
    ram.board_cleared = 1;
    PM_CHECK(pm::app::snapshot_of(ram, true).board_cleared);
    ram.board_cleared = 0;
    ram.title_state = 3;
    s = pm::app::snapshot_of(ram, true);
    PM_CHECK(!s.playing && s.game_over);
}

PM_TEST(the_list_of_27_is_as_it_was_approved_word_for_word) {
    // pinned: the names, the descriptions, which are hidden, which count what to what number, which are of level 1 only
    std::uint64_t h = 1469598103934665603ULL;
    const auto mix = [&h](unsigned v) { h = (h ^ v) * 1099511628211ULL; };
    for (const pm::app::AchievementDef &def : pm::app::kAchievements) {
        for (const char *text : {def.name, def.desc}) {
            for (const char *c = text; *c != 0; ++c) {
                mix(static_cast<unsigned char>(*c));
            }
            mix(0);
        }
        mix(def.hidden ? 1u : 0u);
        mix(static_cast<unsigned>(def.counter));
        mix(def.target);
        mix(def.level_one ? 1u : 0u);
    }
    if (h != 0xde961bc5ffbe0369ULL) {
        std::printf("  the list: %016llx\n", static_cast<unsigned long long>(h));
    }
    PM_CHECK(h == 0xde961bc5ffbe0369ULL);
}

int main() { return pmt::run_all(); }
