#pragma once
// The OpenGL 4.5 functions the program uses, asked from SDL at run time (nothing of OpenGL is linked): the picture path
// (`presenter.hpp`) and the shader chain (`gl_chain.hpp`) share this table.
#include <SDL.h>
#include <SDL_opengl.h>

#include <cstring>
#include <string>

namespace pm::app {

// X(type, name): the function `gl<name>` of type `type`, kept as the member `<name>`.
#define PM_GL_FUNCTIONS(X)                                                                                             \
    X(PFNGLCREATESHADERPROC, CreateShader)                                                                             \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                                                                             \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                                                                           \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                                                                               \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)                                                                     \
    X(PFNGLDELETESHADERPROC, DeleteShader)                                                                             \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                                                                           \
    X(PFNGLATTACHSHADERPROC, AttachShader)                                                                             \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                                                                               \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                                                                             \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)                                                                   \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram)                                                                           \
    X(PFNGLUSEPROGRAMPROC, UseProgram)                                                                                 \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, GetUniformBlockIndex)                                                             \
    X(PFNGLGETACTIVEUNIFORMBLOCKIVPROC, GetActiveUniformBlockiv)                                                       \
    X(PFNGLGETACTIVEUNIFORMBLOCKNAMEPROC, GetActiveUniformBlockName)                                                   \
    X(PFNGLGETACTIVEUNIFORMSIVPROC, GetActiveUniformsiv)                                                               \
    X(PFNGLGETACTIVEUNIFORMNAMEPROC, GetActiveUniformName)                                                             \
    X(PFNGLCREATEBUFFERSPROC, CreateBuffers)                                                                           \
    X(PFNGLNAMEDBUFFERDATAPROC, NamedBufferData)                                                                       \
    X(PFNGLNAMEDBUFFERSUBDATAPROC, NamedBufferSubData)                                                                 \
    X(PFNGLDELETEBUFFERSPROC, DeleteBuffers)                                                                           \
    X(PFNGLBINDBUFFERBASEPROC, BindBufferBase)                                                                         \
    X(PFNGLCREATEVERTEXARRAYSPROC, CreateVertexArrays)                                                                 \
    X(PFNGLVERTEXARRAYVERTEXBUFFERPROC, VertexArrayVertexBuffer)                                                       \
    X(PFNGLVERTEXARRAYATTRIBFORMATPROC, VertexArrayAttribFormat)                                                       \
    X(PFNGLVERTEXARRAYATTRIBBINDINGPROC, VertexArrayAttribBinding)                                                     \
    X(PFNGLENABLEVERTEXARRAYATTRIBPROC, EnableVertexArrayAttrib)                                                       \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray)                                                                       \
    X(PFNGLDELETEVERTEXARRAYSPROC, DeleteVertexArrays)                                                                 \
    X(PFNGLCREATETEXTURESPROC, CreateTextures)                                                                         \
    X(PFNGLTEXTURESTORAGE2DPROC, TextureStorage2D)                                                                     \
    X(PFNGLTEXTURESUBIMAGE2DPROC, TextureSubImage2D)                                                                   \
    X(PFNGLCREATEFRAMEBUFFERSPROC, CreateFramebuffers)                                                                 \
    X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC, NamedFramebufferTexture)                                                       \
    X(PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC, CheckNamedFramebufferStatus)                                               \
    X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers)                                                                 \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer)                                                                       \
    X(PFNGLBLITNAMEDFRAMEBUFFERPROC, BlitNamedFramebuffer)                                                             \
    X(PFNGLCLEARNAMEDFRAMEBUFFERFVPROC, ClearNamedFramebufferfv)                                                       \
    X(PFNGLBINDTEXTUREUNITPROC, BindTextureUnit)                                                                       \
    X(PFNGLCREATESAMPLERSPROC, CreateSamplers)                                                                         \
    X(PFNGLSAMPLERPARAMETERIPROC, SamplerParameteri)                                                                   \
    X(PFNGLSAMPLERPARAMETERFVPROC, SamplerParameterfv)                                                                 \
    X(PFNGLDELETESAMPLERSPROC, DeleteSamplers)                                                                         \
    X(PFNGLBINDSAMPLERPROC, BindSampler)                                                                               \
    X(PFNGLGENERATETEXTUREMIPMAPPROC, GenerateTextureMipmap)

// (the functions of OpenGL 1.1 have no `PFN` type of SDL's header: the type of the declaration is taken)
#define PM_GL_FUNCTIONS_1_1(X)                                                                                         \
    X(decltype(&glDeleteTextures), DeleteTextures)                                                                     \
    X(decltype(&glPixelStorei), PixelStorei)                                                                           \
    X(decltype(&glReadPixels), ReadPixels)                                                                             \
    X(decltype(&glGetError), GetError)                                                                                 \
    X(decltype(&glViewport), Viewport)                                                                                 \
    X(decltype(&glDrawArrays), DrawArrays)                                                                             \
    X(decltype(&glClearColor), ClearColor)                                                                             \
    X(decltype(&glClear), Clear)

struct GlApi {
#define PM_GL_MEMBER(type, name) type name = nullptr;
    PM_GL_FUNCTIONS(PM_GL_MEMBER)
    PM_GL_FUNCTIONS_1_1(PM_GL_MEMBER)
#undef PM_GL_MEMBER

    // Asks SDL (a context must be current) for every function. False with the first one it has not got in `missing`.
    bool load(std::string &missing) {
        bool ok = true;
        const auto get = [&](auto &function, const char *name) {
            void *address = SDL_GL_GetProcAddress(name);
            static_assert(sizeof function == sizeof address, "function pointers are as wide as data pointers here");
            std::memcpy(&function, &address, sizeof function);
            if (address == nullptr && ok) {
                ok = false;
                missing = name;
            }
        };
#define PM_GL_LOAD(type, name) get(name, "gl" #name);
        PM_GL_FUNCTIONS(PM_GL_LOAD)
        PM_GL_FUNCTIONS_1_1(PM_GL_LOAD)
#undef PM_GL_LOAD
        return ok;
    }
};

} // namespace pm::app
