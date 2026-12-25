// Desktop builds may request S3TC or BC7 even on a GLES device that does
// not expose them. Keep the original mips, color space and subimage offsets.
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <stdbool.h>
#include <stdio.h>
#include "so_loader.h"
#include "performance.h"

extern bool upload_color_blocks(GLenum, size_t, size_t, const void *, size_t, const void *,
                                void (*)(const void *, const unsigned char *));

static GLenum storage_format(GLenum f)
{
    GLenum rgba;
    if (f >= GL_COMPRESSED_RGB_S3TC_DXT1_EXT && f <= GL_COMPRESSED_RGBA_S3TC_DXT5_EXT)
        rgba = GL_RGBA8;
    else if (f >= GL_COMPRESSED_SRGB_S3TC_DXT1_EXT && f <= GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT)
        rgba = GL_SRGB8_ALPHA8;
    else if (f == GL_COMPRESSED_RGBA_BPTC_UNORM_EXT) rgba = GL_RGBA8;
    else if (f == GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM_EXT) rgba = GL_SRGB8_ALPHA8;
    else return f;

    // Query actual compressed formats rather than inferring sRGB from linear DXT.
    static _Thread_local unsigned checked, supported;
    unsigned bit = 1u << (f == GL_COMPRESSED_RGBA_BPTC_UNORM_EXT ? 8 :
                          f == GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM_EXT ? 9 :
                          (f & 3) + (rgba == GL_SRGB8_ALPHA8 ? 4 : 0));
    if (!(checked & bit)) {
        GLint n = 0;
        glGetIntegerv(GL_NUM_COMPRESSED_TEXTURE_FORMATS, &n);
        if (n > 0) {
            GLint formats[n];
            glGetIntegerv(GL_COMPRESSED_TEXTURE_FORMATS, formats);
            for (int i = 0; i < n; ++i)
                if (formats[i] == f) supported |= bit;
        }
        checked |= bit;
        if (!(supported & bit)) fprintf(stderr, "GLES expand texture 0x%x to 0x%x\n", f, rgba);
    }
    return supported & bit ? f : rgba;
}

static void storage(GLenum target, GLsizei levels, GLenum f, GLsizei w, GLsizei h)
{
    glTexStorage2D(target, levels, storage_format(f), w, h);
}

struct image {
    GLenum target, internal;
    GLint level, x, y;
    GLsizei w, h;
    bool sub;
};

static void pixels(const void *ctx, const unsigned char *rgba)
{
    const struct image *im = ctx;
    if (im->sub)
        glTexSubImage2D(im->target, im->level, im->x, im->y, im->w, im->h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    else
        glTexImage2D(im->target, im->level, im->internal, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}

static void expand(const struct image *im, GLenum f, GLsizei bytes, const void *src)
{
    // With a pixel unpack buffer, src is a byte offset, not a CPU pointer.
    GLint pbo = 0;
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    if (pbo) {
        src = glMapBufferRange(GL_PIXEL_UNPACK_BUFFER, (GLintptr)src, bytes, GL_MAP_READ_BIT);
        if (!src) return;
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    }
    if (src && bytes > 0 && im->w > 0 && im->h > 0) {
        if (!upload_color_blocks(f, im->w, im->h, src, bytes, im, pixels))
            fprintf(stderr, "Invalid compressed mip 0x%x %dx%d (%d bytes)\n", f, im->w, im->h, bytes);
    } else if (!im->sub) {
        pixels(im, NULL);
    }
    if (pbo) {
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
        glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
    }
}

static void image(GLenum t, GLint level, GLenum f, GLsizei w, GLsizei h, GLint border,
                  GLsizei bytes, const void *src)
{
    int64_t start = perf_start();
    GLenum fmt = storage_format(f);
    if (fmt == f) glCompressedTexImage2D(t, level, f, w, h, border, bytes, src);
    else expand(&(struct image){ t, fmt, level, 0, 0, w, h, false }, f, bytes, src);
    perf_finish(start, PERF_TEXTURE);
}

static void subimage(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h,
                     GLenum f, GLsizei bytes, const void *src)
{
    int64_t start = perf_start();
    GLenum fmt = storage_format(f);
    if (fmt == f) glCompressedTexSubImage2D(t, level, x, y, w, h, f, bytes, src);
    else expand(&(struct image){ t, fmt, level, x, y, w, h, true }, f, bytes, src);
    perf_finish(start, PERF_TEXTURE);
}

static void compile_shader(GLuint id)
{
    int64_t start = perf_start();
    glCompileShader(id);
    perf_finish(start, PERF_SHADER);
}

static void link_program(GLuint id)
{
    int64_t start = perf_start();
    glLinkProgram(id);
    perf_finish(start, PERF_SHADER);
}

static void upload(GLenum t, GLint level, GLint f, GLsizei w, GLsizei h, GLint border,
                   GLenum format, GLenum type, const void *src)
{
    int64_t start = perf_start();
    glTexImage2D(t, level, f, w, h, border, format, type, src);
    perf_finish(start, PERF_TEXTURE);
}

static void upload_part(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h,
                        GLenum format, GLenum type, const void *src)
{
    int64_t start = perf_start();
    glTexSubImage2D(t, level, x, y, w, h, format, type, src);
    perf_finish(start, PERF_TEXTURE);
}

const so_shim texture_shims[] = {
    {"glCompileShader", (void *)compile_shader},
    {"glLinkProgram", (void *)link_program},
    {"glTexImage2D", (void *)upload},
    {"glTexSubImage2D", (void *)upload_part},
    {"glTexStorage2D", (void *)storage},
    {"glCompressedTexImage2D", (void *)image},
    {"glCompressedTexSubImage2D", (void *)subimage},
    {NULL, NULL}
};
