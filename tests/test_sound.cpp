// The Sound page's volume and mute (Step 62): the taper, the untouched sound at the defaults, no click when a setting
// changes, silence when muted and back.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "../src/port/app/sound.hpp"
#include "pm_test.hpp"

using pm::app::SoundStage;

namespace {

std::vector<std::int16_t> tone(std::size_t n, std::int16_t level) {
    std::vector<std::int16_t> v(n);
    for (std::size_t i = 0; i < n; ++i) {
        v[i] = (i / 8) % 2 == 0 ? level : static_cast<std::int16_t>(-level);
    }
    return v;
}

} // namespace

PM_TEST(the_defaults_pass_the_sound_untouched_bit_for_bit) {
    SoundStage s;
    PM_CHECK(s.volume() == 10 && !s.mute());
    std::vector<std::int16_t> v = tone(735, 12345);
    v[3] = -32768;
    v[4] = 32767;
    const std::vector<std::int16_t> before = v;
    for (int frame = 0; frame < 5; ++frame) {
        s.process(v.data(), v.size());
    }
    PM_CHECK(v == before && s.gain() == 1.0f);
}

PM_TEST(the_volume_is_an_audio_taper_the_square_of_the_fraction) {
    PM_CHECK(SoundStage::gain_for(10, false) == 1.0f);
    PM_CHECK(SoundStage::gain_for(5, false) == 0.25f); // 50 % is a quarter of the amplitude
    PM_CHECK(SoundStage::gain_for(0, false) == 0.0f);
    PM_CHECK(SoundStage::gain_for(10, true) == 0.0f); // muted
    float last = -1.0f;
    for (int step = 0; step <= 10; ++step) {
        const float g = SoundStage::gain_for(step, false);
        PM_CHECK(g > last || step == 0); // each step is louder than the one below
        last = g;
    }
}

PM_TEST(a_volume_setting_scales_the_samples_after_one_frame_of_moving) {
    SoundStage s;
    s.set_volume(5);
    std::vector<std::int16_t> v = tone(735, 20000);
    s.process(v.data(), v.size()); // the frame the gain moves over
    PM_CHECK(s.gain() == 0.25f);
    PM_CHECK(std::abs(v[0]) > 15000 && std::abs(v[734]) <= 5100); // from loud to a quarter
    std::vector<std::int16_t> w = tone(735, 20000);
    s.process(w.data(), w.size());
    for (std::int16_t x : w) {
        PM_CHECK(std::abs(std::abs(x) - 5000) <= 1);
    }
}

PM_TEST(a_change_makes_no_click_and_mute_gives_silence_and_back) {
    SoundStage s;
    std::vector<std::int16_t> v = tone(735, 30000);
    s.process(v.data(), v.size());
    s.set_mute(true);
    v = tone(735, 30000);
    s.process(v.data(), v.size());
    // the gain falls along the frame: no step from loud to silent between two neighbours of the same tone
    int largest_gain_step = 0;
    for (std::size_t i = 8; i + 1 < v.size(); i += 16) { // the middles of the tone's runs (same sign neighbours)
        const int a = std::abs(v[i]), b = std::abs(v[i + 1]);
        largest_gain_step = std::max(largest_gain_step, std::abs(a - b));
    }
    PM_CHECK(largest_gain_step < 200); // 30,000 over 735 samples is 41 a sample
    v = tone(735, 30000);
    s.process(v.data(), v.size());
    for (std::int16_t x : v) {
        PM_CHECK(x == 0);
    }
    s.set_mute(false);
    v = tone(735, 30000);
    s.process(v.data(), v.size()); // back to the full sound over a frame
    v = tone(735, 30000);
    s.process(v.data(), v.size());
    PM_CHECK(v == tone(735, 30000));
}

PM_TEST(the_volume_stays_between_zero_and_one_hundred_percent) {
    SoundStage s;
    s.set_volume(-3);
    PM_CHECK(s.volume() == 0);
    s.set_volume(99);
    PM_CHECK(s.volume() == 10);
}

PM_TEST(a_saved_setting_is_there_from_the_first_sample) {
    SoundStage s;
    s.set_volume(5);
    s.set_mute(true);
    s.snap();
    std::vector<std::int16_t> v = tone(735, 30000);
    s.process(v.data(), v.size());
    for (std::int16_t x : v) {
        PM_CHECK(x == 0); // muted from the very first frame
    }
}

int main() { return pmt::run_all(); }

PM_TEST(the_chime_is_four_rising_notes_added_once_to_the_sound) {
    using pm::app::Chime;
    Chime chime;
    std::vector<std::int16_t> out(Chime::kLength + 100, 0);
    chime.mix(out.data(), out.size());
    PM_CHECK(!chime.sounding() && std::count(out.begin(), out.end(), 0) == static_cast<long long>(out.size()));
    chime.start();
    for (std::size_t i = 0; i < out.size(); i += 735) { // frame by frame, as the program does
        chime.mix(out.data() + i, std::min<std::size_t>(735, out.size() - i));
    }
    PM_CHECK(!chime.sounding() && Chime::kLength == 19404);
    // each note's pitch, from the changes of sign in its first 1,764 samples (40 ms)
    const int expected[4] = {84, 105, 125, 167};
    for (std::size_t k = 0; k < 4; ++k) {
        int changes = 0, peak = 0;
        for (std::size_t i = k * Chime::kNote + 1; i < k * Chime::kNote + 1764; ++i) {
            changes += (out[i] < 0) != (out[i - 1] < 0) ? 1 : 0;
            peak = std::max(peak, std::abs(static_cast<int>(out[i])));
        }
        PM_CHECK(std::abs(changes - expected[k]) <= 2);
        PM_CHECK(peak > 4000 && peak < 7210); // 22 % of full scale at the most
    }
    PM_CHECK(std::abs(static_cast<int>(out[Chime::kLength - 1])) < 400); // it has died away
    for (std::size_t i = Chime::kLength; i < out.size(); ++i) {
        PM_CHECK(out[i] == 0);
    }
    // over loud sound it is held inside the 16 bits, and starting again starts from the beginning
    std::vector<std::int16_t> loud(2000, 32000), quiet_first(2000, 0), again(2000, 0);
    chime.start();
    chime.mix(loud.data(), loud.size());
    PM_CHECK(*std::max_element(loud.begin(), loud.end()) == 32767 &&
             *std::min_element(loud.begin(), loud.end()) > 20000);
    chime.start();
    chime.mix(quiet_first.data(), quiet_first.size());
    chime.start();
    chime.mix(again.data(), again.size());
    PM_CHECK(quiet_first == again);
}
