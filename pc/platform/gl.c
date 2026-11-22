// The GPU interface (src/gpu.h) on desktop OpenGL 3.3. Used by Windows and the Linux test
// harness; the browser has its own WebGL2 version in web/shell.html.
#include "gl.h"

#include "../src/gpu.h"

typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLboolean;
typedef ptrdiff_t GLsizeiptr, GLintptr;

#ifdef _WIN32
#define GLAPI __stdcall
#else
#define GLAPI
#endif

#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_TRIANGLES 0x0004
#define GL_LESS 0x0201
#define GL_LEQUAL 0x0203
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_ONE 1
#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_CULL_FACE 0x0B44
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE0 0x84C0
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_MULTISAMPLE 0x809D
#define GL_DEPTH_COMPONENT 0x1902
#define GL_UNSIGNED_INT 0x1405
#define GL_TEXTURE_COMPARE_MODE 0x884C
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_NONE 0
#define GL_TEXTURE1 0x84C1
#define SHADOW_SIZE 2048

#define FUNCS(X)                                                                                             \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))                                                      \
    X(void, Clear, (GLbitfield))                                                                             \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                \
    X(void, Enable, (GLenum))                                                                                \
    X(void, Disable, (GLenum))                                                                               \
    X(void, BlendFunc, (GLenum, GLenum))                                                                     \
    X(void, DepthMask, (GLboolean))                                                                          \
    X(void, DepthFunc, (GLenum))                                                                             \
    X(void, DrawArrays, (GLenum, GLint, GLsizei))                                                            \
    X(void, GenTextures, (GLsizei, GLuint*))                                                                 \
    X(void, BindTexture, (GLenum, GLuint))                                                                   \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))        \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*))     \
    X(void, TexParameteri, (GLenum, GLenum, GLint))                                                          \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))                             \
    X(void, ActiveTexture, (GLenum))                                                                         \
    X(GLuint, CreateShader, (GLenum))                                                                        \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                             \
    X(void, CompileShader, (GLuint))                                                                         \
    X(void, GetShaderiv, (GLuint, GLenum, GLint*))                                                           \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                          \
    X(GLuint, CreateProgram, (void))                                                                         \
    X(void, AttachShader, (GLuint, GLuint))                                                                  \
    X(void, LinkProgram, (GLuint))                                                                           \
    X(void, GetProgramiv, (GLuint, GLenum, GLint*))                                                          \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                         \
    X(void, UseProgram, (GLuint))                                                                            \
    X(GLint, GetUniformLocation, (GLuint, const GLchar*))                                                    \
    X(void, Uniform4fv, (GLint, GLsizei, const GLfloat*))                                                    \
    X(void, Uniform1i, (GLint, GLint))                                                                       \
    X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))                                   \
    X(void, GenVertexArrays, (GLsizei, GLuint*))                                                             \
    X(void, BindVertexArray, (GLuint))                                                                       \
    X(void, DeleteVertexArrays, (GLsizei, const GLuint*))                                                    \
    X(void, GenBuffers, (GLsizei, GLuint*))                                                                  \
    X(void, BindBuffer, (GLenum, GLuint))                                                                    \
    X(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))                                           \
    X(void, DeleteBuffers, (GLsizei, const GLuint*))                                                         \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))                   \
    X(void, EnableVertexAttribArray, (GLuint))                                                               \
    X(void, GenFramebuffers, (GLsizei, GLuint*))                                                             \
    X(void, BindFramebuffer, (GLenum, GLuint))                                                               \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                       \
    X(void, GenRenderbuffers, (GLsizei, GLuint*))                                                            \
    X(void, BindRenderbuffer, (GLenum, GLuint))                                                              \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                         \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                   \
    X(void, PolygonOffset, (GLfloat, GLfloat))                                                               \
    X(void, DrawBuffer, (GLenum))                                                                            \
    X(void, ReadBuffer, (GLenum))

#define DECLARE(ret, name, args) static ret(GLAPI* gl##name) args;
FUNCS(DECLARE)

static const char* gl_header = "#version 330 core\n";
static void (*gl_log)(const char* msg);

bool gl_load(GLLoader load, void (*log)(const char*)) {
    gl_log = log;
    bool ok = true;
#define LOAD(ret, name, args)                                               \
    gl##name = (ret(GLAPI*) args)load("gl" #name);                          \
    if(!gl##name) {                                                         \
        ok = false;                                                         \
        if(log) log("missing OpenGL function: gl" #name);                   \
    }
    FUNCS(LOAD)
    return ok;
}

// --- State -------------------------------------------------------------------------------------------------

#define MAX_MESHES 1024
typedef struct {
    GLuint vao, vbo;
    int count;
    bool used;
} Mesh;

static Mesh meshes[MAX_MESHES];
static GLuint prog_world, prog_sky, prog_ui, prog_shadow, empty_vao, ui_tex, shadow_tex, shadow_fbo;
static GLint u_vp, u_model, u_tint, u_frame, u_sky_frame, u_sky_inv, u_ui_tex, u_light, u_shadow, u_sh_vp, u_sh_model;
static bool in_shadow;
static int view_w = 1280, view_h = 720, ui_w, ui_h;
static GLuint offscreen_fbo;
bool gl_failed;

void gl_resize(int w, int h) {
    view_w = w > 0 ? w : 1;
    view_h = h > 0 ? h : 1;
}

int gpu_width(void) {
    return view_w;
}

int gpu_height(void) {
    return view_h;
}

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    const char* parts[2] = {gl_header, src};
    glShaderSource(s, 2, parts, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        if(gl_log) gl_log(log);
        gl_failed = true;
    }
    return s;
}

static GLuint program(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, compile(GL_VERTEX_SHADER, vs));
    glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if(!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        if(gl_log) gl_log(log);
        gl_failed = true;
    }
    return p;
}

void gpu_init(const char* wvs, const char* wfs, const char* svs, const char* sfs, const char* uvs, const char* ufs, const char* hvs,
              const char* hfs) {
    prog_shadow = program(hvs, hfs);
    u_sh_vp = glGetUniformLocation(prog_shadow, "uVP");
    u_sh_model = glGetUniformLocation(prog_shadow, "uModel");
    prog_world = program(wvs, wfs);
    u_light = glGetUniformLocation(prog_world, "uLightVP");
    u_shadow = glGetUniformLocation(prog_world, "uShadow");
    prog_sky = program(svs, sfs);
    prog_ui = program(uvs, ufs);
    u_vp = glGetUniformLocation(prog_world, "uVP");
    u_model = glGetUniformLocation(prog_world, "uModel");
    u_tint = glGetUniformLocation(prog_world, "uTint");
    u_frame = glGetUniformLocation(prog_world, "uF");
    u_sky_frame = glGetUniformLocation(prog_sky, "uF");
    u_sky_inv = glGetUniformLocation(prog_sky, "uInvVP");
    u_ui_tex = glGetUniformLocation(prog_ui, "uTex");
    glGenVertexArrays(1, &empty_vao);
    glGenTextures(1, &ui_tex);
    // The shadow map: a depth texture the world shader compares against.
    glGenTextures(1, &shadow_tex);
    glBindTexture(GL_TEXTURE_2D, shadow_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadow_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadow_tex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void gpu_shadow_begin(const float* light_vp) {
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glDepthMask(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
    glUseProgram(prog_shadow);
    glUniformMatrix4fv(u_sh_vp, 1, 0, light_vp);
    in_shadow = true;
}

void gpu_shadow_end(void) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    in_shadow = false;
}

int gpu_mesh(int id, const float* verts, int count) {
    if(id < 0) {
        for(int i = 0; i < MAX_MESHES; i++) {
            if(!meshes[i].used) {
                id = i;
                break;
            }
        }
        if(id < 0) return -1;
        Mesh* m = &meshes[id];
        m->used = true;
        glGenVertexArrays(1, &m->vao);
        glGenBuffers(1, &m->vbo);
        glBindVertexArray(m->vao);
        glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
        GLsizei stride = VERT_FLOATS * 4;
        glVertexAttribPointer(0, 3, GL_FLOAT, 0, stride, (const void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, 0, stride, (const void*)12);
        glVertexAttribPointer(2, 4, GL_FLOAT, 0, stride, (const void*)24);
        glVertexAttribPointer(3, 1, GL_FLOAT, 0, stride, (const void*)40);
        for(int a = 0; a < 4; a++) glEnableVertexAttribArray(a);
    }
    Mesh* m = &meshes[id];
    glBindVertexArray(m->vao);
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)count * VERT_FLOATS * 4, verts, GL_DYNAMIC_DRAW);
    m->count = count;
    return id;
}

void gpu_mesh_free(int id) {
    if(id < 0 || id >= MAX_MESHES || !meshes[id].used) return;
    glDeleteBuffers(1, &meshes[id].vbo);
    glDeleteVertexArrays(1, &meshes[id].vao);
    meshes[id].used = false;
}

void gpu_begin(const float* frame, const float* vp, const float* inv_vp, const float* light_vp) {
    glBindFramebuffer(GL_FRAMEBUFFER, offscreen_fbo);
    glViewport(0, 0, view_w, view_h);
    glClearColor(0, 0, 0, 1);
    glDepthMask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    // Sky first, behind everything.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(prog_sky);
    glUniform4fv(u_sky_frame, FRAME_VEC4S, frame);
    glUniformMatrix4fv(u_sky_inv, 1, 0, inv_vp);
    glBindVertexArray(empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // Then the world.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glUseProgram(prog_world);
    glUniform4fv(u_frame, FRAME_VEC4S, frame);
    glUniformMatrix4fv(u_vp, 1, 0, vp);
    glUniformMatrix4fv(u_light, 1, 0, light_vp);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadow_tex);
    glUniform1i(u_shadow, 1);
    glActiveTexture(GL_TEXTURE0);
}

void gpu_draw(int id, const float* model, const float* tint, int mode) {
    if(id < 0 || id >= MAX_MESHES || !meshes[id].used || !meshes[id].count) return;
    if(in_shadow) {
        if(mode != DRAW_OPAQUE) return;
        glUniformMatrix4fv(u_sh_model, 1, 0, model);
        glBindVertexArray(meshes[id].vao);
        glDrawArrays(GL_TRIANGLES, 0, meshes[id].count);
        return;
    }
    if(mode == DRAW_OPAQUE) {
        glDisable(GL_BLEND);
        glDepthMask(1);
    } else {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, mode == DRAW_ADD ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(0);
    }
    glUniformMatrix4fv(u_model, 1, 0, model);
    glUniform4fv(u_tint, 1, tint);
    glBindVertexArray(meshes[id].vao);
    glDrawArrays(GL_TRIANGLES, 0, meshes[id].count);
}

void gpu_end(const uint32_t* ui, int w, int h) {
    glDepthMask(1);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ui_tex);
    if(w != ui_w || h != ui_h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, ui);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        ui_w = w;
        ui_h = h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, ui);
    }
    glUseProgram(prog_ui);
    glUniform1i(u_ui_tex, 0);
    glBindVertexArray(empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// --- For the test harness: render into a texture-less framebuffer and read it back -------------

void gl_offscreen(int w, int h) {
    GLuint rb[2];
    glGenFramebuffers(1, &offscreen_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, offscreen_fbo);
    glGenRenderbuffers(2, rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[0]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    gl_resize(w, h);
}

void gl_read(void* rgba) {
    glReadPixels(0, 0, view_w, view_h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
}
