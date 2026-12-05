#pragma once
// The window and the way the picture gets onto it (docs/picture-path.md, Step 72). Two paths that look the same:
//
//   OpenGL 4.5   the one used when the machine has it; the CRT shaders of the later steps draw on it
//   SDL renderer the one used otherwise, and by the test runs without a window
//
// Both place the picture with `fit_picture`. The machine's picture is enlarged by a whole number with sharp pixels and
// then drawn at the exact size smoothly; the smoothed picture of the unlocked frame rate is drawn smoothly at once.
// The OpenGL path needs no shader for this: it copies framebuffers. Nothing is linked for it: its functions are asked
// for from SDL at run time.
#include <SDL.h>
#include <SDL_opengl.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "picture_fit.hpp"

namespace pm::app {

class Presenter {
  public:
    // kUnavailableGl asks for an OpenGL that does not exist: for the test of the fall back to the SDL renderer.
    enum class Choice { kAuto, kSdl, kUnavailableGl };

    // `picture_w` x `picture_h`: the machine's picture (the shape every picture is drawn in).
    Presenter(int picture_w, int picture_h) : picture_w_(picture_w), picture_h_(picture_h) {}
    Presenter(const Presenter &) = delete;
    Presenter &operator=(const Presenter &) = delete;
    ~Presenter() { close(); }

    // Makes the window and what draws on it. False when not even the SDL renderer can be made (SDL_GetError).
    bool open(const char *title, int w, int h, Uint32 window_flags, Choice choice) {
        close();
        if (choice != Choice::kSdl && open_gl(title, w, h, window_flags, choice == Choice::kUnavailableGl)) {
            return true;
        }
        close();
        window_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, window_flags);
        if (window_ == nullptr) {
            return false;
        }
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_PRESENTVSYNC);
        if (renderer_ == nullptr) {
            renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
        }
        if (renderer_ == nullptr) {
            return false;
        }
        texture_ = make_texture(picture_w_, picture_h_, SDL_TEXTUREACCESS_STREAMING, false);
        return texture_ != nullptr;
    }

    SDL_Window *window() const { return window_; }
    bool uses_gl() const { return context_ != nullptr; }
    const std::string &gl_failure() const { return gl_failure_; } // why OpenGL is not used (empty: it is, or not tried)

    // The machine's picture (`picture_w` x `picture_h`, ARGB, `pitch` bytes a row) on the window.
    void show(const void *pixels, int pitch) {
        int out_w = 0, out_h = 0;
        output_size(out_w, out_h);
        if (out_w <= 0 || out_h <= 0) {
            return; // minimized
        }
        if (uses_gl()) {
            draw_gl_sharp(pixels, pitch, 0, out_w, out_h);
            SDL_GL_SwapWindow(window_);
        } else {
            draw_sdl_sharp(pixels, pitch, nullptr, out_w, out_h);
            SDL_RenderPresent(renderer_);
        }
    }

    // A finer picture of the same shape (`w` x `h`, ARGB), drawn smoothly to the size of the window. False when it
    // cannot be (then the caller shows the machine's picture).
    bool show_smooth(const std::uint32_t *pixels, int w, int h) {
        int out_w = 0, out_h = 0;
        output_size(out_w, out_h);
        if (out_w <= 0 || out_h <= 0) {
            return true;
        }
        if (uses_gl()) {
            if (!draw_gl_smooth(pixels, w, h, 0, out_w, out_h)) {
                return false;
            }
            SDL_GL_SwapWindow(window_);
        } else {
            if (!draw_sdl_smooth(pixels, w, h, nullptr, out_w, out_h)) {
                return false;
            }
            SDL_RenderPresent(renderer_);
        }
        return true;
    }

    // For the test: what `show` (or, with `smooth`, `show_smooth`) draws on an output of `out_w` x `out_h`, read back
    // from an off-screen picture of that size. `w` x `h` are the size of `pixels` (of `show`: the machine's picture).
    bool capture(const std::uint32_t *pixels, int w, int h, bool smooth, int out_w, int out_h,
                 std::vector<std::uint32_t> &out) {
        out.assign(static_cast<std::size_t>(out_w) * static_cast<std::size_t>(out_h), 0);
        const int pitch = w * static_cast<int>(sizeof(std::uint32_t));
        if (uses_gl()) {
            Surface target;
            if (!make_surface(target, out_w, out_h)) {
                return false;
            }
            bool ok = true;
            if (smooth) {
                ok = draw_gl_smooth(pixels, w, h, target.framebuffer, out_w, out_h);
            } else {
                draw_gl_sharp(pixels, pitch, target.framebuffer, out_w, out_h);
            }
            std::vector<std::uint32_t> rows(out.size());
            gl_.bind_framebuffer(GL_READ_FRAMEBUFFER, target.framebuffer);
            gl_.read_pixels(0, 0, out_w, out_h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, rows.data());
            gl_.bind_framebuffer(GL_READ_FRAMEBUFFER, 0);
            for (int y = 0; y < out_h; ++y) { // OpenGL's first row is the bottom one
                std::memcpy(&out[static_cast<std::size_t>(y) * static_cast<std::size_t>(out_w)],
                            &rows[static_cast<std::size_t>(out_h - 1 - y) * static_cast<std::size_t>(out_w)],
                            static_cast<std::size_t>(out_w) * sizeof(std::uint32_t));
            }
            drop_surface(target);
            return ok && gl_.get_error() == GL_NO_ERROR;
        }
        SDL_Texture *target = make_texture(out_w, out_h, SDL_TEXTUREACCESS_TARGET, false);
        if (target == nullptr) {
            return false;
        }
        bool ok = true;
        if (smooth) {
            ok = draw_sdl_smooth(pixels, w, h, target, out_w, out_h);
        } else {
            draw_sdl_sharp(pixels, pitch, target, out_w, out_h);
        }
        ok = SDL_SetRenderTarget(renderer_, target) == 0 && ok;
        ok = SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888, out.data(),
                                  out_w * static_cast<int>(sizeof(std::uint32_t))) == 0 &&
             ok;
        SDL_SetRenderTarget(renderer_, nullptr);
        SDL_DestroyTexture(target);
        return ok;
    }

    void close() {
        if (context_ != nullptr) {
            drop_surface(source_);
            drop_surface(enlarged_surface_);
            drop_surface(smooth_surface_);
            SDL_GL_DeleteContext(context_);
            context_ = nullptr;
        }
        for (SDL_Texture **t : {&texture_, &enlarged_, &canvas_}) {
            if (*t != nullptr) {
                SDL_DestroyTexture(*t);
                *t = nullptr;
            }
        }
        enlarged_by_ = 0;
        canvas_w_ = canvas_h_ = 0;
        if (renderer_ != nullptr) {
            SDL_DestroyRenderer(renderer_);
            renderer_ = nullptr;
        }
        if (window_ != nullptr) {
            SDL_DestroyWindow(window_);
            window_ = nullptr;
        }
    }

  private:
    struct Surface { // a texture and the framebuffer that reads and writes it
        GLuint texture = 0, framebuffer = 0;
        int w = 0, h = 0;
    };
    struct Gl {
        void(APIENTRY *create_textures)(GLenum, GLsizei, GLuint *);
        void(APIENTRY *texture_storage)(GLuint, GLsizei, GLenum, GLsizei, GLsizei);
        void(APIENTRY *texture_sub_image)(GLuint, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
        void(APIENTRY *delete_textures)(GLsizei, const GLuint *);
        void(APIENTRY *create_framebuffers)(GLsizei, GLuint *);
        void(APIENTRY *framebuffer_texture)(GLuint, GLenum, GLuint, GLint);
        GLenum(APIENTRY *framebuffer_status)(GLuint, GLenum);
        void(APIENTRY *delete_framebuffers)(GLsizei, const GLuint *);
        void(APIENTRY *bind_framebuffer)(GLenum, GLuint);
        void(APIENTRY *blit_framebuffer)(GLuint, GLuint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint,
                                         GLbitfield, GLenum);
        void(APIENTRY *clear_framebuffer)(GLuint, GLenum, GLint, const GLfloat *);
        void(APIENTRY *pixel_store)(GLenum, GLint);
        void(APIENTRY *read_pixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
        GLenum(APIENTRY *get_error)();
    };

    template <typename F> bool load(F &f, const char *name) {
        void *address = SDL_GL_GetProcAddress(name);
        static_assert(sizeof f == sizeof address, "function pointers are as wide as data pointers here");
        std::memcpy(&f, &address, sizeof f);
        if (address == nullptr) {
            gl_failure_ = std::string("no ") + name;
        }
        return address != nullptr;
    }

    bool load_gl() {
        return load(gl_.create_textures, "glCreateTextures") && load(gl_.texture_storage, "glTextureStorage2D") &&
               load(gl_.texture_sub_image, "glTextureSubImage2D") && load(gl_.delete_textures, "glDeleteTextures") &&
               load(gl_.create_framebuffers, "glCreateFramebuffers") &&
               load(gl_.framebuffer_texture, "glNamedFramebufferTexture") &&
               load(gl_.framebuffer_status, "glCheckNamedFramebufferStatus") &&
               load(gl_.delete_framebuffers, "glDeleteFramebuffers") &&
               load(gl_.bind_framebuffer, "glBindFramebuffer") &&
               load(gl_.blit_framebuffer, "glBlitNamedFramebuffer") &&
               load(gl_.clear_framebuffer, "glClearNamedFramebufferfv") && load(gl_.pixel_store, "glPixelStorei") &&
               load(gl_.read_pixels, "glReadPixels") && load(gl_.get_error, "glGetError");
    }

    bool open_gl(const char *title, int w, int h, Uint32 window_flags, bool unavailable) {
        gl_failure_.clear();
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, unavailable ? 9 : 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        window_ = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                                   window_flags | SDL_WINDOW_OPENGL);
        if (window_ != nullptr) {
            context_ = SDL_GL_CreateContext(window_);
        }
        bool ok = context_ != nullptr;
        if (!ok) {
            gl_failure_ = SDL_GetError();
        }
        ok = ok && load_gl() && make_surface(source_, picture_w_, picture_h_);
        if (ok) {
            SDL_GL_SetSwapInterval(1); // wait for the display, as the SDL renderer is asked to
        } else if (gl_failure_.empty()) {
            gl_failure_ = "a framebuffer cannot be made";
        }
        if (!ok) {
            close();
            SDL_GL_ResetAttributes();
        }
        return ok;
    }

    bool make_surface(Surface &s, int w, int h) {
        if (s.texture != 0 && s.w == w && s.h == h) {
            return true;
        }
        drop_surface(s);
        gl_.create_textures(GL_TEXTURE_2D, 1, &s.texture);
        gl_.texture_storage(s.texture, 1, GL_RGBA8, w, h);
        gl_.create_framebuffers(1, &s.framebuffer);
        gl_.framebuffer_texture(s.framebuffer, GL_COLOR_ATTACHMENT0, s.texture, 0);
        if (gl_.framebuffer_status(s.framebuffer, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            drop_surface(s);
            return false;
        }
        s.w = w;
        s.h = h;
        return true;
    }

    void drop_surface(Surface &s) {
        if (s.framebuffer != 0) {
            gl_.delete_framebuffers(1, &s.framebuffer);
        }
        if (s.texture != 0) {
            gl_.delete_textures(1, &s.texture);
        }
        s = Surface();
    }

    void upload(const Surface &s, const void *pixels, int pitch) {
        gl_.pixel_store(GL_UNPACK_ROW_LENGTH, pitch / static_cast<int>(sizeof(std::uint32_t)));
        gl_.texture_sub_image(s.texture, 0, 0, 0, s.w, s.h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
        gl_.pixel_store(GL_UNPACK_ROW_LENGTH, 0);
    }

    // `from` into the picture's rectangle of `target` (0: the window), black around it. The rows of a texture are kept
    // top first, OpenGL counts an output's from the bottom: the rectangle is given upside down.
    void place(const Surface &from, GLuint target, int out_h, const PictureFit &f, GLenum filter) {
        const GLfloat black[4] = {0, 0, 0, 1};
        gl_.clear_framebuffer(target, GL_COLOR, 0, black);
        gl_.blit_framebuffer(from.framebuffer, target, 0, 0, from.w, from.h, f.x, out_h - f.y, f.x + f.w,
                             out_h - f.y - f.h, GL_COLOR_BUFFER_BIT, filter);
    }

    void draw_gl_sharp(const void *pixels, int pitch, GLuint target, int out_w, int out_h) {
        const PictureFit f = fit_picture(out_w, out_h, picture_w_, picture_h_);
        upload(source_, pixels, pitch);
        if (f.whole) {
            place(source_, target, out_h, f, GL_NEAREST);
        } else if (make_surface(enlarged_surface_, picture_w_ * f.by, picture_h_ * f.by)) {
            gl_.blit_framebuffer(source_.framebuffer, enlarged_surface_.framebuffer, 0, 0, source_.w, source_.h, 0, 0,
                                 enlarged_surface_.w, enlarged_surface_.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            place(enlarged_surface_, target, out_h, f, GL_LINEAR);
        } else {
            place(source_, target, out_h, f, GL_NEAREST);
        }
    }

    bool draw_gl_smooth(const std::uint32_t *pixels, int w, int h, GLuint target, int out_w, int out_h) {
        if (!make_surface(smooth_surface_, w, h)) {
            return false;
        }
        upload(smooth_surface_, pixels, w * static_cast<int>(sizeof(std::uint32_t)));
        place(smooth_surface_, target, out_h, fit_picture(out_w, out_h, picture_w_, picture_h_), GL_LINEAR);
        return true;
    }

    void output_size(int &w, int &h) const {
        if (uses_gl()) {
            SDL_GL_GetDrawableSize(window_, &w, &h);
        } else {
            SDL_GetRendererOutputSize(renderer_, &w, &h);
        }
    }

    SDL_Texture *make_texture(int w, int h, int access, bool smooth) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, smooth ? "1" : "0");
        SDL_Texture *t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, access, w, h);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
        return t;
    }

    void draw_sdl_sharp(const void *pixels, int pitch, SDL_Texture *target, int out_w, int out_h) {
        SDL_UpdateTexture(texture_, nullptr, pixels, pitch);
        const PictureFit f = fit_picture(out_w, out_h, picture_w_, picture_h_);
        const SDL_Rect to = {f.x, f.y, f.w, f.h};
        SDL_SetRenderTarget(renderer_, target);
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderClear(renderer_);
        if (f.whole) { // a whole number: no smoothing needed
            SDL_RenderCopy(renderer_, texture_, nullptr, &to);
            return;
        }
        if (enlarged_ == nullptr || enlarged_by_ != f.by) {
            if (enlarged_ != nullptr) {
                SDL_DestroyTexture(enlarged_);
            }
            enlarged_ = make_texture(picture_w_ * f.by, picture_h_ * f.by, SDL_TEXTUREACCESS_TARGET, true);
            enlarged_by_ = f.by;
        }
        if (enlarged_ != nullptr) {
            SDL_SetRenderTarget(renderer_, enlarged_);
            SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
            SDL_SetRenderTarget(renderer_, target);
            SDL_RenderCopy(renderer_, enlarged_, nullptr, &to);
        } else {
            SDL_RenderCopy(renderer_, texture_, nullptr, &to);
        }
    }

    bool draw_sdl_smooth(const std::uint32_t *pixels, int w, int h, SDL_Texture *target, int out_w, int out_h) {
        if (canvas_ == nullptr || canvas_w_ != w || canvas_h_ != h) {
            if (canvas_ != nullptr) {
                SDL_DestroyTexture(canvas_);
            }
            canvas_ = make_texture(w, h, SDL_TEXTUREACCESS_STREAMING, true);
            canvas_w_ = w;
            canvas_h_ = h;
        }
        if (canvas_ == nullptr) {
            return false;
        }
        SDL_UpdateTexture(canvas_, nullptr, pixels, w * static_cast<int>(sizeof(std::uint32_t)));
        const PictureFit f = fit_picture(out_w, out_h, picture_w_, picture_h_);
        const SDL_Rect to = {f.x, f.y, f.w, f.h};
        SDL_SetRenderTarget(renderer_, target);
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderClear(renderer_);
        SDL_RenderCopy(renderer_, canvas_, nullptr, &to);
        return true;
    }

    const int picture_w_, picture_h_;
    SDL_Window *window_ = nullptr;
    // the SDL renderer path
    SDL_Renderer *renderer_ = nullptr;
    SDL_Texture *texture_ = nullptr;  // the machine's picture
    SDL_Texture *enlarged_ = nullptr; // it enlarged by a whole number, drawn smoothly to the size of the window
    SDL_Texture *canvas_ = nullptr;   // the smoothed picture of the unlocked frame rate
    int enlarged_by_ = 0, canvas_w_ = 0, canvas_h_ = 0;
    // the OpenGL path
    SDL_GLContext context_ = nullptr;
    Gl gl_ = {};
    Surface source_, enlarged_surface_, smooth_surface_;
    std::string gl_failure_;
};

} // namespace pm::app
