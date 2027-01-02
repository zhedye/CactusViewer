// Window-system independent OpenGL backend for the existing immediate UI.
#include "opengl.h"
#include <string>
#include "easyexif/exif.h"
#include "../viewer/viewer.c"
#include "../viewer/ui_host.h"
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#include <algorithm>
#include <cassert>
#include <climits>
#include <cstdarg>
#include <cstring>
#include <vector>
#include <cstddef>
#define UI_STB_FONT
#include "emaths.h"
#include "ui_core.h"

static v2 viewport_size, pointer_pos;
static v2 UI_get_client_size() { return viewport_size; }
static v2 UI_get_mouse() { return pointer_pos; }
static void UI_release_char_keys() {}
static bool request_frame;
static void UI_request_frame() { request_frame = true; }
#include "ui_core.cpp"
#include "ui_canvas.cpp"

struct GL_UI
{
    GLuint program, vao, buffer, textures[UI_MAX_TEXTURES + 1];
    int width, height;
    UI_Context *ctx;
    UI_Font *font;
};
static GL_UI gpu;
#include <gl_controls.cpp>

static const char *vs = R"glsl(#version 330 core
layout(location=0) in vec4 dst;
layout(location=1) in vec4 src;
layout(location=2) in vec4 bounds;
layout(location=3) in vec4 colors[4];
layout(location=7) in vec4 radii;
layout(location=8) in vec2 edge;
layout(location=9) in int texture_id;
layout(location=10) in float angle;
uniform vec2 viewport;
out vec2 pos, uv;
out vec4 tint, clipBox, rect;
out vec3 shape;
flat out int tex;
void main() {
    int i = gl_VertexID;
    vec2 corner = vec2(i / 2, 1 - i % 2);
    pos = mix(dst.xy, dst.zw, corner);
    gl_Position = vec4(pos / viewport * vec2(2,-2) + vec2(-1,1), 0, 1);
    float c = cos(angle), s = sin(angle);
    uv = mix(src.xy, src.zw, mat2(c,s,-s,c)*(corner-.5)+.5);
    tint = colors[i]; clipBox = bounds; rect = dst;
    shape = vec3(radii[i], edge); tex = texture_id;
})glsl";

static const char *fs = R"glsl(#version 330 core
in vec2 pos, uv;
in vec4 tint, clipBox, rect;
in vec3 shape;
flat in int tex;
uniform sampler2D images[6];
out vec4 result;
#define SAMPLE(i) texture(images[i], uv / vec2(textureSize(images[i],0)))
void main() {
    if (clipBox.x >= 0 && (any(lessThan(pos,clipBox.xy)) || any(greaterThanEqual(pos,clipBox.zw)))) discard;
    if (tex == 5) { result = vec4(SAMPLE(5).rgb,1); return; }
    vec4 color = tint;
    if (tex == 0) color *= SAMPLE(0);
    if (tex == 1) color *= SAMPLE(1);
    if (tex == 2) color *= SAMPLE(2);
    if (tex == 3) color *= SAMPLE(3);
    if (tex == 4) color *= SAMPLE(4);
    if (shape.x > 0 || shape.z > 0) {
        vec2 q = abs(pos - .5*(rect.xy + rect.zw)) - .5*(rect.zw - rect.xy) + shape.x;
        float d = length(max(q,0)) + min(max(q.x,q.y),0) - shape.x;
        float aa = max(.001,shape.y);
        color.a *= 1.0-smoothstep(-aa,aa,d);
        if (shape.z > 0) color.a *= smoothstep(-aa,aa,d+shape.z);
    }
    result = color;
})glsl";

static bool attach(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) glAttachShader(gpu.program, shader);
    else {
        char log[2048] = {};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        fprintf(stderr, "UI shader: %s\n", log);
    }
    glDeleteShader(shader);
    return ok != 0;
}

static void bind_image(int i)
{
    glActiveTexture(GL_TEXTURE0 + i);
    glBindTexture(GL_TEXTURE_2D, gpu.textures[i]);
}

static void create_image(UI_Context *, int i, u8 *data, int w, int h)
{
    bind_image(i);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
}

static bool update_image(UI_Context *, int i, int x, int y, int w, int h, const void *data)
{
    bind_image(i);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data);
    return glGetError() == GL_NO_ERROR;
}

static void submit_ui(UI_Context *ctx)
{
    for (auto &v : ctx->vertices) {
        if ((v.flags & UI_Vertex_Flags_thumb) && v.misc >= 0) {
            v.texture_id = UI_THUMB_ATLAS;
            v.src_p0 = v2((v.misc%8)*THUMBS_DIM,(v.misc/8)*THUMBS_DIM);
            v.src_p1 = v.src_p0 + v2(THUMBS_DIM);
            for (auto &c : v.colors) c = v4(1);
        }
    }
    glViewport(0, 0, gpu.width, gpu.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(gpu.program);
    glUniform2f(glGetUniformLocation(gpu.program, "viewport"), gpu.width, gpu.height);
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.buffer);
    glBufferData(GL_ARRAY_BUFFER, ctx->vertices.count * sizeof(UI_Vertex), ctx->vertices.data, GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, ctx->vertices.count);
}

static void release_ui(UI_Context *)
{
    glUseProgram(0);
    glDeleteProgram(gpu.program);
    glDeleteTextures(UI_MAX_TEXTURES + 1, gpu.textures);
    glDeleteBuffers(1, &gpu.buffer);
    glDeleteVertexArrays(1, &gpu.vao);
}

void cv_gl_shutdown()
{
    if (G) { G->check_mouse_hashes.clear(); delete G; G = nullptr; }
    if (gpu.ctx) UI_shutdown(gpu.ctx);
    gpu = {};
}

bool cv_gl_init(const char *const *fonts)
{
    static_assert(UI_MAX_TEXTURES == 5, "Update shader sampler slots");
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    if (major < 3 || (major == 3 && minor < 3)) return false;
    gpu.ctx = UI_init_context();
    gpu.ctx->renderer = {create_image, update_image, submit_ui, release_ui};
    gpu.program = glCreateProgram();
    if (!attach(GL_VERTEX_SHADER, vs) || !attach(GL_FRAGMENT_SHADER, fs)) {
        cv_gl_shutdown();
        return false;
    }
    glLinkProgram(gpu.program);
    GLint linked = 0;
    glGetProgramiv(gpu.program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048] = {};
        glGetProgramInfoLog(gpu.program, sizeof log, nullptr, log);
        fprintf(stderr, "UI program: %s\n", log);
        cv_gl_shutdown();
        return false;
    }
    glUseProgram(gpu.program);
    GLint units[] = {0,1,2,3,4,5};
    glUniform1iv(glGetUniformLocation(gpu.program, "images[0]"), 6, units);
    glGenTextures(6, gpu.textures);
    for (int i = 0; i < 6; ++i) {
        bind_image(i);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glGenVertexArrays(1, &gpu.vao);
    glGenBuffers(1, &gpu.buffer);
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.buffer);
    const size_t offsets[] = {
        offsetof(UI_Vertex,dst_p0), offsetof(UI_Vertex,src_p0), offsetof(UI_Vertex,clp_p0),
        offsetof(UI_Vertex,colors[0]), offsetof(UI_Vertex,colors[1]), offsetof(UI_Vertex,colors[2]),
        offsetof(UI_Vertex,colors[3]), offsetof(UI_Vertex,roundness), offsetof(UI_Vertex,softness),
        offsetof(UI_Vertex,texture_id), offsetof(UI_Vertex,rotation)
    };
    for (GLuint i = 0; i < ARRAY_SIZE(offsets); ++i) {
        glEnableVertexAttribArray(i);
        if (i == 9) glVertexAttribIPointer(i, 1, GL_INT, sizeof(UI_Vertex), (void *)offsets[i]);
        else glVertexAttribPointer(i, i == 8 ? 2 : i == 10 ? 1 : 4, GL_FLOAT, GL_FALSE,
                                   sizeof(UI_Vertex), (void *)offsets[i]);
        glVertexAttribDivisor(i, 1);
    }
    create_image(gpu.ctx, UI_THUMB_ATLAS, nullptr, 8*THUMBS_DIM, 8*THUMBS_DIM);
    int sizes[] = {7,8,9,10,11,12,13,14,15,16,17,20};
    for (; *fonts && !gpu.font; ++fonts)
        gpu.font = UI_load_font_file(gpu.ctx, *fonts, 32, 255, sizes, ARRAY_SIZE(sizes));
    if (!gpu.font || glGetError() != GL_NO_ERROR) {
        if (!gpu.font) fprintf(stderr, "CactusViewer: no usable UI font\n");
        cv_gl_shutdown();
        return false;
    }
    return true;
}

void cv_gl_tile(int slot, const void *pixels)
{
    bind_image(UI_THUMB_ATLAS);
    glTexSubImage2D(GL_TEXTURE_2D, 0, slot%8*THUMBS_DIM, slot/8*THUMBS_DIM,
                    THUMBS_DIM, THUMBS_DIM, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
}

CvCanvas cv_gl_begin(int w, int h, int mx, int my, const void *xrgb, int pitch)
{
    viewport_size = v2(w,h);
    pointer_pos = v2(mx,my);
    request_frame = false;
    UI_begin_frame(gpu.ctx, 16);
    bind_image(UI_MAX_TEXTURES);
    if (w != gpu.width || h != gpu.height) {
        gpu.width = w; gpu.height = h;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    }
    if (xrgb) {
        glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch / 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, xrgb);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }
    UI_Vertex image = {};
    image.dst_p1 = image.src_p1 = viewport_size;
    image.texture_id = UI_MAX_TEXTURES;
    image.clp_p0 = image.clp_p1 = v2(-1);
    image.depth = 1;
    UI_push_vertex(gpu.ctx, image);
    return UI_canvas(gpu.ctx, gpu.font);
}

void cv_gl_end()
{
    UI_end_frame(gpu.ctx);
    gl_histogram();
    UI_render(gpu.ctx);
}
