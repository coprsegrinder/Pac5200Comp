// What the shader chain does beyond one pass (Step 75): a pass reading its own earlier picture (feedback), a lookup
// texture, a mip-mapped input, a member of the parameter block the shader does not use. Small shaders made here, with
// answers that can be told in advance. Skipped (77) where there is no OpenGL 4.5.
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "png.hpp"
#include "presenter.hpp"

namespace fs = std::filesystem;
using pm::app::Presenter;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++failures;
    }
}

void write(const fs::path &p, const std::string &text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

std::string slang(const std::string &samplers, const std::string &body, const std::string &block_extra = "") {
    return "#version 450\nlayout(push_constant) uniform Push { vec4 SourceSize; vec4 OriginalSize; vec4 OutputSize; "
           "uint "
           "FrameCount; " +
           block_extra +
           "} params;\nlayout(std140, set = 0, binding = 0) uniform UBO { mat4 MVP; } global;\n#pragma stage vertex\n"
           "layout(location = 0) in vec4 Position;\nlayout(location = 1) in vec2 TexCoord;\nlayout(location = 0) out "
           "vec2 vTexCoord;\nvoid main() { gl_Position = global.MVP * Position; vTexCoord = TexCoord; }\n#pragma stage "
           "fragment\nlayout(location = 0) in vec2 vTexCoord;\nlayout(location = 0) out vec4 FragColor;\n" +
           samplers + "void main() {\n" + body + "\n}\n";
}

const std::string kCopy = slang("layout(set = 0, binding = 2) uniform sampler2D Source;\n",
                                "FragColor = vec4(texture(Source, vTexCoord).rgb, 1.0);");

std::vector<std::uint32_t> flat(int w, int h, std::uint32_t colour) {
    return std::vector<std::uint32_t>(static_cast<std::size_t>(w * h), colour);
}

bool draw(Presenter &p, const std::string &preset, const std::vector<std::uint32_t> &picture,
          std::vector<std::uint32_t> &out, int times = 1) {
    std::string error;
    if (!p.set_crt(preset, error)) {
        std::printf("FAIL: %s\n", error.c_str());
        ++failures;
        return false;
    }
    for (int i = 0; i < times; ++i) {
        if (!p.capture(picture.data(), 336, 240, false, 336, 240, out)) {
            std::printf("FAIL: the picture could not be drawn\n");
            ++failures;
            return false;
        }
    }
    return true;
}

int channel(std::uint32_t v, int shift) { return static_cast<int>(v >> shift & 0xFFu); }

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("skipped: no video\n");
        return 77;
    }
    Presenter presenter(336, 240);
    if (!presenter.open("chain test", 336, 240, SDL_WINDOW_HIDDEN, Presenter::Choice::kAuto) || !presenter.uses_gl()) {
        std::printf("skipped: no OpenGL 4.5\n");
        return 77;
    }
    const fs::path dir = fs::temp_directory_path() / "pm_test_chain";
    fs::create_directories(dir);
    write(dir / "copy.slang", kCopy);

    // 1. feedback: acc = (original + acc before) / 2 gives 1/2, 3/4, 7/8 of the colour in three pictures
    write(dir / "acc.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Original;\nlayout(set = 0, binding = 3) uniform "
                "sampler2D AccFeedback;\n",
                "FragColor = 0.5 * texture(Original, vTexCoord) + 0.5 * texture(AccFeedback, vTexCoord);"));
    write(dir / "feedback.slangp", "shaders = 2\nshader0 = acc.slang\nalias0 = Acc\nfloat_framebuffer0 = true\n"
                                   "shader1 = copy.slang\n");
    {
        std::vector<std::uint32_t> out;
        const std::uint32_t colour = 0x00C86432; // 200, 100, 50
        const double want[3] = {0.5, 0.75, 0.875};
        std::string error;
        presenter.set_crt((dir / "feedback.slangp").string(), error);
        const std::vector<std::uint32_t> picture = flat(336, 240, colour);
        for (int k = 0; k < 3; ++k) {
            presenter.capture(picture.data(), 336, 240, false, 336, 240, out);
            const std::uint32_t v = out[336 * 120 + 168];
            check(std::abs(channel(v, 16) - static_cast<int>(200 * want[k] + 0.5)) <= 1 &&
                      std::abs(channel(v, 8) - static_cast<int>(100 * want[k] + 0.5)) <= 1 &&
                      std::abs(channel(v, 0) - static_cast<int>(50 * want[k] + 0.5)) <= 1,
                  "feedback: the picture " + std::to_string(k + 1) + " is " + std::to_string(want[k]) +
                      " of the colour, not " + std::to_string(channel(v, 16)));
        }
    }

    // 2. a lookup texture: each pixel is the texel of the PNG that its position says
    {
        const fs::path png =
            fs::path(argc > 1 ? argv[1] : ".") / "crt" / "shaders" / "guest" / "advanced" / "lut" / "trinitron-lut.png";
        std::ifstream f(png, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        pm::app::PngImage image;
        check(pm::app::decode_png(reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size(), image) ==
                  pm::app::PngResult::kOk,
              "lookup: the PNG is read");
        write(dir / "lut.png", bytes);
        write(
            dir / "lut.slang",
            slang("layout(set = 0, binding = 2) uniform sampler2D Source;\nlayout(set = 0, binding = 3) uniform "
                  "sampler2D Lut;\n",
                  "FragColor = vec4(texelFetch(Lut, ivec2(int(vTexCoord.x * 1024.0), int(vTexCoord.y * 32.0)), 0).rgb, "
                  "1.0);"));
        write(dir / "lut.slangp", "shaders = 1\nshader0 = lut.slang\ntextures = \"Lut\"\nLut = lut.png\n");
        std::vector<std::uint32_t> out;
        if (draw(presenter, (dir / "lut.slangp").string(), flat(336, 240, 0), out) && image.width == 1024) {
            int wrong = 0;
            for (int y = 0; y < 240; ++y) {
                for (int x = 0; x < 336; ++x) {
                    const double fx = (x + 0.5) / 336.0 * 1024.0, fy = (y + 0.5) / 240.0 * 32.0;
                    if (std::abs(fx - std::round(fx)) < 0.01 || std::abs(fy - std::round(fy)) < 0.01) {
                        continue; // exactly between two texels: which one the card takes is its own affair
                    }
                    const int tx = static_cast<int>(fx), ty = static_cast<int>(fy);
                    const std::uint8_t *t = &image.rgba[static_cast<std::size_t>((ty * 1024 + tx) * 4)];
                    const std::uint32_t v = out[static_cast<std::size_t>(y * 336 + x)];
                    wrong += channel(v, 16) != t[0] || channel(v, 8) != t[1] || channel(v, 0) != t[2];
                }
            }
            check(wrong == 0, "lookup: " + std::to_string(wrong) + " pixels differ from the PNG's texels");
        }
    }

    // 3. a mip-mapped input: the smallest level of the picture is its mean colour
    write(dir / "mip.slang", slang("layout(set = 0, binding = 2) uniform sampler2D Source;\n",
                                   "FragColor = vec4(textureLod(Source, vec2(0.5), 8.0).rgb, 1.0);"));
    write(dir / "mip.slangp", "shaders = 2\nshader0 = copy.slang\nfilter_linear0 = true\nshader1 = mip.slang\n"
                              "filter_linear1 = true\nmipmap_input1 = true\n");
    write(dir / "nomip.slangp", "shaders = 2\nshader0 = copy.slang\nfilter_linear0 = true\nshader1 = mip.slang\n"
                                "filter_linear1 = true\n");
    {
        std::vector<std::uint32_t> out;
        if (draw(presenter, (dir / "mip.slangp").string(), flat(336, 240, 0x001EA0DC), out)) {
            const std::uint32_t v = out[336 * 120 + 168];
            check(std::abs(channel(v, 16) - 30) <= 1 && std::abs(channel(v, 8) - 160) <= 1 &&
                      std::abs(channel(v, 0) - 220) <= 1,
                  "mipmap: a flat colour stays itself");
        }
        std::vector<std::uint32_t> halves(336 * 240);
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 336; ++x) {
                halves[static_cast<std::size_t>(y * 336 + x)] = x < 112 ? 0x00FF0000u : 0x000000FFu;
            }
        }
        if (draw(presenter, (dir / "mip.slangp").string(), halves, out)) {
            const std::uint32_t v = out[336 * 120 + 168];
            check(std::abs(channel(v, 16) - 85) <= 14 && std::abs(channel(v, 0) - 170) <= 14,
                  "mipmap: a third red and two thirds blue give the mean (" + std::to_string(channel(v, 16)) + ", " +
                      std::to_string(channel(v, 0)) + ")");
        }
        if (draw(presenter, (dir / "nomip.slangp").string(), halves, out)) {
            const std::uint32_t v = out[336 * 120 + 168];
            check(channel(v, 16) < 20 && channel(v, 0) > 235,
                  "mipmap: without the switch the level is not made (test is sharp)");
        }
    }

    // 4. a member of the parameter block that no parameter names: left at 0, the preset still runs
    write(dir / "unused.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Source;\n",
                "FragColor = vec4(texture(Source, vTexCoord).rgb + vec3(params.Ghost), 1.0);", "float Ghost; "));
    write(dir / "unused.slangp", "shaders = 1\nshader0 = unused.slang\n");
    {
        std::vector<std::uint32_t> out;
        if (draw(presenter, (dir / "unused.slangp").string(), flat(336, 240, 0x00102030), out)) {
            check(out[336 * 120 + 168] == 0xFF102030u || out[336 * 120 + 168] == 0x00102030u,
                  "unused member: the colour passes unchanged");
        }
    }
    // 6. what each name stands for: an alias goes to its own pass, `Pass<n>` to pass n, Source to the one before
    write(dir / "red.slang", slang("", "FragColor = vec4(1.0, 0.0, 0.0, 1.0);"));
    write(dir / "green.slang", slang("", "FragColor = vec4(0.0, 1.0, 0.0, 1.0);"));
    write(dir / "wire.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Source;\nlayout(set = 0, binding = 3) uniform "
                "sampler2D Ra;\nlayout(set = 0, binding = 4) uniform sampler2D Gb;\nlayout(set = 0, binding = 5) "
                "uniform sampler2D Pass0;\n",
                "FragColor = vec4(texture(Ra, vTexCoord).r, texture(Gb, vTexCoord).g,\n"
                "    0.5 * texture(Pass0, vTexCoord).r + 0.5 * texture(Source, vTexCoord).g, 1.0);"));
    write(dir / "wire.slangp", "shaders = 3\nshader0 = red.slang\nalias0 = Ra\nshader1 = green.slang\nalias1 = Gb\n"
                               "shader2 = wire.slang\n");
    {
        std::vector<std::uint32_t> out;
        if (draw(presenter, (dir / "wire.slangp").string(), flat(336, 240, 0x00123456), out)) {
            const std::uint32_t v = out[336 * 120 + 168];
            check(channel(v, 16) >= 254 && channel(v, 8) >= 254 && channel(v, 0) >= 254,
                  "names: alias, Pass0 and Source each reach their own pass (" + std::to_string(channel(v, 16)) + ", " +
                      std::to_string(channel(v, 8)) + ", " + std::to_string(channel(v, 0)) + ")");
        }
    }

    // 7. `PassFeedback<n>` is the earlier picture of pass n, as `<alias>Feedback` is
    write(dir / "acc2.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Original;\nlayout(set = 0, binding = 3) uniform "
                "sampler2D PassFeedback0;\n",
                "FragColor = 0.5 * texture(Original, vTexCoord) + 0.5 * texture(PassFeedback0, vTexCoord);"));
    write(dir / "feedback2.slangp",
          "shaders = 2\nshader0 = acc2.slang\nfloat_framebuffer0 = true\nshader1 = copy.slang\n");
    {
        std::string error;
        check(presenter.set_crt((dir / "feedback2.slangp").string(), error), "PassFeedback0: loads (" + error + ")");
        std::vector<std::uint32_t> out;
        const std::vector<std::uint32_t> picture = flat(336, 240, 0x00C86432);
        for (int k = 0; k < 2; ++k) {
            presenter.capture(picture.data(), 336, 240, false, 336, 240, out);
        }
        const std::uint32_t v = out[336 * 120 + 168];
        check(std::abs(channel(v, 16) - 150) <= 1, "PassFeedback0: the second picture is 3/4 of the colour");
    }

    // 8. a pass whose format is floating point keeps values above 1 for the pass after it
    write(dir / "big.slang",
          "#pragma format R16G16B16A16_SFLOAT\n" + slang("", "FragColor = vec4(2.0, 0.5, 0.0, 1.0);"));
    write(dir / "half.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Source;\n",
                "FragColor = vec4(0.5 * texture(Source, vTexCoord).r, texture(Source, vTexCoord).g, 0.0, 1.0);"));
    write(dir / "float.slangp", "shaders = 2\nshader0 = big.slang\nshader1 = half.slang\n");
    {
        std::vector<std::uint32_t> out;
        if (draw(presenter, (dir / "float.slangp").string(), flat(336, 240, 0), out)) {
            const std::uint32_t v = out[336 * 120 + 168];
            check(channel(v, 16) >= 254 && std::abs(channel(v, 8) - 128) <= 1,
                  "float format: 2.0 survives the pass (" + std::to_string(channel(v, 16)) + ")");
        }
    }

    // 9. a preset that names a texture file that is not there is not used, and says so
    write(dir / "missing.slangp", "shaders = 1\nshader0 = copy.slang\ntextures = \"Lut\"\nLut = nothing.png\n");
    {
        std::string error;
        check(!presenter.set_crt((dir / "missing.slangp").string(), error) &&
                  error.find("nothing.png") != std::string::npos,
              "missing texture: refused with its name (" + error + ")");
        check(!presenter.crt_on(), "missing texture: nothing is left loaded");
    }

    // 10. a preset that cannot be run is refused with its reason, and nothing is left loaded
    write(dir / "no_shader.slangp", "shaders = 1\nshader0 = not_here.slang\n");
    write(dir / "mystery.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Source;\nlayout(set = 0, binding = 3) uniform "
                "sampler2D Mystery;\n",
                "FragColor = texture(Mystery, vTexCoord);"));
    write(dir / "mystery.slangp", "shaders = 1\nshader0 = mystery.slang\n");
    write(dir / "alias_like.slang",
          slang("layout(set = 0, binding = 2) uniform sampler2D Source;\nlayout(set = 0, binding = 3) uniform "
                "sampler2D RaSomething;\n",
                "FragColor = texture(RaSomething, vTexCoord);"));
    write(dir / "alias_like.slangp", "shaders = 2\nshader0 = red.slang\nalias0 = Ra\nshader1 = alias_like.slang\n");
    for (const char *name : {"no_shader.slangp", "mystery.slangp", "alias_like.slangp"}) {
        std::string error;
        check(!presenter.set_crt((dir / name).string(), error) && !error.empty() && !presenter.crt_on(),
              std::string("refused: ") + name + " (" + error + ")");
    }

    // 5. the guest preset itself (19 passes, 4 lookup textures, mip-mapped inputs, two feedbacks): it loads, a black
    // picture stays black, a white one stays bright, and a picture that does not change settles from picture to picture
    {
        const std::string guest = std::string(argc > 1 ? argv[1] : ".") + "/crt/crt-guest-advanced-ntsc.slangp";
        std::string error;
        check(presenter.set_crt(guest, error), "guest: loads (" + error + ")");
        std::vector<std::uint32_t> out, before;
        const std::vector<std::uint32_t> black = flat(336, 240, 0), white = flat(336, 240, 0x00FFFFFF);
        for (int k = 0; k < 3; ++k) {
            presenter.capture(black.data(), 336, 240, false, 1008, 720, out);
        }
        int lit = 0;
        for (const std::uint32_t v : out) {
            lit += channel(v, 16) + channel(v, 8) + channel(v, 0) > 12;
        }
        check(lit == 0, "guest: a black picture has " + std::to_string(lit) + " lit pixels");
        for (int k = 0; k < 8; ++k) {
            before = out;
            presenter.capture(white.data(), 336, 240, false, 1008, 720, out);
        }
        const std::uint32_t mid = out[static_cast<std::size_t>(720 * 360 + 504)];
        check(channel(mid, 16) > 150 && channel(mid, 8) > 150 && channel(mid, 0) > 150,
              "guest: a white picture is bright in the middle (" + std::to_string(channel(mid, 8)) + ")");
        int moving = 0;
        before = out;
        presenter.capture(white.data(), 336, 240, false, 1008, 720, out);
        for (std::size_t i = 0; i < out.size(); ++i) {
            moving += std::abs(channel(out[i], 8) - channel(before[i], 8)) > 3;
        }
        check(moving == 0,
              "guest: a picture that does not change still moves in " + std::to_string(moving) + " pixels");
    }
    presenter.close();
    SDL_Quit();
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
