/* vr.c - native VR output (OpenXR), see vr.h.
 * A stroke's end (x, y, w) lies in the direction the game drew it, at VR_METRES / w: straight lines of
 * the game's world stay straight, because w runs linearly along them on the tube. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "framework.h"
#include "vr.h"
#include "vr_sound.h"
#include "vr_hands.h"
#include "vector_draw.h"
#include "mat4.h"
#include "log.h"
#define XR_NO_PROTOTYPES
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL
#include "openxr/openxr.h"
#include "openxr/openxr_platform.h"

#define XR_FUNCS(F) F(xrDestroyInstance) F(xrGetSystem) F(xrCreateSession) F(xrDestroySession) F(xrBeginSession) \
    F(xrEndSession) F(xrPollEvent) F(xrCreateReferenceSpace) F(xrEnumerateViewConfigurationViews) \
    F(xrEnumerateSwapchainFormats) F(xrCreateSwapchain) F(xrEnumerateSwapchainImages) F(xrAcquireSwapchainImage) \
    F(xrWaitSwapchainImage) F(xrReleaseSwapchainImage) F(xrWaitFrame) F(xrBeginFrame) F(xrEndFrame) F(xrLocateViews) \
    F(xrStringToPath) F(xrCreateActionSet) F(xrCreateAction) F(xrSuggestInteractionProfileBindings) \
    F(xrAttachSessionActionSets) F(xrSyncActions) F(xrGetActionStateBoolean) F(xrGetActionStateVector2f) \
    F(xrCreateActionSpace) F(xrLocateSpace) F(xrGetOpenGLGraphicsRequirementsKHR)
#define DECL(f) static PFN_##f f;
XR_FUNCS(DECL)
static PFN_xrGetInstanceProcAddr get_proc;

static XrInstance inst;
static XrSession  sess;
static XrSpace    space;
static XrActionSet acts;
enum { FIRE_R, FIRE_L, THUMB, CABLE, COIN, TAKE_L, TAKE_R, LEAVE, N_BTN, HAND_L = N_BTN, HAND_R, N_ACT };
static XrAction   a_stick, a_btn[N_BTN], a_hand[2];      /* a_hand: left, right */
static XrSpace    hand_space[2];
static XrTime     frame_time;
static XrSessionState state;
static int running, eye_w, eye_h, have_origin, input_on;
static struct { XrSwapchain sc; XrSwapchainImageOpenGLKHR img[8]; } eyes[2];
static GLuint fbo[2], tex;                    /* 0: one eye is drawn here; 1: the headset's image */
static XrVector3f origin;                     /* where the head was at the start, and which way it faced */
static float origin_yaw;

#define MAX_STROKES 16384
static vr_stroke strokes[MAX_STROKES];
static int n_strokes;

static float setting(const char *name, float def, float lo, float hi)
{
    const char *v = getenv(name);
    float f = v ? (float)atof(v) : def;
    return f >= lo && f <= hi ? f : def;
}

int  vr_wanted(void) { return getenv("RELIEF_VR") != NULL; }
void vr_begin(void) { n_strokes = 0; }
void vr_add(const vr_stroke *s) { if (n_strokes < MAX_STROKES) strokes[n_strokes++] = *s; }

/* ---- one eye ------------------------------------------------------------ */

static XrVector3f turn(XrQuaternionf q, XrVector3f v)           /* q v q* */
{
    XrVector3f t = { 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x) }, r;
    r.x = v.x + q.w * t.x + q.y * t.z - q.z * t.y;
    r.y = v.y + q.w * t.y + q.z * t.x - q.x * t.z;
    r.z = v.z + q.w * t.z + q.x * t.y - q.y * t.x;
    return r;
}

static XrVector3f place(float x, float y, float w, float metres, float wide)
{
    XrVector3f p;
    const float d = metres / (w < 0.02f ? 0.02f : w), c = cosf(origin_yaw), s = sinf(origin_yaw);
    const float X = (x - 125) / 125 * wide * d, Z = -d;
    p.x = origin.x + X * c + Z * s;
    p.y = origin.y - (y - 140) / 140 * 0.75f * wide * d;        /* the tube is 4:3 */
    p.z = origin.z - X * s + Z * c;
    return p;
}

/* ---- the cockpit cabinet (RELIEF_CABINE): a 3D cabinet around the player, the flat picture on its screen -- */
#define SCR_W 1440
#define SCR_H 1080
#define MAX_BATCH 64

static struct { GLuint tex; int first, count, clear; } batch[MAX_BATCH];
static int n_batch, cab_on;
static uint32_t clear_tex;               /* index of the see-through texture (the canopy's windows), 0 = none */
static GLuint cab_prog, cab_vao, cab_vbo, scr_fbo, scr_tex, ms_fbo, ms_rb[2];
static float screen_c[4][3];
static float yoke_at[3][3];              /* the hole in the panel, the shaft's direction (to the player), a point of the grips' axle */
static float yoke_want[2], yoke_now[2]; /* right, up */
static int ms_w, ms_h;

static GLuint make_tex(int w, int h, const void *rgba)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    return t;
}

/* ---- the hall's machines at play: ecrans.bin (tools/hall_games.py), pictures the graphics card reads as they are */
#define MAX_HALL 24
static struct { uint32_t n, w, h, cols, rows, levels, fps, size; } reel;
static unsigned char *reel_data, *reel_at[MAX_HALL];
static uint32_t reel_n[MAX_HALL];            /* pictures of each game */
static GLuint reel_tex;
static float hall_spot[MAX_HALL][6];         /* each screen: where, which way it faces */
static uint32_t n_spot;
static float hall_mean[MAX_HALL][3], hall_light[MAX_HALL][3];     /* its usual light; how far from it it is now */
static float hall_floor, hall_size = 1, hall_time, hall_tube = 1;

static void hall_picture(uint32_t g, uint32_t k)
{
    const unsigned char *p = reel_at[g] + (size_t)k * reel.size + 4;
    uint32_t l;
    for (l = 0; l < reel.levels; l++) {
        const GLsizei w = (GLsizei)(reel.w >> l), h = (GLsizei)(reel.h >> l), n = w * h / 2;
        glCompressedTexSubImage2D(GL_TEXTURE_2D, (GLint)l, (GLint)(g % reel.cols) * w, (GLint)(reel.rows - 1 - g / reel.cols) * h, w, h, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, n, p);
        p += n;
    }
}

/* 0 = no pictures to play: the still ones in cabine.bin stay */
static int hall_init(void)
{
    FILE *f = fopen("ecrans.bin", "rb");
    char id[4];
    uint32_t g, l, k, c, total = 0;
    int ok;
    if (!f) { LOG_INFO("VR: no ecrans.bin, the hall's screens stand still"); return 0; }
    ok = fread(id, 4, 1, f) == 1 && !memcmp(id, "ECR1", 4) && fread(&reel, sizeof reel, 1, f) == 1 && reel.n && reel.n <= MAX_HALL && reel.w && reel.h
        && reel.w <= 1024 && reel.h <= 1024 && reel.levels && reel.levels <= 5 && !((reel.w | reel.h) & ((4u << (reel.levels - 1)) - 1)) && reel.cols && reel.cols <= 8 && reel.rows <= 8
        && reel.cols * reel.rows >= reel.n && reel.fps && reel.fps <= 60 && fread(reel_n, 4, reel.n, f) == reel.n;
    if (ok) {
        for (k = 4, l = 0; l < reel.levels; l++) k += (reel.w >> l) * (reel.h >> l) / 2;
        for (g = 0; g < reel.n; g++) { ok &= reel_n[g] > 0 && reel_n[g] < 1000; total += ok ? reel_n[g] : 0; }
        ok &= k == reel.size;
    }
    if (ok) ok = (reel_data = (unsigned char *)malloc((size_t)total * reel.size)) != NULL && fread(reel_data, reel.size, total, f) == total;
    fclose(f);
    if (!ok) { LOG_ERROR("VR: ecrans.bin is damaged"); free(reel_data); reel_data = NULL; return 0; }
    glGenTextures(1, &reel_tex);
    glBindTexture(GL_TEXTURE_2D, reel_tex);
    for (l = 0; l < reel.levels; l++) {
        const GLsizei w = (GLsizei)(reel.w * reel.cols >> l), h = (GLsizei)(reel.h * reel.rows >> l);
        glCompressedTexImage2D(GL_TEXTURE_2D, (GLint)l, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, w, h, 0, w * h / 2, NULL);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)reel.levels - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    for (g = 0, total = 0; g < reel.n; total += reel_n[g++]) {
        reel_at[g] = reel_data + (size_t)total * reel.size;
        for (k = 0; k < reel_n[g]; k++) for (c = 0; c < 3; c++) hall_mean[g][c] += reel_at[g][(size_t)k * reel.size + c] / 255.0f / (float)reel_n[g];
        hall_picture(g, 0);
    }
    return 1;
}

/* once per picture in the headset: the few screens whose next picture is due, and their light, without jumps */
static void hall_move(void)
{
    static LARGE_INTEGER t0, last;
    static uint32_t shown[MAX_HALL];
    LARGE_INTEGER now, f;
    uint32_t g, c;
    float ease, u;
    QueryPerformanceCounter(&now); QueryPerformanceFrequency(&f);
    ease = t0.QuadPart ? 1 - expf(-(float)(now.QuadPart - last.QuadPart) / (float)f.QuadPart / 0.18f) : 1;
    if (!t0.QuadPart) t0 = now;
    last = now;
    hall_time = setting("RELIEF_SALLE_T", 0, 0, 3600) + (float)((double)((now.QuadPart - t0.QuadPart) % (f.QuadPart * 3600)) / (double)f.QuadPart);
    u = fmodf(hall_time, 31);                /* now and then the tube on one wall falters */
    hall_tube = u > 30.2f && sinf(u * 41) + sinf(u * 67) > 0.3f ? 0.35f : 1;
    if (!reel_data) return;
    glBindTexture(GL_TEXTURE_2D, reel_tex);
    for (g = 0; g < reel.n; g++) {
        const uint32_t k = (uint32_t)((hall_time + (float)g * 1.37f) * (float)reel.fps) % reel_n[g];
        if (k != shown[g]) hall_picture(g, shown[g] = k);
        for (c = 0; c < 3; c++) hall_light[g][c] += (reel_at[g][(size_t)k * reel.size + c] / 255.0f - hall_mean[g][c] - hall_light[g][c]) * ease;
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

/* cabine.bin, next to the exe: see tools/make_cabin.py. 0 = no cabinet, the plain 3D picture stays */
static int cab_init(void)
{
    static const char *const vs = "#version 330 core\n"
        "layout(location=0) in vec3 p; layout(location=1) in vec2 t; layout(location=2) in vec3 c; layout(location=3) in float part;"
        "uniform mat4 m, g[3]; uniform int spots; uniform vec3 spot[48], light[24]; uniform vec4 hall; out vec2 uv; out vec3 col, w; flat out float lit;"
        "void main() { int k = int(part + 0.5); vec4 q = g[k > 2 ? 0 : k] * vec4(p, 1); col = c;"       /* over 2: the hall, out of the screen's light */
        "if (k == 4) { vec3 sum = vec3(0);"                             /* 4: the carpet, lit() of build_room.py for what the screens change */
        "for (int i = 0; i < spots; i++) { vec3 d = (spot[i * 2] - p) / hall.y; float r = dot(d, d) + 1e-6; d /= sqrt(r);"
        "sum += light[i] * max(0., d.y) * pow(max(0., -dot(spot[i * 2 + 1], d)), .7) / (r + .12); }"
        "col = max(c * .35, c + sum * .55); }"
        "if (k == 5) col *= hall.w;"                                     /* 5: the tube that falters */
        "if (k > 5) { float n = float(k - 6), a = 0., t = hall.z, y = (p.y - hall.x) / hall.y;"                /* 6 + n: a player, 14 + n: their arms */
        "vec3 near = vec3(0); for (int i = 0; i < spots; i++) { vec3 d = (spot[i * 2] - p) / hall.y; near += light[i] / (dot(d, d) + .3); }"      /* the screen they play on lights them */
        "col = c * clamp(1. + near * 6., .55, 1.7);"
        "if (n > 7.5) { n -= 8.; a = 1.; }"
        "q.xyz += vec3(sin(t * (.8 + .11 * n) + n * 2.), 0., sin(t * (.6 + .13 * n) + n)) * .014 * hall.y * y;"
        "q.y += a * .012 * hall.y * sin(t * (6. + n)) * smoothstep(-.2, .5, sin(t * (.9 + .2 * n) + n)); }"
        "gl_Position = m * q; w = q.xyz; uv = t; lit = k > 2 ? 0. : 1.; }";
    /* the game's picture lights what is in front of it (six patches) and mirrors, blurred, in the plastic */
    static const char *const fs = "#version 330 core\n"
        "in vec2 uv; in vec3 col, w; flat in float lit; uniform sampler2D s, scr; uniform vec3 eye, c0, cu, cv; uniform float own, glow; out vec4 o;"
        "void main() { vec4 x = texture(s, uv); vec3 add = vec3(0);"
        "if (lit * glow > 0.) { vec3 V = normalize(eye - w), N = normalize(cross(dFdx(w), dFdy(w))), cn = normalize(cross(cu, cv)), sum = vec3(0);"
        "if (dot(N, V) < 0.) N = -N;"
        "for (int i = 0; i < 6; i++) { vec2 a = vec2((float(i % 3) + .5) / 3., (float(i / 3) + .5) / 2.); vec3 L = c0 + cu * a.x + cv * a.y - w;"
        "float r = dot(L, L); L /= sqrt(r); sum += textureLod(scr, a, 8.6).rgb * max(0., dot(N, L)) * max(0., -dot(cn, L)) / (r + .015); }"
        "add = sum * x.rgb * own * .54;"
        "vec3 R = reflect(-V, N); float d = dot(R, cn);"
        "if (d < -.03) { float t = dot(c0 - w, cn) / d; vec3 h = w + R * t - c0; vec2 a = vec2(dot(h, cu) / dot(cu, cu), dot(h, cv) / dot(cv, cv));"
        "vec2 e = smoothstep(vec2(-.08), vec2(.08), a) * smoothstep(vec2(-.08), vec2(.08), 1. - a);"
        "if (t > 0.) add += textureLod(scr, a, clamp(3.5 + 3. * t, 3.5, 6.)).rgb * e.x * e.y * (.34 + .6 * pow(1. - max(0., dot(N, V)), 4.)); } }"
        "add = .35 * (1. - exp(-add * glow / .35));"                    /* a white flash must not dazzle */
        "o = vec4(x.rgb * col + add, x.a); }";
    FILE *f = fopen("cabine.bin", "rb");
    GLuint tx[MAX_BATCH], sh[2];
    uint32_t head[3], hall_at[2], i, n, total = 0;
    float quad[6][9], *data = NULL;
    static const int corner[6] = { 0, 1, 2, 0, 2, 3 };
    static const float cuv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    GLint ok = 0;
    if (!f) { LOG_ERROR("VR: cabine.bin is missing"); return 0; }
    if (fread(head, 4, 3, f) != 3 || memcmp(head, "CAB3", 4) || head[1] > MAX_BATCH || head[2] >= MAX_BATCH
        || fread(screen_c, sizeof screen_c, 1, f) != 1 || fread(yoke_at, sizeof yoke_at, 1, f) != 1 || fread(hall_at, 4, 2, f) != 2
        || hall_at[1] > MAX_HALL || fread(hall_spot, 24, hall_at[1], f) != hall_at[1]) goto broken;
    n_spot = hall_at[1];
    for (i = 0; i < head[1]; i++) {
        uint32_t wh[2];
        void *px;
        if (fread(wh, 4, 2, f) != 2 || !wh[0] || !wh[1] || wh[0] > 8192 || wh[1] > 8192) goto broken;
        px = malloc((size_t)wh[0] * wh[1] * 4);
        if (!px || fread(px, 4, (size_t)wh[0] * wh[1], f) != (size_t)wh[0] * wh[1]) { free(px); goto broken; }
        if (((unsigned char *)px)[3] < 255) clear_tex = i;
        tx[i] = n_spot && i == hall_at[0] && hall_init() ? reel_tex : make_tex((int)wh[0], (int)wh[1], px);
        free(px);
    }
    for (i = 0; i < head[2]; i++) {
        float *more;
        uint32_t b[2];
        if (fread(b, 4, 2, f) != 2 || b[0] >= head[1] || !b[1] || b[1] > 2000000) goto broken;
        n = b[1];
        more = (float *)realloc(data, (size_t)(total + n) * 36);
        if (!more) goto broken;
        data = more;
        if (fread(data + (size_t)total * 9, 36, n, f) != n) goto broken;
        batch[i].tex = tx[b[0]]; batch[i].first = (int)total; batch[i].count = (int)n;
        batch[i].clear = clear_tex && b[0] == clear_tex;
        total += n;
    }
    fclose(f);
    n_batch = (int)head[2];
    {                               /* a little roomier than the real one, at his request; the eyes stay in their place */
        const float size = setting("RELIEF_CAB_TAILLE", 1.3f, 0.8f, 1.5f);
        for (n = 0; n < total * 9; n++) if (n % 9 < 3) data[n] *= size;
        for (n = 1; n < total * 9; n += 9) if (data[n] < hall_floor) hall_floor = data[n];
        for (n = 0; n < n_spot; n++) for (i = 0; i < 3; i++) hall_spot[n][i] *= size;
        hall_size = size;
        for (i = 0; i < 12; i++) (&screen_c[0][0])[i] *= size;
        for (i = 0; i < 3; i++) { yoke_at[0][i] *= size; yoke_at[2][i] *= size; }
    }

    glGenTextures(1, &scr_tex);
    glBindTexture(GL_TEXTURE_2D, scr_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB10_A2, SCR_W, SCR_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenFramebuffers(1, &scr_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, scr_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scr_tex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    /* the screen's quad goes after the cabinet in the same buffer */
    for (i = 0; i < 6; i++) {
        const int c = corner[i];
        memcpy(quad[i], screen_c[c], 12);
        quad[i][3] = cuv[c][0]; quad[i][4] = cuv[c][1];
        quad[i][5] = quad[i][6] = quad[i][7] = 1; quad[i][8] = 0;
    }
    batch[n_batch].tex = scr_tex; batch[n_batch].first = (int)total; batch[n_batch].count = 6;
    glGenVertexArrays(1, &cab_vao);
    glBindVertexArray(cab_vao);
    glGenBuffers(1, &cab_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, cab_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(total + 6) * 36, NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)total * 36, data);
    glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)total * 36, sizeof quad, quad);
    free(data);
    for (i = 0; i < 4; i++) {
        static const int size[4] = { 3, 2, 3, 1 }, from[4] = { 0, 12, 20, 32 };
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, 36, (void *)(size_t)from[i]);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    cab_prog = glCreateProgram();
    for (i = 0; i < 2; i++) {
        sh[i] = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(sh[i], 1, i ? &fs : &vs, NULL);
        glCompileShader(sh[i]);
        glAttachShader(cab_prog, sh[i]);
    }
    glLinkProgram(cab_prog);
    glDeleteShader(sh[0]); glDeleteShader(sh[1]);
    glGetProgramiv(cab_prog, GL_LINK_STATUS, &ok);
    if (!ok) { LOG_ERROR("VR: cabinet shader"); return 0; }
    LOG_INFO("VR: cabinet loaded, %u triangles", total / 3);
    return 1;
broken:
    LOG_ERROR("VR: cabine.bin is damaged");
    fclose(f);
    free(data);
    return 0;
}

/* the game's flat picture, once per frame for both eyes */
static void cab_screen(float glow)
{
    float proj[16];
    int i;
    hall_move();
    glBindFramebuffer(GL_FRAMEBUFFER, scr_fbo);
    glViewport(0, 0, SCR_W, SCR_H);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    beam_clear();
    beam_set_smoothing(1.2f);
    beam_set_linewidth(2.2f);
    beam_set_hotspots(0); beam_set_curve(0); beam_set_reflection(0);
    beam_set_glow(glow);
    for (i = 0; i < n_strokes; i++) {
        const vr_stroke *s = &strokes[i];
        beam_add_line(s->x0 / 250 * SCR_W, (1 - s->y0 / 280) * SCR_H, s->x1 / 250 * SCR_W, (1 - s->y1 / 280) * SCR_H,
                      0xFF, s->rgb);
    }
    mat4_ortho(proj, 0, SCR_W, 0, SCR_H, -1, 1);
    beam_draw_all(proj);
    glBindTexture(GL_TEXTURE_2D, scr_tex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void vr_yoke(float right, float up)
{
    yoke_want[0] = fmaxf(-1, fminf(1, right)); yoke_want[1] = fmaxf(-1, fminf(1, up));
}

/* out = m, after a turn by a about the axis n (unit) through p; column major */
static void turned(float *out, const float *m, const float *p, const float *n, float a)
{
    const float c = cosf(a), s = sinf(a), k = 1 - c;
    float r[16] = { c + n[0] * n[0] * k, n[1] * n[0] * k + n[2] * s, n[2] * n[0] * k - n[1] * s, 0,
                    n[0] * n[1] * k - n[2] * s, c + n[1] * n[1] * k, n[2] * n[1] * k + n[0] * s, 0,
                    n[0] * n[2] * k + n[1] * s, n[1] * n[2] * k - n[0] * s, c + n[2] * n[2] * k, 0, 0, 0, 0, 1 };
    int i, j;
    for (i = 0; i < 3; i++) r[12 + i] = p[i] - r[i] * p[0] - r[4 + i] * p[1] - r[8 + i] * p[2];
    for (j = 0; j < 4; j++) for (i = 0; i < 4; i++)
        out[j * 4 + i] = m[i] * r[j * 4] + m[4 + i] * r[j * 4 + 1] + m[8 + i] * r[j * 4 + 2] + m[12 + i] * r[j * 4 + 3];
}

/* one eye: antialiased, then copied to the framebuffer that was bound */
static void cab_eye(XrPosef pose, XrFovf fov, int w, int h)
{
    const float l = tanf(fov.angleLeft), r = tanf(fov.angleRight), b = tanf(fov.angleDown), t = tanf(fov.angleUp);
    const float nr = 0.03f, fr = 20, c = cosf(origin_yaw), s = sinf(origin_yaw);
    const XrQuaternionf back = { -pose.orientation.x, -pose.orientation.y, -pose.orientation.z, pose.orientation.w };
    static const float across[3] = { 1, 0, 0 };
    static float shine = -1;
    float m[16] = { 0 };            /* column major, cabinet -> clip */
    float g[48] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };       /* where the parts are: the cabinet, the yoke, its grips */
    float at[3], v[3];
    GLint target, vp[4];
    int col, i;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
    glGetIntegerv(GL_VIEWPORT, vp);
    for (col = 0; col < 4; col++) {
        /* image of a unit vector (or of the cabinet's origin) in eye space */
        XrVector3f a = { 0, 0, 0 };
        if (col == 0) { a.x = c; a.z = -s; }
        else if (col == 1) a.y = 1;
        else if (col == 2) { a.x = s; a.z = c; }
        else { a.x = origin.x - pose.position.x; a.y = origin.y - pose.position.y; a.z = origin.z - pose.position.z; }
        a = turn(back, a);
        m[col * 4 + 0] = 2 / (r - l) * a.x + (r + l) / (r - l) * a.z;
        m[col * 4 + 1] = 2 / (t - b) * a.y + (t + b) / (t - b) * a.z;
        m[col * 4 + 2] = -(fr + nr) / (fr - nr) * a.z - (col == 3 ? 2 * fr * nr / (fr - nr) : 0);
        m[col * 4 + 3] = -a.z;
    }
    /* shortcut: the real stops are not in the manual, 38 and 28 degrees are judged from photos */
    turned(g + 16, g, yoke_at[0], yoke_at[1], -0.66f * yoke_now[0]);          /* like a steering wheel */
    turned(g + 32, g + 16, yoke_at[2], across, 0.49f * yoke_now[1]);          /* pushed forward: the sight goes down */
    if (w != ms_w || h != ms_h) {
        if (!ms_fbo) { glGenFramebuffers(1, &ms_fbo); glGenRenderbuffers(2, ms_rb); }
        for (i = 0; i < 2; i++) {
            glBindRenderbuffer(GL_RENDERBUFFER, ms_rb[i]);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, i ? GL_DEPTH_COMPONENT24 : GL_RGBA8, w, h);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_rb[0]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ms_rb[1]);
        ms_w = w; ms_h = h;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo);
    glViewport(0, 0, w, h);
    glClearColor(0.012f, 0.012f, 0.018f, 1);        /* a dark arcade room */
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glUseProgram(cab_prog);
    glUniformMatrix4fv(glGetUniformLocation(cab_prog, "m"), 1, GL_FALSE, m);
    glUniformMatrix4fv(glGetUniformLocation(cab_prog, "g"), 3, GL_FALSE, g);
    glUniform1i(glGetUniformLocation(cab_prog, "spots"), (GLint)n_spot);
    glUniform3fv(glGetUniformLocation(cab_prog, "spot"), 48, &hall_spot[0][0]);
    glUniform3fv(glGetUniformLocation(cab_prog, "light"), 24, &hall_light[0][0]);
    glUniform4f(glGetUniformLocation(cab_prog, "hall"), hall_floor, hall_size, hall_time, hall_tube);
    glUniform1i(glGetUniformLocation(cab_prog, "s"), 0);
    glUniform1i(glGetUniformLocation(cab_prog, "scr"), 1);
    if (shine < 0) shine = setting("RELIEF_CAB_REFLETS", 1, 0, 4);         /* the screen's light on the cabinet */
    glUniform1f(glGetUniformLocation(cab_prog, "glow"), shine);
    v[0] = pose.position.x - origin.x; v[1] = pose.position.y - origin.y; v[2] = pose.position.z - origin.z;
    at[0] = v[0] * c - v[2] * s; at[1] = v[1]; at[2] = v[0] * s + v[2] * c;
    glUniform3fv(glGetUniformLocation(cab_prog, "eye"), 1, at);
    glUniform3fv(glGetUniformLocation(cab_prog, "c0"), 1, screen_c[0]);
    for (i = 0; i < 3; i++) { at[i] = screen_c[1][i] - screen_c[0][i]; v[i] = screen_c[3][i] - screen_c[0][i]; }
    glUniform3fv(glGetUniformLocation(cab_prog, "cu"), 1, at);
    glUniform3fv(glGetUniformLocation(cab_prog, "cv"), 1, v);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, scr_tex);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(cab_vao);
    for (i = 0; i <= n_batch; i++) {
        /* stickers lie on the panels' faces: pull the textured ones forward, the screen most */
        if (i == n_batch) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-4, -32); }
        else if (batch[i].tex != batch[0].tex) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2, -8); }
        else glDisable(GL_POLYGON_OFFSET_FILL);
        if (batch[i].clear) {
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
            glDepthMask(GL_FALSE);
        } else { glDisable(GL_BLEND); glDepthMask(GL_TRUE); }
        if (i == n_batch) glUniform1f(glGetUniformLocation(cab_prog, "glow"), 0);          /* the screen itself */
        glUniform1f(glGetUniformLocation(cab_prog, "own"), batch[i].tex == batch[0].tex ? 0.16f : batch[i].clear ? 0.0f : 0.8f);
        glBindTexture(GL_TEXTURE_2D, batch[i].tex);
        glDrawArrays(GL_TRIANGLES, batch[i].first, batch[i].count);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)target);
    glBlitFramebuffer(0, 0, w, h, vp[0], vp[1], vp[0] + w, vp[1] + h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)target);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

static void draw_eye(XrPosef pose, XrFovf fov, int w, int h, float glow)
{
    static float metres, wide, thick;
    const float l = tanf(fov.angleLeft), r = tanf(fov.angleRight), b = tanf(fov.angleDown), t = tanf(fov.angleUp);
    const XrQuaternionf back = { -pose.orientation.x, -pose.orientation.y, -pose.orientation.z, pose.orientation.w };
    float beam;
    float proj[16];
    int i, e;
    if (metres == 0) {
        metres = setting("RELIEF_VR_METRES", 2.5f, 0.5f, 50);   /* distance of w = 1 */
        wide = setting("RELIEF_VR_LARGEUR", 0.6f, 0.3f, 1.5f);  /* tangent of half the 4:3 picture's width */
        thick = setting("RELIEF_VR_TRAIT", 0.002f, 0.001f, 0.01f);      /* a stroke's width, tangent: 0.0035 filled the far ships in */
    }
    beam = w / (r - l) * thick;                                 /* the same width to the eye at any resolution */
    if (cab_on) { cab_eye(pose, fov, w, h); return; }
    beam_clear();
    beam_set_smoothing(1.2f);
    beam_set_linewidth(beam < 1.5f ? 1.5f : beam);
    beam_set_hotspots(0); beam_set_curve(0); beam_set_reflection(0);
    beam_set_glow(glow);
    for (i = 0; i < n_strokes; i++) {
        const vr_stroke *s = &strokes[i];
        XrVector3f p[2];
        float X[2], Y[2];
        p[0] = place(s->x0, s->y0, s->w0, metres, wide);
        p[1] = place(s->x1, s->y1, s->w1, metres, wide);
        for (e = 0; e < 2; e++) {
            p[e].x -= pose.position.x; p[e].y -= pose.position.y; p[e].z -= pose.position.z;
            p[e] = turn(back, p[e]);
        }
        if (p[0].z > -0.05f && p[1].z > -0.05f) continue;       /* behind the eye */
        for (e = 0; e < 2; e++) if (p[e].z > -0.05f) {
            const float u = (-0.05f - p[e].z) / (p[!e].z - p[e].z);
            p[e].x += (p[!e].x - p[e].x) * u; p[e].y += (p[!e].y - p[e].y) * u; p[e].z = -0.05f;
        }
        for (e = 0; e < 2; e++) {
            X[e] = (p[e].x / -p[e].z - l) / (r - l) * w;
            Y[e] = (p[e].y / -p[e].z - b) / (t - b) * h;
        }
        if (s->x0 == s->x1 && s->y0 == s->y1)                   /* a star: thinner, it would go out */
            beam_add_line_w(X[0], Y[0], X[1], Y[1], 0xFF, s->rgb, w / (r - l) * 0.00175f);
        else beam_add_line(X[0], Y[0], X[1], Y[1], 0xFF, s->rgb);
    }
    mat4_ortho(proj, 0, (float)w, 0, (float)h, -1, 1);
    beam_draw_all(proj);
}

void vr_test_picture(unsigned target, int w, int h, float glow)
{
    int e;
    static int tried;
    const float look = setting("RELIEF_CAB_REGARD", 0, -1.6f, 1.6f);   /* test shots: head turned down (<0) or up */
    const float side = setting("RELIEF_CAB_COTE", 0, -3.2f, 3.2f);     /* and to the right (<0) or left */
    LARGE_INTEGER t0, t1, f;
    memcpy(yoke_now, yoke_want, sizeof yoke_now);
    if (!tried && getenv("RELIEF_CABINE")) { tried = 1; cab_on = cab_init(); }
    glFinish();
    QueryPerformanceCounter(&t0);
    if (cab_on) cab_screen(glow);
    for (e = 0; e < 2; e++) {
        XrPosef pose = { { 0, 0, 0, 1 }, { e ? 0.032f : -0.032f, 0, 0 } };
        XrFovf fov = { -0.87f, 0.87f, 0.80f, -0.80f };
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glViewport(e * w / 2, 0, w / 2, h);
        pose.orientation.x = cosf(side / 2) * sinf(look / 2); pose.orientation.y = sinf(side / 2) * cosf(look / 2);
        pose.orientation.z = -sinf(side / 2) * sinf(look / 2); pose.orientation.w = cosf(side / 2) * cosf(look / 2);
        draw_eye(pose, fov, w / 2, h, glow);
    }
    glFinish();
    QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&f);
    LOG_INFO("VR: both eyes in %.2f ms", (double)(t1.QuadPart - t0.QuadPart) * 1000 / (double)f.QuadPart);
}

/* ---- the headset ---------------------------------------------------------- */

static int bad(XrResult r, const char *what)
{
    if (XR_SUCCEEDED(r)) return 0;
    LOG_ERROR("VR: %s failed (%d)", what, (int)r);
    return 1;
}

static const char *const btn_name[N_ACT] = { "fire_right", "fire_left", "thumb", "cable", "coin", "aim_left", "aim_right", "leave", "hand_left", "hand_right" };

static XrAction action(const char *name, XrActionType type)
{
    XrActionCreateInfo ci = { XR_TYPE_ACTION_CREATE_INFO };
    XrAction a = XR_NULL_HANDLE;
    ci.actionType = type;
    strcpy(ci.actionName, name);
    strcpy(ci.localizedActionName, name);
    bad(xrCreateAction(acts, &ci, &a), name);
    return a;
}

static void init_input(void)                  /* without it the game still runs with the pad or the mouse */
{
    static const struct { int a; const char *path; } map[] = {      /* -1 = the stick */
        { -1, "/user/hand/left/input/thumbstick" }, { -1, "/user/hand/right/input/thumbstick" },
        { FIRE_R, "/user/hand/right/input/trigger/value" }, { THUMB, "/user/hand/right/input/a/click" }, { THUMB, "/user/hand/right/input/b/click" },
        { FIRE_L, "/user/hand/left/input/trigger/value" }, { CABLE, "/user/hand/left/input/x/click" }, { LEAVE, "/user/hand/left/input/y/click" },
        { TAKE_L, "/user/hand/left/input/squeeze/value" }, { TAKE_R, "/user/hand/right/input/squeeze/value" },
        { HAND_L, "/user/hand/left/input/aim/pose" }, { HAND_R, "/user/hand/right/input/aim/pose" },
        { COIN, "/user/hand/left/input/thumbstick/click" }, { COIN, "/user/hand/right/input/thumbstick/click" } };
    static const char *const *const names = btn_name;
    XrActionSetCreateInfo si = { XR_TYPE_ACTION_SET_CREATE_INFO };
    XrActionSuggestedBinding b[sizeof map / sizeof map[0]];
    XrInteractionProfileSuggestedBinding sb = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
    XrSessionActionSetsAttachInfo at = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    int i;
    strcpy(si.actionSetName, "game");
    strcpy(si.localizedActionSetName, "game");
    if (bad(xrCreateActionSet(inst, &si, &acts), "action set")) return;
    a_stick = action("yoke", XR_ACTION_TYPE_VECTOR2F_INPUT);
    for (i = 0; i < N_BTN; i++) a_btn[i] = action(names[i], XR_ACTION_TYPE_BOOLEAN_INPUT);
    for (i = 0; i < 2; i++) a_hand[i] = action(names[HAND_L + i], XR_ACTION_TYPE_POSE_INPUT);
    for (i = 0; i < (int)(sizeof map / sizeof map[0]); i++) {
        b[i].action = map[i].a < 0 ? a_stick : map[i].a < N_BTN ? a_btn[map[i].a] : a_hand[map[i].a - HAND_L];
        if (bad(xrStringToPath(inst, map[i].path, &b[i].binding), map[i].path)) return;
    }
    if (bad(xrStringToPath(inst, "/interaction_profiles/oculus/touch_controller", &sb.interactionProfile), "profile")) return;
    sb.countSuggestedBindings = sizeof map / sizeof map[0];
    sb.suggestedBindings = b;
    if (bad(xrSuggestInteractionProfileBindings(inst, &sb), "bindings")) return;
    for (i = 0; i < 2; i++) {                 /* without them the sticks still steer */
        XrActionSpaceCreateInfo hi = { XR_TYPE_ACTION_SPACE_CREATE_INFO };
        hi.action = a_hand[i];
        hi.poseInActionSpace.orientation.w = 1;
        if (bad(xrCreateActionSpace(sess, &hi, &hand_space[i]), names[HAND_L + i])) hand_space[i] = XR_NULL_HANDLE;
    }
    at.countActionSets = 1;
    at.actionSets = &acts;
    input_on = !bad(xrAttachSessionActionSets(sess, &at), "attach");
}

/* where hand i (0 left, 1 right) points on the picture, in the tube's units; 0 = out of sight or pointing away */
static int pointed(int i, float *x, float *y)
{
    const float c = cosf(origin_yaw), s = sinf(origin_yaw);
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    const XrVector3f ahead = { 0, 0, -1 };
    XrSpaceLocation l = { XR_TYPE_SPACE_LOCATION };
    XrVector3f v[2];
    float to[2][3], far4[4][3];
    int k;
    if (!have_origin || !hand_space[i] || XR_FAILED(xrLocateSpace(hand_space[i], space, frame_time, &l)) || (l.locationFlags & need) != need) return 0;
    v[0] = l.pose.position; v[1] = turn(l.pose.orientation, ahead);
    v[0].x -= origin.x; v[0].y -= origin.y; v[0].z -= origin.z;
    for (k = 0; k < 2; k++) { to[k][0] = v[k].x * c - v[k].z * s; to[k][1] = v[k].y; to[k][2] = v[k].x * s + v[k].z * c; }
    for (k = 0; k < 4; k++) {               /* no cabinet: the picture as far as the sight on distant targets */
        const float d = setting("RELIEF_VR_METRES", 2.5f, 0.5f, 50) / 0.5f, w = setting("RELIEF_VR_LARGEUR", 0.6f, 0.3f, 1.5f) * d;
        far4[k][0] = k == 1 || k == 2 ? w : -w; far4[k][1] = k < 2 ? -0.75f * w : 0.75f * w; far4[k][2] = -d;
    }
    return hand_points(to[0], to[1], cab_on ? screen_c : far4, x, y);
}

int vr_input(int let_go, float *x, float *y, vr_buttons *b)
{
    enum { NOBODY, STICK, HAND };
    static int who = HAND, hand = 1, was_take[2], was_leave = 1;
    static float last[2], at[2] = { 125, 140 }, off[2];
    XrActiveActionSet set = { XR_NULL_HANDLE, XR_NULL_PATH };
    XrActionsSyncInfo si = { XR_TYPE_ACTIONS_SYNC_INFO };
    XrActionStateGetInfo gi = { XR_TYPE_ACTION_STATE_GET_INFO };
    XrActionStateVector2f v = { XR_TYPE_ACTION_STATE_VECTOR2F };
    float px, py, push;
    int down[N_BTN], i;
    memset(b, 0, sizeof *b);
    if (!input_on || state != XR_SESSION_STATE_FOCUSED) return 0;
    set.actionSet = acts;
    si.countActiveActionSets = 1;
    si.activeActionSets = &set;
    if (xrSyncActions(sess, &si) != XR_SUCCESS) return 0;
    gi.action = a_stick;
    if (XR_FAILED(xrGetActionStateVector2f(sess, &gi, &v)) || !v.isActive) { if (let_go) who = NOBODY; return 0; }       /* asleep */
    for (i = 0; i < N_BTN; i++) {
        XrActionStateBoolean s = { XR_TYPE_ACTION_STATE_BOOLEAN };
        gi.action = a_btn[i];
        down[i] = XR_SUCCEEDED(xrGetActionStateBoolean(sess, &gi, &s)) && s.isActive && s.currentState;
    }
    for (i = THUMB; i < N_BTN; i++) {          /* the log tells which presses reach the game */
        static int was[N_BTN];
        if (down[i] && !was[i]) LOG_INFO("VR: button %s", btn_name[i]);
        was[i] = down[i];
    }
    b->fire_r = down[FIRE_R]; b->fire_l = down[FIRE_L]; b->thumb = down[THUMB]; b->cable = down[CABLE]; b->coin = down[COIN];
    b->leave = down[LEAVE] && !was_leave;                             /* not one still held from before */
    was_leave = down[LEAVE];
    push = down[COIN] ? 0 : fmaxf(fabsf(v.currentState.x), fabsf(v.currentState.y));       /* a click also leans it */
    if (let_go == 1 || (let_go && push < 0.1f)) who = NOBODY;         /* 2: a pad, unless it is this very stick passed on */
    if (push > (who == HAND ? 0.6f : 0.25f)) who = STICK;             /* a thumb resting on it is not a push */
    if (who == NOBODY && (b->fire_r || b->fire_l || b->thumb || b->cable)) { who = HAND; hand = !b->fire_l || b->fire_r; }
    for (i = 0; i < 2; i++) {                /* a side button: this hand aims from now on; if it already does, here is the middle */
        if (down[TAKE_L + i] && !was_take[i] && pointed(i, &px, &py)) {
            const int again = who == HAND && hand == i;
            who = HAND; hand = i;
            off[0] = again ? 125 - px : 0; off[1] = again ? 140 - py : 0;
        }
        was_take[i] = down[TAKE_L + i];
    }
    if (who == HAND) {
        if (pointed(hand, &px, &py)) { at[0] = px + off[0]; at[1] = py + off[1]; }          /* out of sight: the sight stays put */
        *x = at[0]; *y = at[1];
        return 3;
    }
    if (who == STICK) { last[0] = v.currentState.x; last[1] = v.currentState.y; }
    *x = last[0]; *y = last[1];
    return who == NOBODY ? 1 : 2;
}

static int open_headset(XrSystemId *sys)
{
    static const char *const ext[] = { XR_KHR_OPENGL_ENABLE_EXTENSION_NAME };
    XrInstanceCreateInfo ii = { XR_TYPE_INSTANCE_CREATE_INFO };
    XrSystemGetInfo gi = { XR_TYPE_SYSTEM_GET_INFO };
    PFN_xrCreateInstance create = NULL;
    HMODULE dll = LoadLibraryA("openxr_loader.dll");
    if (!dll || !(get_proc = (PFN_xrGetInstanceProcAddr)(void *)GetProcAddress(dll, "xrGetInstanceProcAddr"))) {
        LOG_ERROR("VR: openxr_loader.dll is missing next to the exe");
        return 0;
    }
    if (bad(get_proc(XR_NULL_HANDLE, "xrCreateInstance", (PFN_xrVoidFunction *)&create), "xrCreateInstance")) return 0;
    strcpy(ii.applicationInfo.applicationName, "Star Wars VR");
    ii.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    ii.enabledExtensionCount = 1;
    ii.enabledExtensionNames = ext;
    if (bad(create(&ii, &inst), "instance")) { inst = XR_NULL_HANDLE; return 0; }
#define LOAD(f) if (bad(get_proc(inst, #f, (PFN_xrVoidFunction *)&f), #f)) return 0;
    XR_FUNCS(LOAD)
    gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    return !bad(xrGetSystem(inst, &gi, sys), "headset");
}

int vr_headset(void)
{
    XrSystemId sys;
    const int there = open_headset(&sys);
    vr_shutdown();
    return there;
}

int vr_init(void *hdc, void *hglrc)
{
    XrGraphicsRequirementsOpenGLKHR req = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
    XrGraphicsBindingOpenGLWin32KHR gl = { XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR };
    XrSessionCreateInfo si = { XR_TYPE_SESSION_CREATE_INFO };
    XrReferenceSpaceCreateInfo ri = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    XrViewConfigurationView vc[2] = { { XR_TYPE_VIEW_CONFIGURATION_VIEW }, { XR_TYPE_VIEW_CONFIGURATION_VIEW } };
    XrSystemId sys;
    int64_t fmt[64], want = 0;
    uint32_t n = 0, i, k;
    if (!open_headset(&sys) || bad(xrGetOpenGLGraphicsRequirementsKHR(inst, sys, &req), "OpenGL")) return 0;
    gl.hDC = (HDC)hdc;
    gl.hGLRC = (HGLRC)hglrc;
    si.next = &gl;
    si.systemId = sys;
    if (bad(xrCreateSession(inst, &si, &sess), "session")) { sess = XR_NULL_HANDLE; return 0; }
    ri.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    ri.poseInReferenceSpace.orientation.w = 1;
    if (bad(xrCreateReferenceSpace(sess, &ri, &space), "space")) return 0;
    if (bad(xrEnumerateViewConfigurationViews(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, vc), "views")) return 0;
    eye_w = (int)vc[0].recommendedImageRectWidth;
    eye_h = (int)vc[0].recommendedImageRectHeight;
    if (bad(xrEnumerateSwapchainFormats(sess, 64, &n, fmt), "formats")) return 0;
    for (i = 0; i < n; i++) if (fmt[i] == GL_SRGB8_ALPHA8 || (fmt[i] == GL_RGBA8 && !want)) want = fmt[i];
    if (!want) { LOG_ERROR("VR: no 8-bit image format"); return 0; }
    for (i = 0; i < 2; i++) {
        XrSwapchainCreateInfo ci = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
        ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        ci.format = want;
        ci.sampleCount = ci.faceCount = ci.arraySize = ci.mipCount = 1;
        ci.width = (uint32_t)eye_w;
        ci.height = (uint32_t)eye_h;
        if (bad(xrCreateSwapchain(sess, &ci, &eyes[i].sc), "swapchain")) return 0;
        for (k = 0; k < 8; k++) eyes[i].img[k].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
        if (bad(xrEnumerateSwapchainImages(eyes[i].sc, 8, &n, (XrSwapchainImageBaseHeader *)eyes[i].img), "images")) return 0;
    }
    glGenFramebuffers(2, fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, eye_w, eye_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { LOG_ERROR("VR: framebuffer"); return 0; }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    init_input();
    if (getenv("RELIEF_CABINE")) cab_on = cab_init();
    LOG_INFO("VR: headset ready, %dx%d per eye, format 0x%X, controllers %s", eye_w, eye_h, (unsigned)want, input_on ? "on" : "off");
    return 1;
}

void vr_shutdown(void)
{
    if (sess) xrDestroySession(sess);
    if (inst && xrDestroyInstance) xrDestroyInstance(inst);
    sess = XR_NULL_HANDLE; inst = XR_NULL_HANDLE; running = 0;
}

static void events(void)
{
    for (;;) {
        XrEventDataBuffer ev = { XR_TYPE_EVENT_DATA_BUFFER };
        if (xrPollEvent(inst, &ev) != XR_SUCCESS) return;
        if (ev.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) have_origin = 0;     /* recentred from the headset */
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            state = ((XrEventDataSessionStateChanged *)&ev)->state;
            LOG_INFO("VR: session state %d", (int)state);
            if (state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi = { XR_TYPE_SESSION_BEGIN_INFO };
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                running = !bad(xrBeginSession(sess, &bi), "begin");
            } else if (state == XR_SESSION_STATE_STOPPING) {
                xrEndSession(sess);
                running = 0;
            }
        }
    }
}

static double now_ms(void)
{
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000 / (double)f.QuadPart;
}

/* what the headset missed, and who was late: the game between two pictures, our drawing, or the headset's own wait */
static double left_at, drew_ms;
static void pace(const XrFrameState *fs, double game, double wait)
{
    static XrTime before;
    static double since, worst, worst_game, worst_draw, worst_wait;
    static int seen, missed;
    const double period = (double)fs->predictedDisplayPeriod / 1e6, gap = (double)(fs->predictedDisplayTime - before) / 1e6, now = now_ms();
    const int lost = before && period > 0 ? (int)(gap / period + 0.5) - 1 : 0;
    before = fs->predictedDisplayTime;
    if (!since) since = now;
    if (lost > 0 && gap < 5000) missed += lost;
    seen++;
    if (gap < 5000 && gap > worst) worst = gap;
    if (game > worst_game) worst_game = game;
    if (drew_ms > worst_draw) worst_draw = drew_ms;
    if (wait > worst_wait) worst_wait = wait;
    if (lost >= 3 && gap < 5000) LOG_INFO("VR: froze %.0f ms (game %.1f, drawing %.1f, headset's wait %.1f)", gap, game, drew_ms, wait);
    if (now - since < 10000) return;
    LOG_INFO("VR: %d pictures at %.0f Hz, %d missed; longest gap %.0f ms, game %.1f, drawing %.1f, headset's wait %.1f",
             seen, period > 0 ? 1000 / period : 0, missed, worst, worst_game, worst_draw, worst_wait);
    since = now; seen = missed = 0; worst = worst_game = worst_draw = worst_wait = 0;
}

int vr_frame(int win_w, int win_h, float glow)
{
    XrFrameState fs = { XR_TYPE_FRAME_STATE };
    XrFrameEndInfo ei = { XR_TYPE_FRAME_END_INFO };
    XrCompositionLayerProjectionView pv[2];
    XrCompositionLayerProjection layer = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    const XrCompositionLayerBaseHeader *layers[1];
    int e, drawn = 0;
    const double came = now_ms();
    double woke;
    if (!sess) return 0;
    events();
    if (!running || bad(xrWaitFrame(sess, NULL, &fs), "wait") || bad(xrBeginFrame(sess, NULL), "frame")) return 0;
    woke = now_ms();
    pace(&fs, left_at ? came - left_at : 0, woke - came);
    ei.displayTime = frame_time = fs.predictedDisplayTime;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    if (fs.shouldRender) {
        XrViewLocateInfo li = { XR_TYPE_VIEW_LOCATE_INFO };
        XrViewState vs = { XR_TYPE_VIEW_STATE };
        XrView v[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
        const XrViewStateFlags need = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
        uint32_t n = 0;
        li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime = fs.predictedDisplayTime;
        li.space = space;
        if (!bad(xrLocateViews(sess, &li, &vs, 2, &n, v), "locate") && (vs.viewStateFlags & need) == need) {
            if (!have_origin) {
                const XrVector3f ahead = { 0, 0, -1 };
                const XrVector3f f = turn(v[0].pose.orientation, ahead);
                origin.x = (v[0].pose.position.x + v[1].pose.position.x) / 2;
                origin.y = (v[0].pose.position.y + v[1].pose.position.y) / 2;
                origin.z = (v[0].pose.position.z + v[1].pose.position.z) / 2;
                origin_yaw = atan2f(-f.x, -f.z);
                have_origin = 1;
            }
            drawn = 1;
            {                       /* the ears turn with the head, the sources stay: pose in the seat's axes */
                const XrQuaternionf q = v[0].pose.orientation;
                const float c = cosf(origin_yaw), s = sinf(origin_yaw), hc = cosf(origin_yaw / 2), hs = -sinf(origin_yaw / 2);
                const float dx = (v[0].pose.position.x + v[1].pose.position.x) / 2 - origin.x, dz = (v[0].pose.position.z + v[1].pose.position.z) / 2 - origin.z;
                const float turn4[4] = { hc * q.x + hs * q.z, hc * q.y + hs * q.w, hc * q.z - hs * q.x, hc * q.w - hs * q.y };
                const float move[3] = { dx * c - dz * s, (v[0].pose.position.y + v[1].pose.position.y) / 2 - origin.y, dx * s + dz * c };
                vr_sound_head(turn4, move);
            }
            for (int i = 0; i < 2; i++) yoke_now[i] += (yoke_want[i] - yoke_now[i]) * 0.5f;       /* 256 steps from the machine: no jerks */
            if (cab_on) cab_screen(glow);
            for (e = 0; e < 2; e++) {
                XrSwapchainImageAcquireInfo ai = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
                XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
                XrSwapchainImageReleaseInfo oi = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
                uint32_t k = 0;
                wi.timeout = XR_INFINITE_DURATION;
                glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
                glViewport(0, 0, eye_w, eye_h);
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                draw_eye(v[e].pose, v[e].fov, eye_w, eye_h, glow);
                if (bad(xrAcquireSwapchainImage(eyes[e].sc, &ai, &k), "acquire")) { drawn = 0; break; }
                if (bad(xrWaitSwapchainImage(eyes[e].sc, &wi), "image")) drawn = 0;
                glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
                glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, eyes[e].img[k].image, 0);
                glBlitFramebuffer(0, 0, eye_w, eye_h, 0, 0, eye_w, eye_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                if (bad(xrReleaseSwapchainImage(eyes[e].sc, &oi), "release")) drawn = 0;
                if (!drawn) break;
                memset(&pv[e], 0, sizeof pv[e]);
                pv[e].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
                pv[e].pose = v[e].pose;
                pv[e].fov = v[e].fov;
                pv[e].subImage.swapchain = eyes[e].sc;
                pv[e].subImage.imageRect.extent.width = eye_w;
                pv[e].subImage.imageRect.extent.height = eye_h;
            }
            /* the window shows the right eye's view, for whoever watches the screen */
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            {
                const int h = eye_w * win_h / (win_w > 0 ? win_w : 1), y = h < eye_h ? (eye_h - h) / 2 : 0;
                glBlitFramebuffer(0, y, eye_w, eye_h - y, 0, 0, win_w, win_h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, win_w, win_h);
        }
    }
    if (drawn) {
        layer.space = space;
        layer.viewCount = 2;
        layer.views = pv;
        layers[0] = (const XrCompositionLayerBaseHeader *)&layer;
        ei.layerCount = 1;
        ei.layers = layers;
    }
    bad(xrEndFrame(sess, &ei), "end");
    left_at = now_ms();
    drew_ms = left_at - woke;
    return drawn;
}
