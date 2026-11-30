#include "pm/intermission/intermission.hpp"

#include "pm/common/lowlevel.hpp"
#include "pm/hardware.hpp"
#include "pm/ram_access.hpp"
#include "pm/session/session.hpp"
#include "pm/sound/sound.hpp"
#include "pm/types.hpp"

namespace pm::intermission {

namespace {

// The movie keeps its variables in the player/missile page `$2300` (which the movie does not use for sprites) and in
// `$04C0` (the scene) and `$04C1`.
constexpr std::uint16_t kWork = 0x2300;
constexpr std::uint16_t kScene = 0x04C0;
constexpr std::uint16_t kScenePrevious = 0x04C1;
constexpr std::uint16_t kDlRam = 0x0480;
constexpr std::uint16_t kFrameWait = 0x004A;
constexpr std::uint16_t kShadowDlistLow = 0x0005; // SDLSTL, SDLSTH
constexpr std::uint16_t kVdslst = 0x0206;

constexpr std::uint16_t kTemplateAddress =
    table::kIntermissionDisplayList;                                      // the 29-byte display list copied to `kDlRam`
constexpr std::uint16_t kSceneEnds = table::kIntermissionSceneEnds;       // 6 end offsets into the records
constexpr std::uint16_t kSceneRecords = table::kIntermissionRecords;      // 6 records of 22 bytes
constexpr std::uint16_t kFirstSceneData = table::kIntermissionSecondPart; // 25 bytes
constexpr std::uint16_t kImagesA = table::kIntermissionImagesA;           // 10 pointers for scenes other than 1
constexpr std::uint16_t kImagesB = table::kIntermissionImagesB;           // 10 pointers for scene 1
constexpr std::uint16_t kPlayfieldColoursHandler = 0x751C;
constexpr std::uint16_t kPlayfieldHandler = 0x854F;

constexpr std::uint8_t kFrameWaitSet = 0xFF;

// Hardware registers of ANTIC only this routine writes.
constexpr std::uint16_t kDlistl = 0xD402;
constexpr std::uint16_t kDlisth = 0xD403;
constexpr std::uint16_t kHscrol = 0xD404;
constexpr std::uint16_t kNmien = 0xD40E;
constexpr std::uint16_t kIrqen = 0xE80E;

struct Context {
    Ram &ram;
    const Tables &t;
    Output &out;

    std::uint8_t &work(unsigned offset) const { return ram_at(ram, static_cast<std::uint16_t>(kWork + offset)); }
    std::uint8_t &at(std::uint16_t address) const { return ram_at(ram, address); }
};

void wait_for_vertical_blank(const Context &c) { c.at(kFrameWait) = kFrameWaitSet; }

// `$741D`: the scroll step of the scene: HSCROL from the fine-scroll phase, and every fourth step the three
// display-list addresses move by the scroll speed.
void scroll(const Context &c) {
    const std::uint8_t phase = c.work(0x1A) & 0x03;
    const std::uint8_t value = static_cast<std::uint8_t>(phase ^ c.work(0));
    write_register(c.out, kHscrol, value);
    if (phase == 0) {
        for (unsigned x = 6;; x -= 3) {
            std::uint8_t &low = c.at(static_cast<std::uint16_t>(kDlRam + 0x12 + x));
            low = static_cast<std::uint8_t>(low + c.work(2));
            if (low == 0xFF) {
                --c.at(static_cast<std::uint16_t>(kDlRam + 0x13 + x));
            }
            if (x == 0) {
                break;
            }
        }
        ++c.work(0x1B);
    }
    ++c.work(0x1A);
}

// `$7411`: adds the scroll speed to the scroll accumulator `$2318`; on a carry the scene scrolls.
void scroll_step(const Context &c) {
    const unsigned sum = static_cast<unsigned>(c.work(3)) + c.work(0x18);
    c.work(0x18) = static_cast<std::uint8_t>(sum);
    if (sum > 0xFF) {
        scroll(c);
    }
}

// `$7470`: three bytes per row from the image at `$2314/$2315` into the player 0, 1 and 2 memory (`$2400`, `$2450`,
// `$24A0`), `$230F` rows, from the row `$231C` of the image; the row count and image position are kept.
void draw_rows(const Context &c, const Tables &t) {
    unsigned x = (c.work(1) & 0x80) != 0 ? 0x2C : static_cast<std::uint8_t>(0x28 - c.work(0x0F));
    c.work(0x16) = c.work(0x0F);
    std::uint8_t y = c.work(0x1C);
    c.at(0x44) = c.work(0x14);
    c.at(0x45) = c.work(0x15);
    const std::uint16_t source = static_cast<std::uint16_t>(c.work(0x14) | c.work(0x15) << 8);
    do {
        for (unsigned plane = 0; plane < 3; ++plane) {
            c.at(static_cast<std::uint16_t>(0x2400 + 0x50 * plane + static_cast<std::uint8_t>(x))) =
                t.at(static_cast<std::uint16_t>(source + y));
            ++y;
        }
        x = static_cast<std::uint8_t>(x + 1);
        --c.work(0x16);
    } while (c.work(0x16) != 0);
    c.work(0x1C) = y;
}

// `$74AD`: the image of `$2310` blocks of `$2311` bytes into page `$25` at the row `$2313`; the pointer table by scene.
void draw_image(const Context &c, const Tables &t) {
    c.at(0x47) = 0x25;
    c.at(0x46) = c.work(0x13);
    const std::uint8_t entry = static_cast<std::uint8_t>(c.work(0x0A) * 2);
    const std::uint16_t table = c.at(kScene) == 1 ? kImagesB : kImagesA;
    const std::uint16_t pointer = table_word(t, static_cast<std::uint16_t>(table + entry));
    c.at(0x44) = static_cast<std::uint8_t>(pointer);
    c.at(0x45) = static_cast<std::uint8_t>(pointer >> 8);
    std::uint8_t blocks = c.work(0x10);
    for (;;) {
        std::uint8_t y = static_cast<std::uint8_t>(c.work(0x11) - 1);
        do {
            const std::uint16_t from = static_cast<std::uint16_t>((c.at(0x45) << 8 | c.at(0x44)) + y);
            const std::uint16_t to = static_cast<std::uint16_t>((c.at(0x47) << 8 | c.at(0x46)) + y);
            c.at(to) = t.at(from);
            --y;
        } while ((y & 0x80) == 0);
        --blocks;
        if (blocks == 0) {
            return;
        }
        const unsigned low = static_cast<unsigned>(c.at(0x44)) + c.work(0x11);
        c.at(0x44) = static_cast<std::uint8_t>(low);
        if (low > 0xFF) {
            ++c.at(0x45);
        }
        ++c.at(0x47);
    }
}

// `$744B` (x = 0 the scene's main sprite, x = 1 the second): adds the speed to the accumulator `$2307 + x`; on a carry
// the frame `$2309 + x` advances (wrapping at `$230B + x`, the main sprite then restarting its rows) and the sprite
// is drawn (rows for x = 0, the image for x = 1).
void animate(const Context &c, const Tables &t, unsigned x) {
    const unsigned sum = static_cast<unsigned>(c.work(7 + x)) + c.work(5 + x);
    c.work(7 + x) = static_cast<std::uint8_t>(sum);
    if (sum <= 0xFF) {
        return;
    }
    ++c.work(9 + x);
    if (c.work(9 + x) >= c.work(0x0B + x)) {
        c.work(9 + x) = 0;
        if (x == 0) {
            c.work(0x1C) = 0;
        }
    }
    if (x != 0) {
        draw_image(c, t);
    } else {
        draw_rows(c, t);
    }
}

// `$74F7`: the horizontal positions of the second sprite's players (`$2310` of them, 8 apart): moves by the speed.
void move_players(const Context &c) {
    const unsigned sum = static_cast<unsigned>(c.work(4)) + c.work(0x19);
    c.work(0x19) = static_cast<std::uint8_t>(sum);
    if (sum <= 0xFF) {
        return;
    }
    std::uint8_t position = static_cast<std::uint8_t>(c.work(0x12) - c.work(2));
    c.work(0x12) = position;
    std::uint8_t x = 0;
    do {
        write_register(c.out, static_cast<std::uint16_t>(hw::kHposp0 + 1 + x), position);
        position = static_cast<std::uint8_t>(position + 8);
        ++x;
    } while (x != c.work(0x10));
}

enum class Pc : std::uint8_t { kStart, kTemplate, kSceneSetup, kLoop, kBody, kRoundSetup, kEnd };

} // namespace

Status intermission_step(Ram &ram, const Tables &t, Resume &resume, Output &out) {
    const Context c = {ram, t, out};
    Pc pc = Pc::kStart;
    switch (resume.point) {
    case 1:
        pc = Pc::kTemplate;
        break;
    case 2:
        pc = Pc::kBody;
        break;
    case 3:
        pc = Pc::kRoundSetup;
        break;
    case 4:
        pc = Pc::kEnd;
        break;
    default:
        break;
    }
    for (;;) {
        switch (pc) {
        case Pc::kStart: {
            const std::uint8_t level = ram.level_count[ram.current_player];
            unsigned scene = 0;
            if (level == 1) {
                scene = 0;
            } else if (level == 4) {
                scene = 2;
            } else if (level == 8 || level == 12 || level == 16) {
                scene = 4;
            } else {
                pc = Pc::kRoundSetup; // no movie after this board
                break;
            }
            c.at(kScene) = static_cast<std::uint8_t>(scene);
            wait_for_vertical_blank(c);
            resume.point = 1;
            return Status::kWaiting;
        }
        case Pc::kTemplate: { // `$722C`
            for (unsigned x = 0x1D; x-- > 0;) {
                c.at(static_cast<std::uint16_t>(kDlRam + x)) = t.at(static_cast<std::uint16_t>(kTemplateAddress + x));
            }
            c.at(kVdslst) = static_cast<std::uint8_t>(kPlayfieldColoursHandler);
            c.at(kVdslst + 1) = static_cast<std::uint8_t>(kPlayfieldColoursHandler >> 8);
            c.at(kShadowDlistLow) = 0x80;
            write_register(out, kDlistl, 0x80);
            c.at(kShadowDlistLow + 1) = 0x04;
            write_register(out, kDlisth, 0x04);
            for (unsigned x = 4; x-- > 0;) {
                write_register(out, static_cast<std::uint16_t>(hw::kHposm0 + x), 0x04);
            }
            pc = Pc::kSceneSetup;
            break;
        }
        case Pc::kSceneSetup: { // `$7257`
            common::clear_sprite_memory(ram);
            const std::uint8_t scene = c.at(kScene);
            unsigned y = t.at(static_cast<std::uint16_t>(kSceneEnds + scene));
            for (unsigned x = 0x16; x-- > 0; --y) {
                c.work(x) = t.at(static_cast<std::uint16_t>(kSceneRecords + y));
            }
            if (scene == 3) {
                c.work(0x1A) = c.at(kScenePrevious);
            } else {
                if ((scene & 1) != 0) {
                    c.at(kDlRam + 0x12) = 0x2C;
                    c.at(kDlRam + 0x15) = 0x7C;
                    c.at(kDlRam + 0x18) = 0xCC;
                } else {
                    c.work(0x18) = 0xFF;
                    c.at(kDlRam + 0x12) = 0x00;
                    c.at(kDlRam + 0x15) = 0x50;
                    c.at(kDlRam + 0x18) = 0xA0;
                }
                write_register(out, kHscrol, 0);
            }
            ram.pass_counter = 0xFF;
            pc = Pc::kLoop;
            break;
        }
        case Pc::kLoop: // `$72A5`
            wait_for_vertical_blank(c);
            resume.point = 2;
            return Status::kWaiting;
        case Pc::kBody: { // `$72AD`
            wait_for_vertical_blank(c);
            c.at(kScenePrevious) = c.work(0x12);
            sound::sound_sequencer_step(ram, t, out);
            const std::uint8_t scene = c.at(kScene);
            enum class Flow { k733E, k7346, kSceneEnd, kLoop };
            Flow flow = Flow::k7346;
            if (c.work(0x17) >= c.work(0x0D)) { // `$72C5`
                if (scene == 3) {
                    if (c.work(0x1E) == 0x13) {
                        c.work(0x14) = 0x8F;
                        c.work(0x15) = 0x78;
                        c.work(0x1C) = 0;
                        draw_rows(c, t);
                        flow = Flow::kLoop;
                    } else {
                        flow = Flow::kSceneEnd;
                    }
                } else if (scene == 2 && c.work(0x1F) != 0) { // the second part of scene 2
                    move_players(c);
                    animate(c, t, 1);
                    if (c.work(0x20) == 7) {
                        flow = Flow::kSceneEnd;
                    } else {
                        flow = Flow::kLoop;
                        const unsigned sum = static_cast<unsigned>(c.work(7)) + c.work(5);
                        c.work(7) = static_cast<std::uint8_t>(sum);
                        if (sum > 0xFF) {
                            scroll(c);
                            draw_rows(c, t);
                            ++c.work(0x20);
                        }
                    }
                } else if (scene == 2 && c.work(0x1B) == 0x13) { // `$7319`: the second part begins
                    c.work(0x1F) = 1;
                    for (unsigned y = 0x19; y-- > 0;) {
                        c.work(y) = t.at(static_cast<std::uint16_t>(kFirstSceneData + y));
                    }
                    c.work(0x1C) = 0;
                    c.work(0x12) = c.at(kScenePrevious);
                    flow = Flow::k7346;
                } else {
                    flow = Flow::k733E;
                }
            }
            if (flow == Flow::k733E) {
                scroll_step(c);
                animate(c, t, 0);
                flow = Flow::k7346;
            }
            if (flow == Flow::k7346) {
                if (c.work(0x10) != 0 && c.work(0x17) >= c.work(0x0E)) {
                    move_players(c);
                    animate(c, t, 1);
                }
                if (c.work(0x17) != 0xFF) { // `$735B`
                    ++c.work(0x17);
                }
                flow = Flow::kSceneEnd;
            }
            if (flow == Flow::kLoop || c.work(0x1E) != 0x3C) { // `$7365`
                pc = Pc::kLoop;
                break;
            }
            ++c.at(kScene);
            if (c.at(kScene) == 3) {
                scroll(c);
                scroll(c);
                c.work(0x14) = 0x7A;
                c.work(0x15) = 0x78;
                c.work(0x0F) = 6;
                c.work(0x1C) = 0;
                draw_rows(c, t);
                c.work(0x1E) = 1;
                pc = Pc::kLoop;
            } else if ((c.at(kScene) & 1) != 0) {
                pc = Pc::kSceneSetup;
            } else {
                wait_for_vertical_blank(c); // `$73A2`
                resume.point = 3;
                return Status::kWaiting;
            }
            break;
        }
        case Pc::kRoundSetup: // `$73AA`
            common::set_display_list_blank(ram, out);
            session::round_setup(ram, t, out);
            wait_for_vertical_blank(c);
            resume.point = 4;
            return Status::kWaiting;
        case Pc::kEnd: // `$73B8`
            write_register(out, kNmien, 0);
            write_register(out, kIrqen, 0);
            c.at(kShadowDlistLow) = 0x01;
            write_register(out, kDlistl, 0x01);
            c.at(kShadowDlistLow + 1) = 0x9F;
            write_register(out, kDlisth, 0x9F);
            c.at(kVdslst) = static_cast<std::uint8_t>(kPlayfieldHandler);
            c.at(kVdslst + 1) = static_cast<std::uint8_t>(kPlayfieldHandler >> 8);
            write_register(out, kNmien, 0xC0);
            write_register(out, kIrqen, 0x40);
            resume.point = 0;
            return Status::kDone;
        }
    }
}

} // namespace pm::intermission
