// The rumble (Step 66): which changes of the game are events, the effects' strengths and lengths, the setting.
#include <cstdint>
#include <cstdio>

#include "../src/port/app/haptics.hpp"
#include "pm_test.hpp"

using pm::app::at_level;
using pm::app::ds5_rumble_report;
using pm::app::Ds5Report;
using pm::app::Haptics;
using pm::app::HapticsSnapshot;
using pm::app::Rumble;

namespace {

HapticsSnapshot quiet() {
    HapticsSnapshot s;
    s.pellets = 0x0F;
    return s;
}

// The frames for which the motors run from this state on, the first one included.
int run_length(Haptics &h, const HapticsSnapshot &s) {
    int n = 0;
    while (n < 1000 && h.step(s) != Rumble()) {
        ++n;
    }
    return n;
}

bool event_gives(const HapticsSnapshot &before, const HapticsSnapshot &after, int strong, int weak, int frames) {
    Haptics h;
    h.step(before);
    Haptics again = h;
    const Rumble first = h.step(after);
    return first.strong == strong && first.weak == weak && run_length(again, after) == frames;
}

} // namespace

PM_TEST(nothing_rumbles_in_a_quiet_game_or_on_the_first_state_seen) {
    Haptics h;
    HapticsSnapshot s = quiet();
    s.dying = true; // seen first like this: not an event
    PM_CHECK(h.step(s) == Rumble() && h.step(s) == Rumble());
    PM_CHECK(h.step(quiet()) == Rumble() && h.step(quiet()) == Rumble());
}

PM_TEST(each_event_has_its_strength_and_length) {
    HapticsSnapshot s = quiet();
    s.pellets = 0x0B;
    PM_CHECK(event_gives(quiet(), s, 140, 230, 22));
    s = quiet();
    s.eaten[2] = true;
    PM_CHECK(event_gives(quiet(), s, 230, 255, 28));
    s = quiet();
    s.dying = true;
    PM_CHECK(event_gives(quiet(), s, 255, 255, 80));
    s = quiet();
    s.extra_life = true;
    PM_CHECK(event_gives(quiet(), s, 180, 230, 36));
    s = quiet();
    s.board_cleared = true;
    PM_CHECK(event_gives(quiet(), s, 220, 220, 44));
}

PM_TEST(an_effect_holds_then_falls_over_its_last_quarter) {
    Haptics h;
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.dying = true;
    for (int i = 0; i < 60; ++i) { // 80 frames: 60 full
        PM_CHECK(h.step(s).strong == 255);
    }
    int last = 255;
    for (int i = 60; i < 80; ++i) {
        const int now = h.step(s).strong;
        PM_CHECK(now <= last && now > 0);
        last = now;
    }
    PM_CHECK(last < 40 && h.step(s) == Rumble());
}

PM_TEST(a_state_that_goes_back_and_a_change_of_turn_are_not_events) {
    Haptics h;
    HapticsSnapshot s = quiet();
    s.pellets = 0;
    s.eaten[0] = s.dying = s.extra_life = s.board_cleared = true;
    h.step(s);
    PM_CHECK(h.step(quiet()) == Rumble()); // the next board, the next life: everything back
    HapticsSnapshot other = s;
    other.player = 1;
    PM_CHECK(h.step(other) == Rumble());
}

PM_TEST(effects_together_give_the_stronger_of_each_motor_and_a_second_ghost_starts_again) {
    Haptics h;
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.pellets = 0x0E;
    s.board_cleared = true;
    const Rumble both = h.step(s);
    PM_CHECK(both.strong == 220 && both.weak == 230);
    Haptics g;
    g.step(quiet());
    s = quiet();
    s.eaten[0] = true;
    for (int i = 0; i < 20; ++i) {
        g.step(s);
    }
    s.eaten[1] = true;
    PM_CHECK(run_length(g, s) == 28);
}

PM_TEST(rest_stops_the_motors_and_forgets_the_last_state) {
    Haptics h;
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.dying = true;
    h.step(s);
    h.rest();
    PM_CHECK(h.step(s) == Rumble()); // the death's effect is gone
    h.step(quiet());
    h.rest();
    PM_CHECK(h.step(s) == Rumble()); // and what changed while the game stood still is not an event
}

PM_TEST(the_setting_is_off_light_or_heavy) {
    const Rumble r = {200, 255};
    PM_CHECK(at_level(r, 0) == Rumble());
    PM_CHECK((at_level(r, 1) == Rumble{80, 102}));
    PM_CHECK(at_level(r, 2) == r);
}

PM_TEST(with_two_pads_only_the_pad_of_the_player_in_turn_rumbles) {
    using pm::app::pad_rumbles;
    PM_CHECK(pad_rumbles(0, 0, 2) && !pad_rumbles(1, 0, 2));
    PM_CHECK(!pad_rumbles(0, 1, 2) && pad_rumbles(1, 1, 2));
    PM_CHECK(pad_rumbles(0, 1, 1) && pad_rumbles(1, 0, 1)); // a single pad serves both players
    // the keyboard is player 1: neither of two pads on its turn, both on player 2's; a single pad as always
    PM_CHECK(!pad_rumbles(0, 0, 2, true) && !pad_rumbles(1, 0, 2, true));
    PM_CHECK(pad_rumbles(0, 1, 2, true) && pad_rumbles(1, 1, 2, true) && pad_rumbles(0, 0, 1, true));
}

PM_TEST(a_change_of_turn_stops_what_the_last_turn_started) {
    Haptics h;
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.dying = true;
    PM_CHECK(h.step(s) != Rumble());
    HapticsSnapshot other = quiet();
    other.player = 1;
    PM_CHECK(h.step(other) == Rumble());
}

namespace {

using pm::app::Colour;
using pm::app::pad_colour;
using pm::app::Standing;

} // namespace

PM_TEST(the_light_is_yellow_blue_while_a_ghost_is_and_white_for_a_ghost_eaten) {
    Haptics h;
    PM_CHECK(h.colour() == pm::app::kLightYellow);
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.frightened = true;
    h.step(s);
    PM_CHECK(h.colour() == pm::app::kLightBlue);
    s.eaten[0] = true;
    for (int i = 0; i < 12; ++i) {
        h.step(s);
        PM_CHECK(h.colour() == pm::app::kLightWhite);
    }
    h.step(s);
    PM_CHECK(h.colour() == pm::app::kLightBlue);
    h.step(quiet());
    PM_CHECK(h.colour() == pm::app::kLightYellow);
}

PM_TEST(a_death_is_red_and_fades_back_to_yellow) {
    Haptics h;
    h.step(quiet());
    HapticsSnapshot s = quiet();
    s.dying = true;
    h.step(s);
    PM_CHECK((h.colour() == Colour{255, 0, 0}));
    int last = 0;
    for (int i = 1; i < 80; ++i) {
        h.step(s);
        PM_CHECK(h.colour().r == 255 && h.colour().b == 0 && h.colour().g >= last);
        last = h.colour().g;
        PM_CHECK(i > 50 || last == 0); // held red before it fades
    }
    PM_CHECK(last > 180);
    h.step(s);
    PM_CHECK(h.colour() == pm::app::kLightYellow);
    h.step(quiet());
    h.step(s);
    h.rest();
    PM_CHECK(h.colour() == pm::app::kLightYellow);
}

PM_TEST(the_waiting_players_light_is_dark_and_the_menu_dims_both) {
    const Colour red = {255, 0, 0};
    PM_CHECK(pad_colour(Standing::kPlaying, red, 0, 0, 2) == red);
    PM_CHECK(pad_colour(Standing::kPlaying, red, 1, 0, 2) == Colour());
    PM_CHECK(pad_colour(Standing::kPlaying, red, 0, 1, 2) == Colour());
    PM_CHECK(pad_colour(Standing::kPlaying, red, 1, 0, 1) == red); // a single pad serves both
    PM_CHECK(pad_colour(Standing::kGamePaused, red, 0, 0, 2) == pm::app::kLightPaused);
    PM_CHECK(pad_colour(Standing::kGamePaused, red, 1, 0, 2) == Colour());
    PM_CHECK(pad_colour(Standing::kMenu, red, 1, 0, 2) == pm::app::kLightPaused);
    PM_CHECK(pad_colour(Standing::kTitle, red, 1, 0, 2) == pm::app::kLightYellow);
}

PM_TEST(the_light_bar_setting_is_off_light_or_heavy) {
    const Colour c = {200, 100, 40};
    PM_CHECK(at_level(c, 0) == Colour());
    PM_CHECK((at_level(c, 1) == Colour{70, 35, 14}));
    PM_CHECK(at_level(c, 2) == c);
}

PM_TEST(a_dualsense_report_carries_both_motors_and_is_empty_to_stop) {
    const Ds5Report on = ds5_rumble_report(Rumble{230, 255});
    PM_CHECK(on[0] == 0x03 && on[2] == 255 && on[3] == 230);
    for (std::size_t i = 4; i < on.size(); ++i) {
        PM_CHECK(on[i] == 0); // no light or other order goes with it
    }
    PM_CHECK(ds5_rumble_report(Rumble()) == Ds5Report{});
}

namespace {

std::uint64_t mix(std::uint64_t h, unsigned v) { return (h ^ v) * 1099511628211ULL; }

// Every frame's motors and light of a scripted game, as one number: the strengths, lengths and colours of all the
// effects, pinned (they were chosen with the user's pads and approved; a change of any of them must be meant).
std::uint64_t sequence(int script) {
    Haptics h;
    std::uint64_t sum = 1469598103934665603ULL;
    HapticsSnapshot s = quiet();
    h.step(s);
    for (int frame = 0; frame < 200; ++frame) {
        HapticsSnapshot now = s;
        const bool at = frame == 3;
        switch (script) {
        case 0:
            now.pellets = at || frame > 3 ? 0x0B : 0x0F; // a power pellet
            break;
        case 1:
            now.frightened = frame >= 3 && frame < 120; // blue for a time
            now.eaten[1] = at || (frame > 3 && frame < 60);
            break;
        case 2:
            now.dying = frame >= 3 && frame < 150; // a death
            break;
        case 3:
            now.extra_life = frame >= 3;
            break;
        case 4:
            now.board_cleared = frame >= 3;
            break;
        case 5:
            if (at) {
                h.achievement();
            }
            break;
        case 6: // a death, and an achievement while it is red, and a ghost eaten after
            now.dying = frame >= 3 && frame < 150;
            now.eaten[0] = frame >= 100;
            if (frame == 20) {
                h.achievement();
            }
            break;
        default:
            break;
        }
        const Rumble r = h.step(now);
        sum = mix(mix(sum, r.strong), r.weak);
        sum = mix(mix(mix(sum, h.colour().r), h.colour().g), h.colour().b);
    }
    return sum;
}

} // namespace

PM_TEST(the_effects_and_the_light_of_every_scripted_game_are_as_they_were_approved) {
    // pinned: made by running the scripts once (the checks above say what each number stands for)
    static const std::uint64_t pinned[7] = {0x21e38139039a1fabULL, 0x8aa11241b9b5dbe0ULL, 0x6242e9aaa8bd43edULL,
                                            0x80e12471674d99cfULL, 0xa4e6f5185301f51bULL, 0x603fe2baaae217b5ULL,
                                            0xcfa9ea35261f0f30ULL};
    for (int script = 0; script < 7; ++script) {
        const std::uint64_t now = sequence(script);
        if (now != pinned[script]) {
            std::printf("  script %d: %016llx, pinned %016llx\n", script, static_cast<unsigned long long>(now),
                        static_cast<unsigned long long>(pinned[script]));
        }
        PM_CHECK(now == pinned[script]);
    }
    // the colours the pads show in each state of the program, at each level of the setting
    std::uint64_t sum = 1469598103934665603ULL;
    for (int standing = 0; standing < 4; ++standing) {
        for (int place = 0; place < 2; ++place) {
            for (int player = 0; player < 2; ++player) {
                for (int connected = 0; connected < 3; ++connected) {
                    for (int keys = 0; keys < 2; ++keys) {
                        const pm::app::Colour c =
                            pm::app::pad_colour(static_cast<pm::app::Standing>(standing), pm::app::kLightBlue, place,
                                                player, connected, keys != 0);
                        for (int level = 0; level < 3; ++level) {
                            const pm::app::Colour d = pm::app::at_level(c, level);
                            sum = mix(mix(mix(sum, d.r), d.g), d.b);
                        }
                    }
                }
            }
        }
    }
    if (sum != 0x3fe5379a7cc535dbULL) {
        std::printf("  pad colours: %016llx\n", static_cast<unsigned long long>(sum));
    }
    PM_CHECK(sum == 0x3fe5379a7cc535dbULL);
    PM_CHECK(pm::app::kLightYellow != pm::app::kLightBlue && !(pm::app::kLightBlue != pm::app::kLightBlue));
}

int main() { return pmt::run_all(); }

PM_TEST(an_achievement_gives_one_short_pulse_and_a_second_and_a_half_of_gold) {
    Haptics h;
    h.step(quiet());
    h.achievement();
    int pulse = 0, gold = 0, pale = 0;
    for (int i = 0; i < 120; ++i) {
        const Rumble r = h.step(quiet());
        if (i == 0) {
            PM_CHECK((r == Rumble{110, 170}));
        }
        pulse += r != Rumble() ? 1 : 0;
        gold += h.colour() == pm::app::kLightGold ? 1 : 0;
        pale += h.colour() == pm::app::kLightPaleGold ? 1 : 0;
    }
    PM_CHECK(pulse == 16 && gold + pale == 90 && gold >= 40 && pale >= 40);
    PM_CHECK(h.colour() == pm::app::kLightYellow);
}

PM_TEST(a_deaths_red_goes_before_the_gold_and_rest_or_a_change_of_player_ends_it) {
    const auto is_gold = [](const Haptics &h) {
        return h.colour() == pm::app::kLightGold || h.colour() == pm::app::kLightPaleGold;
    };
    Haptics h;
    HapticsSnapshot s = quiet();
    h.step(s);
    s.dying = true;
    h.achievement();
    for (int i = 0; i < 80; ++i) { // the frames of a death's red
        h.step(s);
        PM_CHECK(!is_gold(h));
    }
    int gold = 0;
    for (int i = 0; i < 120; ++i) {
        h.step(s);
        gold += is_gold(h) ? 1 : 0;
    }
    PM_CHECK(gold == 90); // none of it was lost behind the red
    h.achievement();
    h.rest();
    h.step(quiet());
    PM_CHECK(!is_gold(h));
    h.achievement();
    h.step(quiet());
    PM_CHECK(is_gold(h));
    HapticsSnapshot other = quiet();
    other.player = 1;
    PM_CHECK(h.step(other) == Rumble() && !is_gold(h));
}
