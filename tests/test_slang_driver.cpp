// Every shader of the three presets, as `translate_slang` gives it, compiled and linked by the machine's own OpenGL 4.5
// driver (Step 73). Nothing is drawn: that is the pass runner's (Step 74). It needs a desktop and OpenGL 4.5; without
// them it ends with 77 (skipped).
//
//   test_slang_driver <third-party/crt-shaders folder>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "presenter.hpp"
#include "slang.hpp"

namespace {

constexpr int kSkipped = 77;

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

template <typename F> bool load(F &f, const char *name) {
    void *address = SDL_GL_GetProcAddress(name);
    std::memcpy(&f, &address, sizeof f);
    return address != nullptr;
}

struct Gl {
    GLuint(APIENTRY *create_shader)(GLenum);
    void(APIENTRY *shader_source)(GLuint, GLsizei, const char *const *, const GLint *);
    void(APIENTRY *compile_shader)(GLuint);
    void(APIENTRY *get_shader)(GLuint, GLenum, GLint *);
    void(APIENTRY *shader_log)(GLuint, GLsizei, GLsizei *, char *);
    GLuint(APIENTRY *create_program)();
    void(APIENTRY *attach_shader)(GLuint, GLuint);
    void(APIENTRY *link_program)(GLuint);
    void(APIENTRY *get_program)(GLuint, GLenum, GLint *);
    void(APIENTRY *program_log)(GLuint, GLsizei, GLsizei *, char *);
    void(APIENTRY *delete_shader)(GLuint);
    void(APIENTRY *delete_program)(GLuint);

    bool open() {
        return load(create_shader, "glCreateShader") && load(shader_source, "glShaderSource") &&
               load(compile_shader, "glCompileShader") && load(get_shader, "glGetShaderiv") &&
               load(shader_log, "glGetShaderInfoLog") && load(create_program, "glCreateProgram") &&
               load(attach_shader, "glAttachShader") && load(link_program, "glLinkProgram") &&
               load(get_program, "glGetProgramiv") && load(program_log, "glGetProgramInfoLog") &&
               load(delete_shader, "glDeleteShader") && load(delete_program, "glDeleteProgram");
    }

    GLuint compile(GLenum kind, const std::string &source) const {
        const GLuint shader = create_shader(kind);
        const char *text = source.c_str();
        shader_source(shader, 1, &text, nullptr);
        compile_shader(shader);
        GLint ok = 0;
        get_shader(shader, GL_COMPILE_STATUS, &ok);
        if (ok == 0) {
            char log[2000] = {};
            shader_log(shader, static_cast<GLsizei>(sizeof log - 1), nullptr, log);
            std::printf("%s\n", log);
            delete_shader(shader);
            return 0;
        }
        return shader;
    }

    bool program(const pm::app::SlangShader &s) const {
        const GLuint vertex = compile(GL_VERTEX_SHADER, s.vertex), fragment = compile(GL_FRAGMENT_SHADER, s.fragment);
        GLint ok = 0;
        if (vertex != 0 && fragment != 0) {
            const GLuint p = create_program();
            attach_shader(p, vertex);
            attach_shader(p, fragment);
            link_program(p);
            get_program(p, GL_LINK_STATUS, &ok);
            if (ok == 0) {
                char log[2000] = {};
                program_log(p, static_cast<GLsizei>(sizeof log - 1), nullptr, log);
                std::printf("%s\n", log);
            }
            delete_program(p);
        }
        if (vertex != 0) {
            delete_shader(vertex);
        }
        if (fragment != 0) {
            delete_shader(fragment);
        }
        return ok != 0;
    }
};

} // namespace

int main(int argc, char **argv) {
    const std::string folder = argc > 1 ? argv[1] : "";
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("skipped: no video: %s\n", SDL_GetError());
        return kSkipped;
    }
    pm::app::Presenter presenter(336, 240);
    Gl gl = {};
    if (!presenter.open("test shaders", 336, 240, SDL_WINDOW_HIDDEN, pm::app::Presenter::Choice::kAuto) ||
        !presenter.uses_gl() || !gl.open()) {
        std::printf("skipped: no OpenGL 4.5: %s\n", presenter.gl_failure().c_str());
        return kSkipped;
    }
    std::set<std::string> done;
    int failures = 0;
    for (const char *name : {"crt-guest-advanced-ntsc.slangp", "zfast-crt-composite.slangp", "crt-aperture.slangp"}) {
        pm::app::SlangPreset preset;
        std::string error;
        if (!pm::app::parse_slang_preset(read(folder + "/crt/" + name), preset, error)) {
            std::printf("FAIL: %s: %s\n", name, error.c_str());
            ++failures;
            continue;
        }
        for (const pm::app::SlangPass &pass : preset.passes) {
            if (!done.insert(pass.shader).second) {
                continue;
            }
            pm::app::SlangShader shader;
            if (!pm::app::translate_slang(read(folder + "/crt/" + pass.shader), shader, error) || !gl.program(shader)) {
                std::printf("FAIL: %s %s\n", pass.shader.c_str(), error.c_str());
                ++failures;
            }
        }
    }
    std::printf("%zu shaders compiled and linked, %d failures\n", done.size(), failures);
    presenter.close();
    SDL_Quit();
    return failures == 0 && done.size() == 19 ? 0 : 1;
}
