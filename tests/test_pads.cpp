// The gamepads (Step 65): the keys their buttons send, the one-second RESET, the two places and their sticks, plugging
// in and out, and a button held while the menu closes.
#include "../src/port/app/pads.hpp"
#include "pm_test.hpp"

using namespace pm::app;

namespace {

constexpr std::uint8_t kNone = Pads::kNone;

bool is(const pm::hw::Stick &s, bool left, bool right, bool up, bool down) {
    return s.left == left && s.right == right && s.up == up && s.down == down;
}
bool centred(const pm::hw::Stick &s) { return is(s, false, false, false, false); }

} // namespace

PM_TEST(buttons_send_their_keypad_keys_once_a_press) {
    Pads pads;
    PM_CHECK(pads.connect(7) == 0);
    PM_CHECK(pads.set(0, PadInput::kStart, true, true) == 0x0C);
    PM_CHECK(pads.set(0, PadInput::kStart, true, true) == kNone); // still down: no second key
    PM_CHECK(pads.set(0, PadInput::kStart, false, true) == kNone);
    PM_CHECK(pads.set(0, PadInput::kStart, true, true) == 0x0C);
    PM_CHECK(pads.set(0, PadInput::kPause, true, true) == 0x0D);
    PM_CHECK(pads.set(0, PadInput::kPlayers, true, true) == 0x0A);
    PM_CHECK(pads.set(0, PadInput::kLevel, true, true) == 0x0B);
    PM_CHECK(pads.set(0, PadInput::kReset, true, true) == kNone); // not at once
    PM_CHECK(pads.set(0, PadInput::kDpadLeft, true, true) == kNone);
    PM_CHECK(pads.set(0, PadInput::kStickUp, true, true) == kNone);
    PM_CHECK(pads.set(-1, PadInput::kStart, true, true) == kNone && pads.set(2, PadInput::kStart, true, true) == kNone);
}

PM_TEST(nothing_is_sent_while_the_menu_is_open) {
    Pads pads;
    pads.connect(1);
    for (PadInput i : {PadInput::kStart, PadInput::kPause, PadInput::kPlayers, PadInput::kLevel}) {
        PM_CHECK(pads.set(0, i, true, false) == kNone);
        PM_CHECK(pads.set(0, i, true, true) == kNone); // pressed in the menu: not a new press afterwards
    }
}

PM_TEST(reset_is_sent_after_one_second_and_only_once) {
    Pads pads;
    pads.connect(1);
    pads.set(0, PadInput::kReset, true, true);
    for (int i = 1; i < Pads::kResetHoldFrames; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
    PM_CHECK(Pads::kResetHoldFrames == 60);
    PM_CHECK(pads.tick() == 0x0E);
    for (int i = 0; i < 200; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
    // let go too early: the second starts again
    pads.set(0, PadInput::kReset, false, true);
    pads.set(0, PadInput::kReset, true, true);
    for (int i = 0; i < 59; ++i) {
        pads.tick();
    }
    pads.set(0, PadInput::kReset, false, true);
    pads.set(0, PadInput::kReset, true, true);
    for (int i = 0; i < 59; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
    PM_CHECK(pads.tick() == 0x0E);
}

PM_TEST(the_dpad_and_the_stick_move_and_do_not_undo_each_other) {
    Pads pads;
    pads.connect(1);
    pads.set(0, PadInput::kDpadLeft, true, true);
    PM_CHECK(is(pads.stick(0), true, false, false, false));
    pads.set(0, PadInput::kStickLeft, false, true); // the stick at rest says nothing about the d-pad
    PM_CHECK(is(pads.stick(0), true, false, false, false));
    pads.set(0, PadInput::kStickUp, true, true);
    PM_CHECK(is(pads.stick(0), true, false, true, false));
    pads.set(0, PadInput::kDpadLeft, false, true);
    pads.set(0, PadInput::kStickUp, false, true);
    pads.set(0, PadInput::kStickRight, true, true);
    pads.set(0, PadInput::kDpadDown, true, true);
    PM_CHECK(is(pads.stick(0), false, true, false, true));
}

PM_TEST(two_pads_are_the_two_players_and_a_single_pad_is_the_first_stick) {
    Pads pads;
    PM_CHECK(centred(pads.stick(0)) && centred(pads.stick(1)));
    PM_CHECK(pads.connect(10) == 0 && pads.connected() == 1);
    PM_CHECK(pads.connect(10) == -1); // there already
    pads.set(0, PadInput::kDpadUp, true, true);
    PM_CHECK(is(pads.stick(0), false, false, true, false) && centred(pads.stick(1)));
    PM_CHECK(pads.connect(11) == 1 && pads.connected() == 2);
    PM_CHECK(pads.connect(12) == -1); // a third pad has no place
    PM_CHECK(pads.place_of(11) == 1 && pads.place_of(12) == -1);
    pads.set(1, PadInput::kDpadRight, true, true);
    PM_CHECK(is(pads.stick(0), false, false, true, false) && is(pads.stick(1), false, true, false, false));
    // the first pad is unplugged: what it held is let go, the second keeps its place and serves as the first stick
    PM_CHECK(pads.disconnect(10) == 0 && pads.disconnect(10) == -1);
    PM_CHECK(is(pads.stick(0), false, true, false, false) && centred(pads.stick(1)));
    // plugged in again it takes the free first place, with nothing held
    PM_CHECK(pads.connect(13) == 0);
    PM_CHECK(centred(pads.stick(0)) && is(pads.stick(1), false, true, false, false));
    // the second pad unplugged: its direction does not stay
    PM_CHECK(pads.disconnect(11) == 1);
    PM_CHECK(centred(pads.stick(0)) && centred(pads.stick(1)));
}

PM_TEST(unplugging_the_only_pad_lets_go_of_everything) {
    Pads pads;
    pads.connect(1);
    pads.set(0, PadInput::kDpadLeft, true, true);
    pads.set(0, PadInput::kReset, true, true);
    pads.disconnect(1);
    PM_CHECK(pads.connected() == 0 && centred(pads.stick(0)) && centred(pads.stick(1)));
    for (int i = 0; i < 100; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
}

PM_TEST(a_button_held_as_the_menu_closes_waits_to_be_let_go) {
    Pads pads;
    pads.connect(1);
    pads.set(0, PadInput::kDpadLeft, true, false); // held in the menu
    pads.set(0, PadInput::kReset, true, false);
    pads.hold_off();
    PM_CHECK(centred(pads.stick(0)));
    pads.set(0, PadInput::kDpadLeft, true, true); // the stick repeating itself is no new press
    PM_CHECK(centred(pads.stick(0)));
    for (int i = 0; i < 200; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
    pads.set(0, PadInput::kDpadUp, true, true); // another direction works at once
    PM_CHECK(is(pads.stick(0), false, false, true, false));
    pads.set(0, PadInput::kDpadLeft, false, true);
    pads.set(0, PadInput::kDpadLeft, true, true);
    PM_CHECK(is(pads.stick(0), true, false, true, false));
    pads.set(0, PadInput::kReset, false, true);
    pads.set(0, PadInput::kReset, true, true);
    for (int i = 0; i < 59; ++i) {
        pads.tick();
    }
    PM_CHECK(pads.tick() == 0x0E);
    // the menu in the middle of the second starts it again from nothing
    pads.set(0, PadInput::kReset, false, true);
    pads.set(0, PadInput::kReset, true, true);
    for (int i = 0; i < 30; ++i) {
        pads.tick();
    }
    pads.hold_off();
    for (int i = 0; i < 100; ++i) {
        PM_CHECK(pads.tick() == kNone);
    }
}

PM_TEST(the_two_places_can_be_swapped_and_each_pad_takes_what_it_holds) {
    Pads pads;
    PM_CHECK(!pads.swap_places()); // none
    pads.connect(7);
    PM_CHECK(!pads.swap_places() && pads.place_of(7) == 0); // one: nothing to swap
    pads.connect(8);
    pads.set(0, PadInput::kDpadLeft, true, true);
    PM_CHECK(pads.swap_places());
    PM_CHECK(pads.place_of(8) == 0 && pads.place_of(7) == 1);
    PM_CHECK(!pads.stick(0).left && pads.stick(1).left);
    PM_CHECK(pads.swap_places() && pads.place_of(7) == 0 && pads.stick(0).left && !pads.stick(1).left);
}

PM_TEST(either_holds_what_one_of_two_sticks_holds) {
    const pm::hw::Stick a{true, false, false, false}, b{false, false, false, true};
    PM_CHECK(is(either(a, b), true, false, false, true));
    PM_CHECK(centred(either(pm::hw::Stick(), pm::hw::Stick())));
}

int main() { return pmt::run_all(); }
