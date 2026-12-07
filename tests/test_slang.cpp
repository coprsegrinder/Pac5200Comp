// The reader of the CRT shader presets and shaders (Step 73, `slang.hpp`): made-up texts, and the shader files of the
// project: their bytes against SOURCES.txt, the three presets, and every shader turned into GLSL.
//
//   test_slang <third-party/crt-shaders folder>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "../src/port/app/slang.hpp"
#include "pm/sha256.hpp"
#include "pm_test.hpp"

using pm::app::parse_slang_preset;
using pm::app::SlangPreset;
using pm::app::SlangScale;
using pm::app::SlangShader;
using pm::app::SlangWrap;
using pm::app::translate_slang;

namespace {

std::string folder;

std::string read(const std::string &path) {
    std::string data;
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (f != nullptr) {
        char buffer[4096];
        for (std::size_t n = 0; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) {
            data.append(buffer, n);
        }
        std::fclose(f);
    }
    return data;
}

bool has(const std::string &text, const char *what) { return text.find(what) != std::string::npos; }

// A `set` qualifier left in a `layout(...)` (the words "offset = " of the shaders' own code are not one).
bool has_set_qualifier(const std::string &stage) {
    for (const std::string &line : pm::app::slang_detail::lines(stage)) {
        const std::size_t layout = line.find("layout(");
        if (layout != std::string::npos &&
            line.substr(layout, line.find(')', layout) - layout).find("set") != std::string::npos) {
            return true;
        }
    }
    return false;
}

SlangPreset preset_of(const std::string &name) {
    SlangPreset p;
    std::string error;
    if (!parse_slang_preset(read(folder + "/crt/" + name), p, error)) {
        std::printf("  %s: %s\n", name.c_str(), error.c_str());
        p = SlangPreset();
    }
    return p;
}

const char *const kShader =
    "#version 450\r\n"
    "layout(push_constant) uniform Push\r\n"
    "{\r\n"
    "   vec4 SourceSize;\r\n"
    "} params;\r\n"
    "layout(std140, set = 0, binding = 0) uniform UBO { mat4 MVP; } global;\r\n"
    "#pragma name Test\r\n"
    "#pragma format R8G8B8A8_SRGB\r\n"
    "#pragma parameter ONE \"The first\" 0.5 0.0 1.0 0.05\r\n"
    "#pragma parameter TWO \"No step\" 2 1 4\r\n"
    "#pragma parameter ONE \"Again\" 9 0 9 1\r\n"
    "#pragma stage vertex\r\n"
    "void main() { gl_Position = global.MVP * vec4(1.0); }\r\n"
    "#pragma stage fragment\r\n"
    "layout(location = 0) out vec4 FragColor;\r\n"
    "layout(set = 0, binding = 2) uniform sampler2D Source;\r\n"
    "layout(binding=3,set=0) uniform sampler2D  Original;\r\n"
    "void main() { FragColor = texture(Source, vec2(0.0)) + texture(Original, vec2(0.0)); }\r\n";

} // namespace

PM_TEST(a_preset_gives_its_passes_textures_and_values) {
    SlangPreset p;
    std::string error;
    PM_CHECK(parse_slang_preset("# a comment\r\nshaders = 3\r\nLUT_linear = true\r\ntextures = \"LUT;LUT2\"\r\n"
                                "LUT = a/b.png\r\nLUT2 = c.png # why\r\nLUT2_wrap_mode = repeat\r\nLUT2_mipmap = 1\r\n"
                                "shader0 = one.slang\r\nfilter_linear0 = true\r\nalias0 = First \r\n"
                                "shader1 = \"two.slang\"\r\nscale_type_x1 = viewport\r\nscale_x1 = 0.5\r\n"
                                "scale_type_y1 = absolute\r\nscale_y1 = 600\r\nfloat_framebuffer1 = true\r\n"
                                "wrap_mode1 = clamp_to_edge\r\nmipmap_input1 = true\r\nsrgb_framebuffer1 = true\r\n"
                                "shader2 = three.slang\r\nGAMMA = 2.4\r\nDARK = -.5\r\nnote = hello\r\n",
                                p, error));
    PM_CHECK(p.passes.size() == 3 && p.textures.size() == 2 && p.overrides.size() == 2);
    PM_CHECK(p.passes[0].shader == "one.slang" && p.passes[0].alias == "First" && p.passes[0].filter_linear);
    PM_CHECK(p.passes[0].wrap == SlangWrap::kBorder && !p.passes[0].scale_set &&
             p.passes[0].scale_type_x == SlangScale::kSource && p.passes[0].scale_x == 1.0f);
    PM_CHECK(p.passes[1].shader == "two.slang" && p.passes[1].scale_type_x == SlangScale::kViewport &&
             p.passes[1].scale_type_y == SlangScale::kAbsolute && p.passes[1].scale_x == 0.5f &&
             p.passes[1].scale_y == 600.0f);
    PM_CHECK(p.passes[1].float_framebuffer && p.passes[1].srgb_framebuffer && p.passes[1].mipmap_input &&
             p.passes[1].wrap == SlangWrap::kEdge && !p.passes[1].filter_linear);
    PM_CHECK(p.passes[2].scale_type_x == SlangScale::kViewport && p.passes[2].scale_type_y == SlangScale::kViewport);
    PM_CHECK(p.textures[0].name == "LUT" && p.textures[0].path == "a/b.png" && p.textures[0].linear);
    PM_CHECK(p.textures[1].path == "c.png" && p.textures[1].wrap == SlangWrap::kRepeat && p.textures[1].mipmap &&
             !p.textures[1].linear);
    PM_CHECK(p.overrides[0].name == "GAMMA" && p.overrides[0].value == 2.4f && p.overrides[1].value == -0.5f);
}

PM_TEST(a_pass_the_preset_says_nothing_of_has_the_plain_defaults) {
    SlangPreset p;
    std::string error;
    PM_CHECK(parse_slang_preset("shaders = 2\nshader0 = a.slang\nshader1 = b.slang\nshader1000 = c.slang\n", p, error));
    PM_CHECK(p.passes.size() == 2); // a key with a number of 4 digits is no pass's
    for (const pm::app::SlangPass &pass : p.passes) {
        PM_CHECK(!pass.filter_linear && !pass.mipmap_input && !pass.float_framebuffer && !pass.srgb_framebuffer);
        PM_CHECK(pass.wrap == SlangWrap::kBorder && pass.alias.empty() && !pass.scale_set);
        PM_CHECK(pass.scale_x == 1.0f && pass.scale_y == 1.0f);
    }
    PM_CHECK(p.textures.empty() && p.overrides.empty());
}

PM_TEST(a_layout_may_have_blanks_before_its_bracket_and_a_parameter_more_numbers_than_it_needs) {
    SlangShader s;
    std::string error;
    const std::string text =
        "#version 450\n#pragma parameter FIVE \"Five\" 1 2 3 4 5\n#pragma stage vertex\nvoid main() {}\n"
        "#pragma stage fragment\nlayout (set = 0, binding = 2) uniform sampler2D Source;\n"
        "layout\t(set = 0, binding = 3) uniform sampler2D Other;\nvoid main() {}\n";
    PM_CHECK(translate_slang(text, s, error));
    PM_CHECK(has(s.fragment, "layout(binding = 2) uniform sampler2D Source") && !has_set_qualifier(s.fragment));
    PM_CHECK(has(s.fragment, "layout(binding = 3) uniform sampler2D Other") && s.samplers.size() == 2 &&
             s.samplers[1].binding == 3);
    PM_CHECK(s.parameters.size() == 1 && s.parameters[0].initial == 1 && s.parameters[0].minimum == 2 &&
             s.parameters[0].maximum == 3 && s.parameters[0].step == 4);
}

PM_TEST(a_last_pass_with_a_size_of_its_own_keeps_it) {
    for (const char *size : {"scale_type0 = source", "scale0 = 2.0", "scale_x0 = 2.0", "scale_type_y0 = source"}) {
        SlangPreset p;
        std::string error;
        PM_CHECK(parse_slang_preset(std::string("shader0 = a.slang\n") + size + "\n", p, error));
        PM_CHECK(p.passes.size() == 1 && p.passes[0].scale_set && p.passes[0].scale_type_x == SlangScale::kSource &&
                 p.passes[0].scale_type_y == SlangScale::kSource);
    }
}

PM_TEST(a_preset_that_is_not_whole_is_refused) {
    const char *const bad[] = {"", "shaders = 2\nshader0 = a.slang\n", "shader1 = a.slang\n",
                               "#reference \"x.slangp\"\nshader0 = a.slang\n", "shader0 = a.slang\ntextures = LUT\n"};
    for (const char *text : bad) {
        SlangPreset p;
        std::string error;
        PM_CHECK(!parse_slang_preset(text, p, error) && !error.empty());
    }
}

PM_TEST(a_shader_is_split_into_its_stages_for_opengl) {
    SlangShader s;
    std::string error;
    PM_CHECK(translate_slang(kShader, s, error));
    PM_CHECK(s.vertex.compare(0, 12, "#version 450") == 0 && s.fragment.compare(0, 12, "#version 450") == 0);
    PM_CHECK(has(s.vertex, "gl_Position") && !has(s.vertex, "FragColor"));
    PM_CHECK(has(s.fragment, "FragColor") && !has(s.fragment, "gl_Position"));
    for (const std::string *stage : {&s.vertex, &s.fragment}) {
        PM_CHECK(has(*stage, "layout(std140, binding = 1) uniform Push"));
        PM_CHECK(has(*stage, "layout(std140, binding = 0) uniform UBO"));
        PM_CHECK(!has(*stage, "push_constant") && !has(*stage, "set =") && !has(*stage, "#pragma"));
    }
    PM_CHECK(has(s.fragment, "layout(binding = 2) uniform sampler2D Source"));
    PM_CHECK(has(s.fragment, "layout(binding=3) uniform sampler2D  Original"));
    PM_CHECK(s.format == "R8G8B8A8_SRGB");
    // the lines taken away leave empty ones, so that the driver's line numbers are those of the file
    std::size_t vertex_lines = 0, fragment_lines = 0;
    for (const char c : s.vertex) {
        vertex_lines += c == '\n' ? 1u : 0u;
    }
    for (const char c : s.fragment) {
        fragment_lines += c == '\n' ? 1u : 0u;
    }
    PM_CHECK(vertex_lines == 13 && fragment_lines == 16);
    PM_CHECK(s.parameters.size() == 2);
    PM_CHECK(s.parameters[0].name == "ONE" && s.parameters[0].description == "The first" &&
             s.parameters[0].initial == 0.5f && s.parameters[0].maximum == 1.0f && s.parameters[0].step == 0.05f);
    PM_CHECK(s.parameters[1].initial == 2 && s.parameters[1].minimum == 1 && s.parameters[1].maximum == 4 &&
             s.parameters[1].step == 0);
    PM_CHECK(s.samplers.size() == 2 && s.samplers[0].name == "Source" && s.samplers[0].binding == 2 &&
             s.samplers[1].name == "Original" && s.samplers[1].binding == 3);
}

PM_TEST(a_shader_it_cannot_do_is_refused) {
    const char *const bad[] = {"#version 450\nvoid main() {}\n",
                               "#version 450\n#pragma stage vertex\nvoid main() {}\n",
                               "#version 450\n#include \"x.h\"\n#pragma stage vertex\n#pragma stage fragment\n",
                               "#version 450\nlayout(set = 0,\n#pragma stage vertex\n#pragma stage fragment\n",
                               "#version 450\n#pragma parameter X 1 2\n#pragma stage vertex\n#pragma stage fragment\n",
                               ("#version 450\n#pragma parameter X \"d\" 1 2\n#pragma stage vertex\n"
                                "#pragma stage fragment\n")};
    for (const char *text : bad) {
        SlangShader s;
        std::string error;
        PM_CHECK(!translate_slang(text, s, error) && !error.empty());
    }
}

PM_TEST(the_shader_files_are_the_ones_recorded) {
    std::size_t files = 0;
    const std::string list = read(folder + "/SOURCES.txt");
    for (const std::string &line : pm::app::slang_detail::lines(list)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        char hash[65] = {}, path[200] = {};
        unsigned long size = 0;
        PM_CHECK(std::sscanf(line.c_str(), "%64s %199s %lu", hash, path, &size) == 3);
        const std::string data = read(folder + "/" + path);
        std::uint8_t digest[32];
        pm::sha256(reinterpret_cast<const std::uint8_t *>(data.data()), data.size(), digest);
        std::string hex;
        for (const std::uint8_t byte : digest) {
            hex += "0123456789abcdef"[byte >> 4];
            hex += "0123456789abcdef"[byte & 15];
        }
        if (data.size() != size || hex != hash) {
            std::printf("  changed or missing: %s\n", path);
        }
        PM_CHECK(data.size() == size && hex == hash);
        ++files;
    }
    PM_CHECK(files == 27);
}

PM_TEST(the_three_presets_are_read) {
    const SlangPreset guest = preset_of("crt-guest-advanced-ntsc.slangp");
    PM_CHECK(guest.passes.size() == 19 && guest.textures.size() == 4 && guest.overrides.empty());
    if (guest.passes.size() == 19) {
        PM_CHECK(guest.passes[1].alias == "StockPass" && guest.passes[3].alias == "PrePass0");
        PM_CHECK(guest.passes[5].scale_x == 4.0f && guest.passes[5].float_framebuffer &&
                 !guest.passes[5].filter_linear);
        PM_CHECK(guest.passes[9].mipmap_input && guest.passes[9].alias == "PrePass");
        PM_CHECK(guest.passes[13].scale_type_x == SlangScale::kAbsolute && guest.passes[13].scale_x == 800.0f &&
                 guest.passes[13].scale_type_y == SlangScale::kSource);
        PM_CHECK(guest.passes[18].scale_type_x == SlangScale::kViewport);
        PM_CHECK(guest.textures[3].name == "SamplerLUT4" && guest.textures[3].linear);
    }
    const SlangPreset zfast = preset_of("zfast-crt-composite.slangp");
    PM_CHECK(zfast.passes.size() == 1 && zfast.passes[0].filter_linear && zfast.passes[0].wrap == SlangWrap::kBorder &&
             zfast.passes[0].scale_type_x == SlangScale::kViewport);
    const SlangPreset aperture = preset_of("crt-aperture.slangp");
    PM_CHECK(aperture.passes.size() == 1 && !aperture.passes[0].filter_linear &&
             aperture.passes[0].scale_type_y == SlangScale::kViewport);
}

PM_TEST(every_shader_of_the_presets_is_translated) {
    std::set<std::string> done;
    std::size_t parameters = 0, zfast_parameters = 0;
    for (const char *name : {"crt-guest-advanced-ntsc.slangp", "zfast-crt-composite.slangp", "crt-aperture.slangp"}) {
        const SlangPreset p = preset_of(name);
        for (const pm::app::SlangPass &pass : p.passes) {
            SlangShader s;
            std::string error;
            const std::string text = read(folder + "/crt/" + pass.shader);
            const bool ok = !text.empty() && translate_slang(text, s, error);
            if (!ok) {
                std::printf("  %s: %s\n", pass.shader.c_str(), error.c_str());
            }
            PM_CHECK(ok);
            PM_CHECK(s.vertex.compare(0, 8, "#version") == 0 && !has(s.fragment, "push_constant") &&
                     !has_set_qualifier(s.vertex) && !has_set_qualifier(s.fragment) && !s.samplers.empty());
            done.insert(pass.shader);
            parameters += std::string(name).find("guest") != std::string::npos ? s.parameters.size() : 0;
            zfast_parameters += std::string(name).find("zfast") != std::string::npos ? s.parameters.size() : 0;
            for (const pm::app::SlangParameter &parameter : s.parameters) {
                if (parameter.name == "WARP" && std::string(name).find("zfast") != std::string::npos) {
                    PM_CHECK(parameter.initial == 0.03f && parameter.minimum == 0 && parameter.maximum == 0.3f);
                }
            }
        }
    }
    std::printf("  %zu shaders, %zu parameters over the guest preset's passes, %zu of zfast\n", done.size(), parameters,
                zfast_parameters);
    PM_CHECK(done.size() == 19 && parameters == 246 && zfast_parameters == 10);
}

PM_TEST(cut_and_damaged_texts_do_it_no_harm) {
    // the real preset and a shader cut at every few bytes, and with a byte changed there: an answer, never a crash
    const std::string preset = read(folder + "/crt/crt-guest-advanced-ntsc.slangp");
    const std::string shader = read(folder + "/crt/shaders/crt-aperture.slang");
    PM_CHECK(!preset.empty() && !shader.empty());
    for (const std::string *text : {&preset, &shader}) {
        for (std::size_t at = 0; at < text->size(); at += 7) {
            std::string damaged = *text;
            // an opening bracket, the signs of the formats, a line end, a zero byte, a space
            static const char other[8] = {'(', '=', '"', '#', ';', 10, 0, ' '};
            damaged[at] = other[at % 8];
            for (const std::string &input : {text->substr(0, at), damaged}) {
                SlangPreset p;
                SlangShader s;
                std::string error;
                PM_CHECK(parse_slang_preset(input, p, error) || !error.empty());
                error.clear();
                PM_CHECK(translate_slang(input, s, error) || !error.empty());
            }
        }
    }
}

int main(int argc, char **argv) {
    if (argc > 1) {
        folder = argv[1];
    }
    return pmt::run_all();
}
