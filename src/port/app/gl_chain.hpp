#pragma once
// Runs a libretro "slang" preset (`slang.hpp`) on OpenGL 4.5: one program per pass, the picture of every pass but the
// last in a framebuffer of its own size, the last into the picture's rectangle of a target (docs/shader-chain.md,
// Step 74), after the runner of the user's 8-bit port.
//
// What the three presets need is done: the textures Source, Original, OriginalHistory0, Pass<n> and the pass aliases;
// the sizes (`<name>Size`, OutputSize, FinalViewportSize) and FrameCount; the parameters with their defaults and the
// preset's values; the passes' filtering, wrap, size (source, viewport, absolute) and float framebuffers.
// What the first two presets do not need is refused when the preset is loaded, with the reason: lookup textures,
// mip-mapped inputs, feedback, older history, sRGB framebuffers (the guest shader's, Step 75).
#include <SDL.h>
#include <SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "gl_api.hpp"
#include "picture_fit.hpp"
#include "slang.hpp"

namespace pm::app {

class GlChain {
  public:
    GlChain() = default;
    GlChain(const GlChain &) = delete;
    GlChain &operator=(const GlChain &) = delete;
    ~GlChain() { release(); }

    // Reads `folder`/`preset` (the folder of the preset is the one the shader paths are relative to), translates and
    // compiles every pass. A context must be current and `gl` loaded in it. False with the reason in `error`.
    bool load(const GlApi &gl, const std::string &preset_path, std::string &error) {
        release();
        gl_ = &gl;
        const bool ok = load_all(preset_path, error);
        if (!ok) {
            release();
        }
        return ok;
    }

    bool loaded() const { return !passes_.empty(); }
    std::size_t pass_count() const { return passes_.size(); }

    // The value of a parameter of the shaders (every pass that has it); false when none has.
    bool set_parameter(const std::string &name, float value) {
        bool found = false;
        for (Pass &p : passes_) {
            const auto at = p.values.find(name);
            if (at != p.values.end()) {
                at->second = value;
                found = true;
            }
        }
        return found;
    }

    // The picture `original` (`original_w` x `original_h`, RGBA8, its first row the picture's top) through the chain
    // into `rect` of `target` (a framebuffer, 0 for the window; `target_h` high), black around it.
    // `frame` counts the pictures. False with the reason in `error`.
    bool run(GLuint original, int original_w, int original_h, GLuint target, int target_h, const PictureFit &rect,
             unsigned frame, std::string &error) {
        const GlApi &gl = *gl_;
        const float black[4] = {0, 0, 0, 1};
        gl.ClearNamedFramebufferfv(target, GL_COLOR, 0, black);
        if (!size_passes(original_w, original_h, rect, error)) {
            return false;
        }
        for (std::size_t i = 0; i < passes_.size(); ++i) {
            Pass &p = passes_[i];
            const bool last = i + 1 == passes_.size();
            if (!last && !make_target(p)) {
                error =
                    "a framebuffer of " + std::to_string(p.out_w) + " x " + std::to_string(p.out_h) + " cannot be made";
                return false;
            }
            gl.BindFramebuffer(GL_FRAMEBUFFER, last ? target : p.target.framebuffer);
            if (last) {
                gl.Viewport(rect.x, target_h - rect.y - rect.h, rect.w, rect.h);
            } else {
                gl.Viewport(0, 0, p.out_w, p.out_h);
            }
            gl.UseProgram(p.program);
            for (const Input &in : p.inputs) {
                const GLuint texture =
                    in.ref.pass < 0 ? original : passes_[static_cast<std::size_t>(in.ref.pass)].target.texture;
                gl.BindTextureUnit(static_cast<GLuint>(in.unit), texture);
                gl.BindSampler(static_cast<GLuint>(in.unit), p.sampler);
            }
            fill_blocks(p, i, original_w, original_h, rect, frame);
            gl.BindVertexArray(last ? screen_array_ : chain_array_);
            gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        gl.BindVertexArray(0);
        const GLenum problem = gl.GetError();
        if (problem != GL_NO_ERROR) {
            error = "OpenGL error " + std::to_string(problem);
            return false;
        }
        return true;
    }

    void release() {
        if (gl_ == nullptr) {
            return;
        }
        const GlApi &gl = *gl_;
        for (Pass &p : passes_) {
            drop_target(p);
            for (Block &b : p.blocks) {
                gl.DeleteBuffers(1, &b.buffer);
            }
            if (p.sampler != 0) {
                gl.DeleteSamplers(1, &p.sampler);
            }
            if (p.program != 0) {
                gl.DeleteProgram(p.program);
            }
        }
        passes_.clear();
        for (GLuint *buffer : {&chain_buffer_, &screen_buffer_}) {
            if (*buffer != 0) {
                gl.DeleteBuffers(1, buffer);
                *buffer = 0;
            }
        }
        for (GLuint *array : {&chain_array_, &screen_array_}) {
            if (*array != 0) {
                gl.DeleteVertexArrays(1, array);
                *array = 0;
            }
        }
        gl_ = nullptr;
    }

  private:
    // A texture a shader reads: the picture itself (`pass` -1) or the output of a pass.
    struct Ref {
        int pass = -1;
    };
    struct Input {
        std::string name;
        int unit = 0;
        Ref ref;
    };
    enum class Kind { kMvp, kSize, kFinalViewportSize, kFrameCount, kFrameDirection, kParameter };
    struct Member {
        std::string name;
        GLint offset = 0;
        GLenum type = 0;
        Kind kind = Kind::kParameter;
        Ref ref; // of a size
    };
    struct Block {
        GLint binding = 0;
        GLint size = 0;
        GLuint buffer = 0;
        std::vector<Member> members;
        std::vector<std::uint8_t> bytes;
    };
    struct Target {
        GLuint texture = 0, framebuffer = 0;
        int w = 0, h = 0;
    };
    struct Pass {
        SlangPass setup;
        SlangShader shader;
        GLuint program = 0, sampler = 0;
        std::vector<Block> blocks;
        std::vector<Input> inputs;
        std::map<std::string, float> values; // the parameters
        Target target;
        int out_w = 0, out_h = 0;
        bool floating = false;
    };

    static std::string folder_of(const std::string &path) {
        const std::size_t slash = path.find_last_of("/\\");
        return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
    }

    static bool read_file(const std::string &path, std::string &text) {
        std::FILE *f = std::fopen(path.c_str(), "rb");
        if (f == nullptr) {
            return false;
        }
        char buffer[4096];
        text.clear();
        for (std::size_t n = 0; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) {
            text.append(buffer, n);
        }
        std::fclose(f);
        return true;
    }

    GLuint compile(GLenum kind, const std::string &source, const std::string &what, std::string &error) const {
        const GlApi &gl = *gl_;
        const GLuint shader = gl.CreateShader(kind);
        const char *text = source.c_str();
        gl.ShaderSource(shader, 1, &text, nullptr);
        gl.CompileShader(shader);
        GLint ok = 0;
        gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok == 0) {
            char log[2000] = {};
            gl.GetShaderInfoLog(shader, static_cast<GLsizei>(sizeof log - 1), nullptr, log);
            error = what + ": " + log;
            gl.DeleteShader(shader);
            return 0;
        }
        return shader;
    }

    bool load_all(const std::string &preset_path, std::string &error) {
        const GlApi &gl = *gl_;
        std::string text;
        if (!read_file(preset_path, text)) {
            error = preset_path + " cannot be read";
            return false;
        }
        SlangPreset preset;
        if (!parse_slang_preset(text, preset, error)) {
            error = preset_path + ": " + error;
            return false;
        }
        if (!preset.textures.empty()) {
            error = "lookup textures are not supported yet";
            return false;
        }
        const SlangPass &final_pass = preset.passes.back();
        if (final_pass.scale_type_x != SlangScale::kViewport || final_pass.scale_type_y != SlangScale::kViewport ||
            final_pass.scale_x != 1.0f || final_pass.scale_y != 1.0f) {
            error = "the last pass must be the size of the viewport";
            return false;
        }
        const std::string folder = folder_of(preset_path);
        for (std::size_t i = 0; i < preset.passes.size(); ++i) {
            passes_.emplace_back();
            Pass &p = passes_.back();
            p.setup = preset.passes[i];
            const std::string what = "pass " + std::to_string(i) + " (" + p.setup.shader + ")";
            if (p.setup.mipmap_input || p.setup.srgb_framebuffer) {
                error = what + ": mip-mapped inputs and sRGB framebuffers are not supported yet";
                return false;
            }
            if (!read_file(folder + p.setup.shader, text)) {
                error = what + " cannot be read";
                return false;
            }
            if (!translate_slang(text, p.shader, error)) {
                error = what + ": " + error;
                return false;
            }
            if (!set_format(p, error)) {
                error = what + ": " + error;
                return false;
            }
            for (const SlangParameter &parameter : p.shader.parameters) {
                p.values[parameter.name] = parameter.initial;
            }
            for (const SlangOverride &o : preset.overrides) {
                const auto at = p.values.find(o.name);
                if (at != p.values.end()) {
                    at->second = o.value;
                }
            }
            if (!build_program(p, what, error) || !reflect(p, i, preset, what, error)) {
                return false;
            }
        }
        const float quad[2][4][6] = {
            {{-1, -1, 0, 1, 0, 0}, {1, -1, 0, 1, 1, 0}, {-1, 1, 0, 1, 0, 1}, {1, 1, 0, 1, 1, 1}},
            {{-1, -1, 0, 1, 0, 1}, {1, -1, 0, 1, 1, 1}, {-1, 1, 0, 1, 0, 0}, {1, 1, 0, 1, 1, 0}}};
        for (int which = 0; which < 2;
             ++which) { // inside a framebuffer the picture stands as it is; to the window it is turned over
            GLuint &buffer = which == 0 ? chain_buffer_ : screen_buffer_;
            GLuint &array = which == 0 ? chain_array_ : screen_array_;
            gl.CreateBuffers(1, &buffer);
            gl.NamedBufferData(buffer, sizeof quad[which], quad[which], GL_STATIC_DRAW);
            gl.CreateVertexArrays(1, &array);
            gl.VertexArrayVertexBuffer(array, 0, buffer, 0, 6 * sizeof(float));
            gl.VertexArrayAttribFormat(array, 0, 4, GL_FLOAT, GL_FALSE, 0);
            gl.VertexArrayAttribFormat(array, 1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float));
            for (GLuint attribute = 0; attribute < 2; ++attribute) {
                gl.VertexArrayAttribBinding(array, attribute, 0);
                gl.EnableVertexArrayAttrib(array, attribute);
            }
        }
        return true;
    }

    // The storage of a pass's picture: the shader's own `#pragma format`, else the preset's float switch.
    static bool set_format(Pass &p, std::string &error) {
        const std::string &f = p.shader.format;
        if (f.empty()) {
            p.floating = p.setup.float_framebuffer;
        } else if (f == "R16G16B16A16_SFLOAT") {
            p.floating = true;
        } else if (f == "R8G8B8A8_UNORM") {
            p.floating = false;
        } else {
            error = "the format " + f + " is not supported";
            return false;
        }
        return true;
    }

    bool build_program(Pass &p, const std::string &what, std::string &error) {
        const GlApi &gl = *gl_;
        const GLuint vertex = compile(GL_VERTEX_SHADER, p.shader.vertex, what + " vertex stage", error);
        const GLuint fragment =
            vertex == 0 ? 0 : compile(GL_FRAGMENT_SHADER, p.shader.fragment, what + " fragment stage", error);
        if (vertex == 0 || fragment == 0) {
            if (vertex != 0) {
                gl.DeleteShader(vertex);
            }
            return false;
        }
        p.program = gl.CreateProgram();
        gl.AttachShader(p.program, vertex);
        gl.AttachShader(p.program, fragment);
        gl.LinkProgram(p.program);
        gl.DeleteShader(vertex);
        gl.DeleteShader(fragment);
        GLint ok = 0;
        gl.GetProgramiv(p.program, GL_LINK_STATUS, &ok);
        if (ok == 0) {
            char log[2000] = {};
            gl.GetProgramInfoLog(p.program, static_cast<GLsizei>(sizeof log - 1), nullptr, log);
            error = what + " link: " + log;
            return false;
        }
        gl.CreateSamplers(1, &p.sampler);
        const bool linear = p.setup.filter_linear;
        gl.SamplerParameteri(p.sampler, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        gl.SamplerParameteri(p.sampler, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        const GLint wrap = p.setup.wrap == SlangWrap::kEdge     ? GL_CLAMP_TO_EDGE
                           : p.setup.wrap == SlangWrap::kRepeat ? GL_REPEAT
                           : p.setup.wrap == SlangWrap::kMirror ? GL_MIRRORED_REPEAT
                                                                : GL_CLAMP_TO_BORDER;
        gl.SamplerParameteri(p.sampler, GL_TEXTURE_WRAP_S, wrap);
        gl.SamplerParameteri(p.sampler, GL_TEXTURE_WRAP_T, wrap);
        const float border[4] = {0, 0, 0, 0};
        gl.SamplerParameterfv(p.sampler, GL_TEXTURE_BORDER_COLOR, border);
        return true;
    }

    // What a texture name stands for in pass `index`: Source, Original, OriginalHistory0, Pass<n>, an alias.
    bool resolve(const std::string &name, std::size_t index, const SlangPreset &preset, Ref &ref) const {
        if (name == "Source") {
            ref.pass = static_cast<int>(index) - 1;
            return true;
        }
        if (name == "Original" || name == "OriginalHistory0") {
            ref.pass = -1;
            return true;
        }
        if (name.compare(0, 4, "Pass") == 0 && name.size() > 4) {
            const std::string digits = name.substr(4);
            if (digits.find_first_not_of("0123456789") == std::string::npos) {
                const std::size_t n = static_cast<std::size_t>(std::atoi(digits.c_str()));
                if (n < index) {
                    ref.pass = static_cast<int>(n);
                    return true;
                }
            }
        }
        for (std::size_t n = 0; n < index; ++n) {
            if (!preset.passes[n].alias.empty() && preset.passes[n].alias == name) {
                ref.pass = static_cast<int>(n);
                return true;
            }
        }
        return false;
    }

    bool reflect(Pass &p, std::size_t index, const SlangPreset &preset, const std::string &what, std::string &error) {
        const GlApi &gl = *gl_;
        for (const SlangSampler &s : p.shader.samplers) {
            Input in;
            in.name = s.name;
            in.unit = s.binding;
            if (!resolve(s.name, index, preset, in.ref)) {
                error = what + ": the texture " + s.name + " is not supported yet";
                return false;
            }
            p.inputs.push_back(in);
        }
        GLint blocks = 0;
        gl.GetProgramiv(p.program, GL_ACTIVE_UNIFORM_BLOCKS, &blocks);
        for (GLint b = 0; b < blocks; ++b) {
            Block block;
            GLint count = 0;
            gl.GetActiveUniformBlockiv(p.program, static_cast<GLuint>(b), GL_UNIFORM_BLOCK_BINDING, &block.binding);
            gl.GetActiveUniformBlockiv(p.program, static_cast<GLuint>(b), GL_UNIFORM_BLOCK_DATA_SIZE, &block.size);
            gl.GetActiveUniformBlockiv(p.program, static_cast<GLuint>(b), GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS, &count);
            std::vector<GLint> indices(static_cast<std::size_t>(count)), offsets(indices.size()), types(indices.size());
            gl.GetActiveUniformBlockiv(p.program, static_cast<GLuint>(b), GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES,
                                       indices.data());
            std::vector<GLuint> unsigned_indices(indices.begin(), indices.end());
            gl.GetActiveUniformsiv(p.program, count, unsigned_indices.data(), GL_UNIFORM_OFFSET, offsets.data());
            gl.GetActiveUniformsiv(p.program, count, unsigned_indices.data(), GL_UNIFORM_TYPE, types.data());
            for (std::size_t m = 0; m < indices.size(); ++m) {
                char name[128] = {};
                gl.GetActiveUniformName(p.program, unsigned_indices[m], sizeof name - 1, nullptr, name);
                Member member;
                member.name = name;
                const std::size_t dot = member.name.find_last_of('.'); // (a block's members are named "Push.Size")
                if (dot != std::string::npos) {
                    member.name.erase(0, dot + 1);
                }
                member.offset = offsets[m];
                member.type = static_cast<GLenum>(types[m]);
                if (!classify(member, p, index, preset)) {
                    error = what + ": the uniform " + member.name + " is not supported yet";
                    return false;
                }
                block.members.push_back(member);
            }
            block.bytes.assign(static_cast<std::size_t>(block.size), 0);
            gl.CreateBuffers(1, &block.buffer);
            gl.NamedBufferData(block.buffer, block.size, nullptr, GL_DYNAMIC_DRAW);
            p.blocks.push_back(block);
        }
        return true;
    }

    bool classify(Member &m, const Pass &p, std::size_t index, const SlangPreset &preset) const {
        const std::string &n = m.name;
        if (n == "MVP") {
            m.kind = Kind::kMvp;
        } else if (n == "FrameCount") {
            m.kind = Kind::kFrameCount;
        } else if (n == "FrameDirection") {
            m.kind = Kind::kFrameDirection;
        } else if (n == "FinalViewportSize") {
            m.kind = Kind::kFinalViewportSize;
        } else if (n == "OutputSize") {
            m.kind = Kind::kSize;
            m.ref.pass = static_cast<int>(index); // this pass's own picture
        } else if (n.size() > 4 && n.compare(n.size() - 4, 4, "Size") == 0 &&
                   resolve(n.substr(0, n.size() - 4), index, preset, m.ref)) {
            m.kind = Kind::kSize;
        } else if (p.values.count(n) != 0) {
            m.kind = Kind::kParameter;
        } else {
            return false;
        }
        return true;
    }

    static int sized(SlangScale type, float scale, int input, int viewport) {
        const float v = type == SlangScale::kSource     ? static_cast<float>(input) * scale
                        : type == SlangScale::kViewport ? static_cast<float>(viewport) * scale
                                                        : scale;
        return std::max(1, static_cast<int>(std::lround(v)));
    }

    bool size_passes(int original_w, int original_h, const PictureFit &rect, std::string &error) {
        int in_w = original_w, in_h = original_h;
        for (std::size_t i = 0; i < passes_.size(); ++i) {
            Pass &p = passes_[i];
            if (i + 1 == passes_.size()) {
                p.out_w = rect.w;
                p.out_h = rect.h;
            } else {
                p.out_w = sized(p.setup.scale_type_x, p.setup.scale_x, in_w, rect.w);
                p.out_h = sized(p.setup.scale_type_y, p.setup.scale_y, in_h, rect.h);
                if (p.out_w > 16384 || p.out_h > 16384) {
                    error = "a pass would be " + std::to_string(p.out_w) + " x " + std::to_string(p.out_h);
                    return false;
                }
            }
            in_w = p.out_w;
            in_h = p.out_h;
        }
        return true;
    }

    bool make_target(Pass &p) {
        const GlApi &gl = *gl_;
        if (p.target.texture != 0 && p.target.w == p.out_w && p.target.h == p.out_h) {
            return true;
        }
        drop_target(p);
        gl.CreateTextures(GL_TEXTURE_2D, 1, &p.target.texture);
        gl.TextureStorage2D(p.target.texture, 1, p.floating ? GL_RGBA16F : GL_RGBA8, p.out_w, p.out_h);
        gl.CreateFramebuffers(1, &p.target.framebuffer);
        gl.NamedFramebufferTexture(p.target.framebuffer, GL_COLOR_ATTACHMENT0, p.target.texture, 0);
        if (gl.CheckNamedFramebufferStatus(p.target.framebuffer, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            drop_target(p);
            return false;
        }
        p.target.w = p.out_w;
        p.target.h = p.out_h;
        return true;
    }

    void drop_target(Pass &p) {
        if (p.target.framebuffer != 0) {
            gl_->DeleteFramebuffers(1, &p.target.framebuffer);
        }
        if (p.target.texture != 0) {
            gl_->DeleteTextures(1, &p.target.texture);
        }
        p.target = Target();
    }

    static void put(std::vector<std::uint8_t> &bytes, GLint offset, const void *value, std::size_t size) {
        if (offset >= 0 && static_cast<std::size_t>(offset) + size <= bytes.size()) {
            std::memcpy(&bytes[static_cast<std::size_t>(offset)], value, size);
        }
    }

    void fill_blocks(Pass &p, std::size_t index, int original_w, int original_h, const PictureFit &rect,
                     unsigned frame) {
        const GlApi &gl = *gl_;
        const auto size_of = [&](const Ref &r, float out[4]) {
            const int w = r.pass < 0 ? original_w : passes_[static_cast<std::size_t>(r.pass)].out_w;
            const int h = r.pass < 0 ? original_h : passes_[static_cast<std::size_t>(r.pass)].out_h;
            out[0] = static_cast<float>(w);
            out[1] = static_cast<float>(h);
            out[2] = 1.0f / static_cast<float>(w);
            out[3] = 1.0f / static_cast<float>(h);
        };
        (void)index;
        for (Block &b : p.blocks) {
            for (const Member &m : b.members) {
                float v[16] = {};
                switch (m.kind) {
                case Kind::kMvp:
                    v[0] = v[5] = v[10] = v[15] = 1.0f;
                    put(b.bytes, m.offset, v, sizeof v);
                    break;
                case Kind::kSize:
                    size_of(m.ref, v);
                    put(b.bytes, m.offset, v, 4 * sizeof(float));
                    break;
                case Kind::kFinalViewportSize:
                    v[0] = static_cast<float>(rect.w);
                    v[1] = static_cast<float>(rect.h);
                    v[2] = 1.0f / v[0];
                    v[3] = 1.0f / v[1];
                    put(b.bytes, m.offset, v, 4 * sizeof(float));
                    break;
                case Kind::kFrameCount:
                    put(b.bytes, m.offset, &frame, sizeof frame);
                    break;
                case Kind::kFrameDirection: {
                    const std::int32_t forward = 1;
                    put(b.bytes, m.offset, &forward, sizeof forward);
                    break;
                }
                case Kind::kParameter:
                    v[0] = p.values[m.name];
                    put(b.bytes, m.offset, v, sizeof(float));
                    break;
                }
            }
            gl.NamedBufferSubData(b.buffer, 0, b.size, b.bytes.data());
            gl.BindBufferBase(GL_UNIFORM_BUFFER, static_cast<GLuint>(b.binding), b.buffer);
        }
    }

    const GlApi *gl_ = nullptr;
    std::vector<Pass> passes_;
    GLuint chain_buffer_ = 0, screen_buffer_ = 0, chain_array_ = 0, screen_array_ = 0;
};

} // namespace pm::app
