#pragma once
// The CRT shader presets of libretro's "slang" format read, and their shaders turned into GLSL for OpenGL
// (docs/shader-readers.md, Step 73), after the reader of the user's 8-bit port. Text in, text and numbers out: no files
// and no OpenGL here.
//
//   a PRESET (.slangp)  lists the passes (shader file, filtering, size, framebuffer format, alias), the lookup
//                       textures and the values of parameters it sets
//   a SHADER (.slang)   is Vulkan-style GLSL: one file with a vertex and a fragment part (`#pragma stage`), parameters
//                       (`#pragma parameter`), a push-constant block and uniform blocks with `set =` and `binding =`.
//                       `translate_slang` gives the two stages for OpenGL 4.5: the push constants become a uniform
//                       block at binding 1, `set =` goes; the samplers keep their binding numbers (the texture units)
//                       and are listed with their names, which say what is to be bound to them
//
// What the three presets do not use is refused (`#include`, `#reference`) rather than half done.
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace pm::app {

enum class SlangScale { kSource, kViewport, kAbsolute }; // sized from the pass's input, the viewport, or in pixels
enum class SlangWrap { kBorder, kEdge, kRepeat, kMirror };

struct SlangPass {
    std::string shader; // relative to the preset's folder
    std::string alias;
    bool filter_linear = false, mipmap_input = false, float_framebuffer = false, srgb_framebuffer = false;
    SlangWrap wrap = SlangWrap::kBorder;
    SlangScale scale_type_x = SlangScale::kSource, scale_type_y = SlangScale::kSource;
    float scale_x = 1, scale_y = 1;
    bool scale_set = false; // the preset says how the pass is sized (else: its input, and the last pass the viewport)
};

struct SlangTexture {
    std::string name, path; // the path relative to the preset's folder
    bool linear = false, mipmap = false;
    SlangWrap wrap = SlangWrap::kBorder;
};

struct SlangOverride { // a parameter value the preset sets
    std::string name;
    float value = 0;
};

struct SlangPreset {
    std::vector<SlangPass> passes;
    std::vector<SlangTexture> textures;
    std::vector<SlangOverride> overrides;
};

struct SlangParameter {
    std::string name, description;
    float initial = 0, minimum = 0, maximum = 0, step = 0;
};

struct SlangSampler {
    std::string name;
    int binding = 0;
};

struct SlangShader {
    std::string vertex, fragment; // GLSL 450
    std::vector<SlangParameter> parameters;
    std::vector<SlangSampler> samplers;
    std::string format; // the `#pragma format` of the shader (empty: none)
};

namespace slang_detail {

constexpr std::size_t kMaxPasses = 32;

inline bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; }
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_word(char c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

inline std::string trim(const std::string &s) {
    std::size_t from = 0, to = s.size();
    while (from < to && is_space(s[from])) {
        ++from;
    }
    while (to > from && is_space(s[to - 1])) {
        --to;
    }
    return s.substr(from, to - from);
}

inline bool starts(const std::string &s, std::size_t at, const char *with) {
    return s.compare(at, std::string::traits_type::length(with), with) == 0;
}

// The lines of a text, each with its end.
inline std::vector<std::string> lines(const std::string &text) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = text.find('\n', at);
        const std::size_t next = end == std::string::npos ? text.size() : end + 1;
        out.push_back(text.substr(at, next - at));
        at = next;
    }
    return out;
}

inline bool truth(const std::string &v) { return v == "true" || v == "1" || v == "True" || v == "TRUE"; }

inline float number(const std::string &v) { return std::strtof(v.c_str(), nullptr); }

inline SlangScale scale_type(const std::string &v) {
    return v == "viewport" ? SlangScale::kViewport : v == "absolute" ? SlangScale::kAbsolute : SlangScale::kSource;
}

inline SlangWrap wrap_mode(const std::string &v) {
    return v == "clamp_to_edge"     ? SlangWrap::kEdge
           : v == "repeat"          ? SlangWrap::kRepeat
           : v == "mirrored_repeat" ? SlangWrap::kMirror
                                    : SlangWrap::kBorder;
}

// For a key `prefix` followed by a number only: the number; else -1.
inline int numbered(const std::string &key, const char *prefix) {
    const std::size_t n = std::string::traits_type::length(prefix);
    if (key.size() <= n || key.size() > n + 3 || key.compare(0, n, prefix) != 0) {
        return -1;
    }
    for (std::size_t i = n; i < key.size(); ++i) {
        if (!is_digit(key[i])) {
            return -1;
        }
    }
    return std::atoi(key.c_str() + n);
}

// A key of pass `n`; false when the key is not one.
inline bool pass_key(SlangPreset &p, const std::string &key, const std::string &value) {
    static const char *const prefixes[] = {
        "shader",           "filter_linear", "wrap_mode",    "mipmap_input", "float_framebuffer",
        "srgb_framebuffer", "alias",         "scale_type_x", "scale_type_y", "scale_type",
        "scale_x",          "scale_y",       "scale"};
    for (std::size_t which = 0; which < sizeof prefixes / sizeof prefixes[0]; ++which) {
        const int n = numbered(key, prefixes[which]);
        if (n < 0 || static_cast<std::size_t>(n) >= kMaxPasses) {
            continue;
        }
        if (p.passes.size() <= static_cast<std::size_t>(n)) {
            p.passes.resize(static_cast<std::size_t>(n) + 1);
        }
        SlangPass &pass = p.passes[static_cast<std::size_t>(n)];
        const std::string name = prefixes[which];
        if (name == "shader") {
            pass.shader = value;
        } else if (name == "filter_linear") {
            pass.filter_linear = truth(value);
        } else if (name == "wrap_mode") {
            pass.wrap = wrap_mode(value);
        } else if (name == "mipmap_input") {
            pass.mipmap_input = truth(value);
        } else if (name == "float_framebuffer") {
            pass.float_framebuffer = truth(value);
        } else if (name == "srgb_framebuffer") {
            pass.srgb_framebuffer = truth(value);
        } else if (name == "alias") {
            pass.alias = value;
        } else {
            pass.scale_set = true;
            if (name == "scale_type_x" || name == "scale_type") {
                pass.scale_type_x = scale_type(value);
            }
            if (name == "scale_type_y" || name == "scale_type") {
                pass.scale_type_y = scale_type(value);
            }
            if (name == "scale_x" || name == "scale") {
                pass.scale_x = number(value);
            }
            if (name == "scale_y" || name == "scale") {
                pass.scale_y = number(value);
            }
        }
        return true;
    }
    return false;
}

// `Name = path`, `Name_linear`, `Name_mipmap`, `Name_wrap_mode` of a lookup texture; false when the key is none.
inline bool texture_key(SlangPreset &p, const std::string &key, const std::string &value) {
    for (SlangTexture &t : p.textures) {
        if (key == t.name) {
            t.path = value;
        } else if (key == t.name + "_linear") {
            t.linear = truth(value);
        } else if (key == t.name + "_mipmap") {
            t.mipmap = truth(value);
        } else if (key == t.name + "_wrap_mode") {
            t.wrap = wrap_mode(value);
        } else {
            continue;
        }
        return true;
    }
    return false;
}

// The inside of a `layout(...)` made fit for OpenGL.
inline std::string fix_layout(const std::string &inside) {
    std::string out;
    for (std::size_t at = 0; at <= inside.size();) {
        std::size_t comma = inside.find(',', at);
        comma = comma == std::string::npos ? inside.size() : comma;
        std::string piece = trim(inside.substr(at, comma - at));
        at = comma + 1;
        if (piece.empty() || (starts(piece, 0, "set") && (piece.size() == 3 || !is_word(piece[3])))) {
            continue;
        }
        if (piece == "push_constant") {
            piece = "std140, binding = 1";
        }
        out += out.empty() ? piece : ", " + piece;
    }
    return out;
}

// A line with every `layout(...)` qualifier changed by `fix_layout`; false when one is not closed on its line.
inline bool convert_line(const std::string &line, std::string &out) {
    for (std::size_t i = 0; i < line.size();) {
        if (starts(line, i, "layout") && (i == 0 || !is_word(line[i - 1]))) {
            std::size_t open = i + 6;
            while (open < line.size() && (line[open] == ' ' || line[open] == '\t')) {
                ++open;
            }
            if (open < line.size() && line[open] == '(') {
                const std::size_t close = line.find(')', open);
                if (close == std::string::npos) {
                    return false;
                }
                out += "layout(" + fix_layout(line.substr(open + 1, close - open - 1)) + ")";
                i = close + 1;
                continue;
            }
        }
        out += line[i++];
    }
    return true;
}

// `NAME "description" initial minimum maximum [step]`, the rest of a `#pragma parameter` line.
inline bool parameter(const std::string &rest, SlangParameter &p) {
    const std::string s = trim(rest);
    std::size_t at = 0;
    while (at < s.size() && !is_space(s[at])) {
        ++at;
    }
    p.name = s.substr(0, at);
    const std::size_t open = s.find('"', at);
    const std::size_t close = open == std::string::npos ? std::string::npos : s.find('"', open + 1);
    if (p.name.empty() || close == std::string::npos) {
        return false;
    }
    p.description = s.substr(open + 1, close - open - 1);
    const char *c = s.c_str() + close + 1;
    float values[4] = {0, 0, 0, 0};
    int got = 0;
    for (; got < 4; ++got) {
        char *end = nullptr;
        values[got] = std::strtof(c, &end);
        if (end == c) {
            break;
        }
        c = end;
    }
    p.initial = values[0];
    p.minimum = values[1];
    p.maximum = values[2];
    p.step = values[3];
    return got >= 3;
}

// The `uniform sampler2D NAME` declarations that have a binding.
inline void find_samplers(const std::string &text, std::vector<SlangSampler> &out) {
    for (const std::string &line : lines(text)) {
        const std::size_t type = line.find("sampler2D");
        const std::size_t layout = line.find("layout"), uniform = line.find("uniform"), binding = line.find("binding");
        if (type == std::string::npos || layout >= type || uniform >= type || binding >= type) {
            continue;
        }
        std::size_t at = binding + 7;
        while (at < line.size() && (line[at] == ' ' || line[at] == '=')) {
            ++at;
        }
        if (at >= line.size() || !is_digit(line[at])) {
            continue;
        }
        SlangSampler s;
        s.binding = std::atoi(line.c_str() + at);
        at = type + 9;
        while (at < line.size() && is_space(line[at])) {
            ++at;
        }
        while (at < line.size() && is_word(line[at])) {
            s.name += line[at++];
        }
        bool known = s.name.empty();
        for (const SlangSampler &other : out) {
            known = known || other.name == s.name;
        }
        if (!known) {
            out.push_back(s);
        }
    }
}

} // namespace slang_detail

// Reads a preset. False with the reason in `error`.
inline bool parse_slang_preset(const std::string &text, SlangPreset &preset, std::string &error) {
    using namespace slang_detail;
    preset = SlangPreset();
    std::vector<std::pair<std::string, std::string>> entries;
    for (const std::string &raw : lines(text)) {
        const std::string line = trim(raw);
        if (starts(line, 0, "#reference")) {
            error = "a #reference is not supported";
            return false;
        }
        const std::size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) {
            continue;
        }
        std::string value = line.substr(eq + 1);
        const std::size_t comment = value.find(" #");
        if (comment != std::string::npos) {
            value.resize(comment);
        }
        value = trim(value);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = trim(value.substr(1, value.size() - 2));
        }
        entries.emplace_back(trim(line.substr(0, eq)), value);
    }
    long declared = -1;
    for (const auto &[key, value] : entries) { // first the count and the textures' names, wherever they stand
        if (key == "shaders") {
            declared = std::atol(value.c_str());
        } else if (key == "textures") {
            for (std::size_t at = 0; at <= value.size();) {
                std::size_t semi = value.find(';', at);
                semi = semi == std::string::npos ? value.size() : semi;
                const std::string name = trim(value.substr(at, semi - at));
                at = semi + 1;
                if (!name.empty()) {
                    preset.textures.push_back(SlangTexture());
                    preset.textures.back().name = name;
                }
            }
        }
    }
    for (const auto &[key, value] : entries) {
        if (key == "shaders" || key == "textures" || pass_key(preset, key, value) || texture_key(preset, key, value)) {
            continue;
        }
        if (!value.empty() && (is_digit(value[0]) || value[0] == '-' || value[0] == '.')) {
            preset.overrides.push_back({key, number(value)});
        }
    }
    if (preset.passes.empty() || (declared >= 0 && static_cast<std::size_t>(declared) != preset.passes.size())) {
        error = "the preset's pass list is not complete";
        return false;
    }
    for (const SlangPass &pass : preset.passes) {
        if (pass.shader.empty()) {
            error = "a pass has no shader";
            return false;
        }
    }
    for (const SlangTexture &t : preset.textures) {
        if (t.path.empty()) {
            error = "a texture has no file: " + t.name;
            return false;
        }
    }
    SlangPass &last = preset.passes.back();
    if (!last.scale_set) {
        last.scale_type_x = last.scale_type_y = SlangScale::kViewport;
    }
    return true;
}

// Turns the text of a .slang file into the two stages and the lists. False with the reason in `error`.
inline bool translate_slang(const std::string &text, SlangShader &shader, std::string &error) {
    using namespace slang_detail;
    shader = SlangShader();
    std::string common, vertex, fragment;
    std::string *current = &common;
    bool has_vertex = false, has_fragment = false;
    for (const std::string &line : lines(text)) {
        std::size_t at = 0;
        while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) {
            ++at;
        }
        if (starts(line, at, "#include")) {
            error = "an #include is not supported";
            return false;
        }
        if (starts(line, at, "#pragma")) {
            const std::string rest = trim(line.substr(at + 7));
            const std::size_t word = rest.find_first_of(" \t");
            const std::string pragma = rest.substr(0, word);
            const std::string argument = word == std::string::npos ? std::string() : trim(rest.substr(word));
            bool taken = true;
            if (pragma == "stage" && argument == "vertex") {
                current = &vertex;
                has_vertex = true;
            } else if (pragma == "stage" && argument == "fragment") {
                current = &fragment;
                has_fragment = true;
            } else if (pragma == "parameter") {
                SlangParameter p;
                if (!parameter(argument, p)) {
                    error = "a parameter cannot be read: " + argument;
                    return false;
                }
                bool known = false;
                for (const SlangParameter &other : shader.parameters) {
                    known = known || other.name == p.name; // declared once is enough
                }
                if (!known) {
                    shader.parameters.push_back(p);
                }
            } else if (pragma == "format") {
                shader.format = argument;
            } else if (pragma != "name") {
                taken = false; // (an ordinary GLSL pragma stays)
            }
            if (taken) {
                *current += "\n"; // keeps the line count
                continue;
            }
        }
        if (!convert_line(line, *current)) {
            error = "a layout qualifier is not closed";
            return false;
        }
    }
    if (!has_vertex || !has_fragment || common.empty()) {
        error = "the shader has no vertex or no fragment stage";
        return false;
    }
    shader.vertex = common + vertex;
    shader.fragment = common + fragment;
    find_samplers(shader.fragment, shader.samplers);
    return true;
}

} // namespace pm::app
