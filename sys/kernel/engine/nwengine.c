/* NwEngine - 3D model editor with texture painting.  Command: NwEngine [file.obj] */
#include "../nwos_internal.h"
#include "../memory/pmm.h"
#include "../font.h"
#include "../../../drivers/mouse.h"
#include "nw3d.h"

unsigned int strlen(const char* s);
#include "nwengine.h"
#include "../desk/desk.h"
int keyboard_take_ctrl_c(void);

static int nwengine_take_ctrl_c(void)
{
    if (desk_in_task() && desk_task_ctrl_c()) return 1;
    return keyboard_take_ctrl_c();
}

void fb_blit_scaled(const uint32_t* src, int w, int h);
void graphics_begin(void);
void graphics_end(void);
void fb_backbuffer_end(void);
void fb_set_program_mouse(int visible);

#define SW 1280
#define SH 720
#define VX 152                       /* 3D view */
#define VY 32
#define VW 784
#define VH 662
#define RX 948                       /* right panel */
#define TS 320                       /* texture view size */
#define TY 40
#define UNDO 8
#define NO_FACE 0xFFFFFFFFu

enum { MODE_VERTEX, MODE_FACE, MODE_PAINT };
enum { DRAG_NONE, DRAG_ORBIT, DRAG_PAN, DRAG_MOVE, DRAG_PAINT, DRAG_TEXPAINT };
/* button actions that have no keyboard letter */
enum { ACT_CUBE = 1000, ACT_PLANE, ACT_PYRAMID, ACT_SPHERE, ACT_CYLINDER,
       ACT_FILL, ACT_BRUSH_LESS, ACT_BRUSH_MORE };

static const uint32_t palette[32] = {
    0x000000, 0x404040, 0x808080, 0xC0C0C0, 0xFFFFFF, 0x7F0000, 0xFF2222, 0xFF8888,
    0xFF8822, 0xFFDD22, 0xFFF3A0, 0x665500, 0x22CC44, 0x0B6623, 0x9BE89B, 0x556B2F,
    0x22DDDD, 0x2266FF, 0x0A2A88, 0x99BBFF, 0x8833CC, 0xDD22DD, 0xFF99CC, 0x5A2D0C,
    0x8B5A2B, 0xC68E5B, 0xF2C9A0, 0x6E7B8B, 0x3FA9C8, 0x1B1F27, 0xB22222, 0xD4AF37 };

static const struct { int x, y, w, act; const char* label; } buttons[] = {
    {   4,   4, 56, 'n', "New" },  {  64,   4, 56, 'o', "Open" },
    { 124,   4, 56, 's', "Save" }, { 184,   4, 56, 'u', "Undo" },
    { 244,   4, 56, 'h', "Help" }, { 304,   4, 56, 'q', "Quit" },
    { 4,  40, 144, '1', "1 Vertices" }, { 4,  62, 144, '2', "2 Faces" },
    { 4,  84, 144, '3', "3 Paint" },
    { 4, 126, 144, ACT_CUBE, "+ Cube" },       { 4, 148, 144, ACT_PLANE, "+ Plane" },
    { 4, 170, 144, ACT_PYRAMID, "+ Pyramid" }, { 4, 192, 144, ACT_SPHERE, "+ Sphere" },
    { 4, 214, 144, ACT_CYLINDER, "+ Cylinder" },
    { 4, 256, 144, 'e', "E Extrude" },  { 4, 278, 144, 'b', "B Subdivide" },
    { 4, 300, 144, 'c', "C Copy" },     { 4, 322, 144, 'f', "F New face" },
    { 4, 344, 144, KEY_DELETE, "Del Delete" },
    { 4, 366, 144, 'a', "A All/None" }, { 4, 388, 144, 'm', "M Unwrap UV" },
    { 4, 430, 144, '[', "[ smaller" },  { 4, 452, 144, ']', "] bigger" },
    { 4, 474, 144, 'r', "R rotate Y" }, { 4, 496, 144, 'k', "K rotate X" },
    { 4, 538, 144, 'w', "W Wireframe" },{ 4, 560, 144, '.', ". Center view" },
    { RX, 528, 100, ACT_BRUSH_LESS, "Brush -" }, { RX + 104, 528, 100, ACT_BRUSH_MORE, "Brush +" },
    { RX + 208, 528, 112, ACT_FILL, "G Fill face" },
    { RX, 550, 156, 't', "T Load texture" }, { RX + 164, 550, 156, 'v', "V Pick color" },
};
#define BUTTONS ((int)(sizeof(buttons) / sizeof(buttons[0])))

typedef struct {
    uint32_t canvas[SW * SH];
    uint32_t view_color[VW * VH];
    float    view_depth[VW * VH];
    uint32_t view_face[VW * VH];
    float    sx[NW_MAXV], sy[NW_MAXV], sz[NW_MAXV];   /* projected vertices */
    uint32_t under[24 * 24];                          /* below the pointer */
} Buffers;

static Buffers* B;
static NwModel* M;
static NwModel* undo_stack[UNDO];
static int undo_count;

static NwVec target;
static float yaw, pitch, dist;
static NwVec cam_pos, cam_r, cam_u, cam_f;
static const float focal = 800.0f;

static int mode, wire, brush, dirty_model, quit_armed, show_help;
static uint32_t color;
static char filename[128];
static char status[160];

/* ---------------------------------------------------------------- drawing */

static void rect(int x, int y, int w, int h, uint32_t c)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            B->canvas[(y + j) * SW + x + i] = c;
}

static void text(int x, int y, const char* s, uint32_t c)
{
    for (; *s && x + 8 <= SW; s++, x += 8) {
        int i, j;
        unsigned char ch = (unsigned char)*s;
        if (ch >= 128 || y < 0 || y + 8 > SH) continue;
        for (j = 0; j < 8; j++)
            for (i = 0; i < 8; i++)
                if (font8x8_basic[ch][j] & (1 << i))
                    B->canvas[(y + j) * SW + x + i] = c;
    }
}

static void line(int x0, int y0, int x1, int y1, uint32_t c,
                 int lx, int ly, int lw, int lh)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy, guard = 4000;
    while (guard--) {
        int e2;
        if (x0 >= lx && y0 >= ly && x0 < lx + lw && y0 < ly + lh)
            B->canvas[y0 * SW + x0] = c;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

/* ---------------------------------------------------------------- camera */

static void camera_update(void)
{
    float cy = nw_cos(yaw), sy = nw_sin(yaw), cp = nw_cos(pitch), sp = nw_sin(pitch);
    cam_r = nw_vec(cy, 0, -sy);
    cam_f = nw_vec(-sy * cp, -sp, -cy * cp);
    cam_u = nw_cross(cam_r, cam_f);
    cam_pos = nw_sub(target, nw_mul(cam_f, dist));
}

static NwVec to_camera(NwVec p)
{
    NwVec d = nw_sub(p, cam_pos);
    return nw_vec(nw_dot(d, cam_r), nw_dot(d, cam_u), nw_dot(d, cam_f));
}

/* camera space -> view pixels; returns 0 behind the camera */
static int project(NwVec c, float* x, float* y)
{
    if (c.z < 0.05f) return 0;
    *x = VW * 0.5f + c.x * focal / c.z;
    *y = VH * 0.5f - c.y * focal / c.z;
    return 1;
}

static void center_view(void)
{
    NwVec lo, hi;
    float r;
    int i;
    if (!M->nv) { target = nw_vec(0, 0, 0); dist = 8; return; }
    lo = hi = M->v[0];
    for (i = 1; i < M->nv; i++) {
        NwVec p = M->v[i];
        if (p.x < lo.x) lo.x = p.x;
        if (p.x > hi.x) hi.x = p.x;
        if (p.y < lo.y) lo.y = p.y;
        if (p.y > hi.y) hi.y = p.y;
        if (p.z < lo.z) lo.z = p.z;
        if (p.z > hi.z) hi.z = p.z;
    }
    target = nw_mul(nw_add(lo, hi), 0.5f);
    r = nw_sqrt(nw_dot(nw_sub(hi, lo), nw_sub(hi, lo))) * 0.5f;
    dist = r * 3.2f + 0.5f;
}

/* world segment clipped to the near plane */
static void line3d(NwVec a, NwVec b, uint32_t c, int on_top)
{
    NwVec p = to_camera(a), q = to_camera(b);
    float x0, y0, x1, y1;
    int i, steps;
    if (p.z < 0.1f && q.z < 0.1f) return;
    if (p.z < 0.1f) p = nw_add(p, nw_mul(nw_sub(q, p), (0.1f - p.z) / (q.z - p.z)));
    if (q.z < 0.1f) q = nw_add(q, nw_mul(nw_sub(p, q), (0.1f - q.z) / (p.z - q.z)));
    if (!project(p, &x0, &y0) || !project(q, &x1, &y1)) return;
    if (x0 < -4000 || x0 > 4000 || y0 < -4000 || y0 > 4000 ||
        x1 < -4000 || x1 > 4000 || y1 < -4000 || y1 > 4000) return;
    steps = (int)((x1 > x0 ? x1 - x0 : x0 - x1) + (y1 > y0 ? y1 - y0 : y0 - y1)) + 1;
    for (i = 0; i <= steps; i++) {
        float k = (float)i / steps;
        int x = (int)(x0 + (x1 - x0) * k), y = (int)(y0 + (y1 - y0) * k);
        float iz = 1.0f / p.z + (1.0f / q.z - 1.0f / p.z) * k;
        if (x < 0 || y < 0 || x >= VW || y >= VH) continue;
        /* hidden edges stay hidden unless asked for */
        if (!on_top && iz * 1.02f < B->view_depth[y * VW + x]) continue;
        B->view_color[y * VW + x] = c;
    }
}

static void draw_view(void)
{
    NwTarget t = { B->view_color, B->view_depth, B->view_face, VW, VH };
    int i, k, j;

    camera_update();
    for (i = 0; i < VW * VH; i++) {
        B->view_color[i] = 0x2A2E38;
        B->view_depth[i] = 0;
        B->view_face[i] = NO_FACE;
    }
    /* floor grid with the X (red) and Z (blue) axes */
    for (i = -5; i <= 5; i++) {
        line3d(nw_vec((float)i, 0, -5), nw_vec((float)i, 0, 5), i ? 0x3C4250 : 0x3355AA, 0);
        line3d(nw_vec(-5, 0, (float)i), nw_vec(5, 0, (float)i), i ? 0x3C4250 : 0xAA3344, 0);
    }
    for (i = 0; i < M->nv; i++) {
        NwVec c = to_camera(M->v[i]);
        B->sz[i] = c.z;
        if (!project(c, &B->sx[i], &B->sy[i])) B->sz[i] = -1;
    }
    for (i = 0; i < M->nf; i++) {
        const NwFace* f = &M->f[i];
        int light = nw_face_light(nw_face_normal(M, i));
        for (k = 1; k + 1 < f->n; k++) {
            int corner[3] = { 0, k, k + 1 };
            NwVec in[3], out[4];
            float iu[3], iv[3], ou[4], ov[4];
            NwScreenVertex s[4];
            int n = 0;
            for (j = 0; j < 3; j++) {
                in[j] = to_camera(M->v[f->v[corner[j]]]);
                iu[j] = f->uv[corner[j]][0] * (NW_TEX - 0.01f);
                iv[j] = f->uv[corner[j]][1] * (NW_TEX - 0.01f);
            }
            for (j = 0; j < 3; j++) {                 /* near clip */
                int q = (j + 1) % 3;
                int ain = in[j].z >= 0.1f, bin = in[q].z >= 0.1f;
                if (ain) { out[n] = in[j]; ou[n] = iu[j]; ov[n] = iv[j]; n++; }
                if (ain != bin) {
                    float a = (0.1f - in[j].z) / (in[q].z - in[j].z);
                    out[n] = nw_add(in[j], nw_mul(nw_sub(in[q], in[j]), a));
                    out[n].z = 0.1f;
                    ou[n] = iu[j] + (iu[q] - iu[j]) * a;
                    ov[n] = iv[j] + (iv[q] - iv[j]) * a;
                    n++;
                }
            }
            for (j = 0; j < n; j++) {
                project(out[j], &s[j].x, &s[j].y);
                s[j].iz = 1.0f / out[j].z;
                s[j].u = ou[j];
                s[j].v = ov[j];
            }
            if (n >= 3) nw_raster(&t, &s[0], &s[1], &s[2], M->tex, light, (uint32_t)i);
            if (n == 4) nw_raster(&t, &s[0], &s[2], &s[3], M->tex, light, (uint32_t)i);
        }
    }
    if (mode == MODE_FACE)                            /* orange tint on selected */
        for (i = 0; i < VW * VH; i++) {
            uint32_t id = B->view_face[i], c = B->view_color[i];
            if (id != NO_FACE && M->f[id].sel)
                B->view_color[i] = ((c >> 1) & 0x7F7F7F) + 0x7F4400;
        }
    if (wire || mode != MODE_PAINT)
        for (i = 0; i < M->nf; i++) {
            const NwFace* f = &M->f[i];
            for (k = 0; k < f->n; k++)
                line3d(M->v[f->v[k]], M->v[f->v[(k + 1) % f->n]],
                       mode == MODE_FACE && f->sel ? 0xFFAA22 : 0x101318, 0);
        }
    if (mode == MODE_VERTEX)
        for (i = 0; i < M->nv; i++) {
            int x = (int)B->sx[i], y = (int)B->sy[i], dx, dy;
            uint32_t c = M->vsel[i] ? 0xFFAA22 : 0xFFFFFF;
            if (B->sz[i] < 0 || x < 3 || y < 3 || x >= VW - 3 || y >= VH - 3) continue;
            /* dim the ones behind the surface */
            if (B->view_depth[y * VW + x] * B->sz[i] > 1.03f && !M->vsel[i]) c = 0x707888;
            for (dy = -3; dy <= 3; dy++)
                for (dx = -3; dx <= 3; dx++)
                    B->view_color[(y + dy) * VW + x + dx] = c;
        }
}

static void draw_texture_panel(void)
{
    int x, y, i, k;
    for (y = 0; y < TS; y++)
        for (x = 0; x < TS; x++)
            B->canvas[(TY + y) * SW + RX + x] = M->tex[(y * NW_TEX / TS) * NW_TEX + x * NW_TEX / TS];
    for (i = 0; i < M->nf; i++) {                     /* UV outline */
        const NwFace* f = &M->f[i];
        uint32_t c = f->sel && mode == MODE_FACE ? 0xFFAA22 : 0x707070;
        if (mode == MODE_PAINT && !wire) continue;
        for (k = 0; k < f->n; k++) {
            int q = (k + 1) % f->n;
            line(RX + (int)(f->uv[k][0] * (TS - 1)), TY + (int)(f->uv[k][1] * (TS - 1)),
                 RX + (int)(f->uv[q][0] * (TS - 1)), TY + (int)(f->uv[q][1] * (TS - 1)),
                 c, RX, TY, TS, TS);
        }
    }
}

static void number(char* out, int v)
{
    char d[12];
    int n = 0, i = 0;
    do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (n) out[i++] = d[--n];
    out[i] = '\0';
}

static void draw_help(void)
{
    static const char* const help[] = {
        "NwEngine - help                                      (H closes)",
        "",
        "Camera   right button drag = orbit, middle drag = pan",
        "         J L = turn, I , = tilt, - = zoom out, = zoom in",
        "         . center on model",
        "Modes    1 vertices   2 faces   3 paint",
        "Select   left click, Shift+click adds, A all / none",
        "Move     drag a selected point/face, or arrows (X, Z) and PgUp/PgDn (Y)",
        "         X Y Z keys lock mouse dragging to one axis",
        "Shape    [ ] scale   R rotate around Y   K rotate around X",
        "         E extrude   B subdivide   C copy   F face from 3-4 points",
        "         Del delete   U or Backspace undo",
        "Paint    paint on the model or on the texture at the right",
        "         [ ] brush size   V pick color   G fill the face under mouse",
        "         T load a PNG/JPG texture   M new UV layout",
        "Files    S save (.obj + .mtl + .png)   O open   N new   Q quit",
        "",
        "In HolyC games:  h = NeLoad(\"ship.obj\");",
        "                 NeDraw(h, x, y, z, yaw, scale);",
    };
    int i;
    rect(VX + 40, 90, 704, 40 + 19 * 20, 0x10131A);
    for (i = 0; i < 19; i++)
        text(VX + 60, 110 + i * 20, help[i], i == 0 ? 0x66DDFF : 0xE0E0E0);
}

static void redraw(void)
{
    int i, x, y;
    char num[12];

    draw_view();
    rect(0, 0, SW, SH, 0x1B1F27);
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++)
            B->canvas[(VY + y) * SW + VX + x] = B->view_color[y * VW + x];

    for (i = 0; i < BUTTONS; i++) {
        int act = buttons[i].act, on = (act >= '1' && act <= '3' && act - '1' == mode) ||
                                       (act == 'w' && wire);
        rect(buttons[i].x, buttons[i].y, buttons[i].w, 20, on ? 0x2C6E8F : 0x323846);
        text(buttons[i].x + 6, buttons[i].y + 6, buttons[i].label, 0xEEEEEE);
    }
    text(380, 12, "NwEngine", 0x66DDFF);
    text(460, 12, filename[0] ? filename : "(not saved)", 0xCCCCCC);
    if (dirty_model) text(468 + 8 * (int)strlen(filename[0] ? filename : "(not saved)"), 12, "*", 0xFFAA22);
    text(VX + 8, VY + 8, "points:", 0x8890A0);
    number(num, M->nv); text(VX + 72, VY + 8, num, 0x8890A0);
    text(VX + 120, VY + 8, "faces:", 0x8890A0);
    number(num, M->nf); text(VX + 176, VY + 8, num, 0x8890A0);

    text(RX, 30, "Texture 256x256", 0x8890A0);
    draw_texture_panel();
    for (i = 0; i < 32; i++) {
        int px = RX + (i % 8) * 40, py = 372 + (i / 8) * 30;
        if (palette[i] == color) rect(px, py, 38, 28, 0xFFFFFF);
        rect(px + 3, py + 3, 32, 22, palette[i]);
    }
    text(RX, 508, "Color", 0xCCCCCC);
    rect(RX + 48, 500, 48, 22, color);
    text(RX + 120, 508, "brush", 0xCCCCCC);
    number(num, brush); text(RX + 168, 508, num, 0xFFFFFF);
    for (i = 0; i < BUTTONS; i++)
        if (buttons[i].x >= RX) {
            rect(buttons[i].x, buttons[i].y, buttons[i].w, 20, 0x323846);
            text(buttons[i].x + 6, buttons[i].y + 6, buttons[i].label, 0xEEEEEE);
        }
    text(8, 704, status, 0x99E699);
    if (show_help) draw_help();
}

/* draw the pointer, show the frame, take the pointer away again */
static void present(int mx, int my)
{
    static const char* const arrow[] = {
        "X", "XX", "X.X", "X..X", "X...X", "X....X", "X.....X", "X......X",
        "X...XXXX", "X..X", "X.X", "XX", "X" };
    int i, j, k = 0;
    for (j = 0; j < 13; j++)
        for (i = 0; arrow[j][i]; i++, k++) {
            int x = mx + i, y = my + j;
            if (x >= SW || y >= SH) continue;
            B->under[k] = B->canvas[y * SW + x];
            B->canvas[y * SW + x] = arrow[j][i] == 'X' ? 0x000000 : 0xFFFFFF;
        }
    fb_blit_scaled(B->canvas, SW, SH);
    for (j = 0, k = 0; j < 13; j++)
        for (i = 0; arrow[j][i]; i++, k++) {
            int x = mx + i, y = my + j;
            if (x < SW && y < SH) B->canvas[y * SW + x] = B->under[k];
        }
}

static void say(const char* a, const char* b)
{
    int n = 0;
    while (*a && n < (int)sizeof(status) - 1) status[n++] = *a++;
    while (b && *b && n < (int)sizeof(status) - 1) status[n++] = *b++;
    status[n] = '\0';
}

/* one line of input on the bottom bar; 0 = cancelled */
static int ask(const char* prompt, char* out, int cap)
{
    int n = 0, x = 8 + 8 * (int)strlen(prompt);
    out[0] = '\0';
    for (;;) {
        int key = keyboard_pollkey();
        if (key == KEY_ESC || key == 27) return 0;
        if (key == KEY_ENTER || key == '\n' || key == '\r') return n > 0;
        if ((key == KEY_BACKSPACE || key == 8 || key == 127) && n) out[--n] = '\0';
        else if (key > 32 && key < 127 && n < cap - 1) { out[n++] = (char)key; out[n] = '\0'; }
        rect(0, 696, SW, 24, 0x0D3040);
        text(8, 704, prompt, 0x66DDFF);
        text(x, 704, out, 0xFFFFFF);
        text(x + 8 * n, 704, "_", 0xFFFFFF);
        fb_blit_scaled(B->canvas, SW, SH);
        sleep(15);
    }
}

/* ---------------------------------------------------------------- history */

static void copy_model(NwModel* to, const NwModel* from)
{
    memcpy(to, from, sizeof(NwModel));
}

static void snapshot(void)
{
    int i;
    if (undo_count == UNDO) {
        NwModel* oldest = undo_stack[0];
        for (i = 0; i < UNDO - 1; i++) undo_stack[i] = undo_stack[i + 1];
        undo_stack[UNDO - 1] = oldest;
        undo_count--;
    }
    if (!undo_stack[undo_count]) undo_stack[undo_count] = nw_model_new();
    if (undo_stack[undo_count]) copy_model(undo_stack[undo_count++], M);
    dirty_model = 1;
    quit_armed = 0;
}

static void undo(void)
{
    if (!undo_count) { say("Nothing to undo", 0); return; }
    copy_model(M, undo_stack[--undo_count]);
    say("Undone", 0);
}

/* ---------------------------------------------------------------- editing */

/* vertices that a transform acts on */
static int affected(uint8_t* mark)
{
    int i, k, n = 0;
    for (i = 0; i < M->nv; i++) mark[i] = mode == MODE_VERTEX ? M->vsel[i] : 0;
    if (mode == MODE_FACE)
        for (i = 0; i < M->nf; i++)
            if (M->f[i].sel)
                for (k = 0; k < M->f[i].n; k++) mark[M->f[i].v[k]] = 1;
    for (i = 0; i < M->nv; i++) n += mark[i];
    return n;
}

static uint8_t marks[NW_MAXV];

static void move_selection(NwVec d)
{
    int i;
    for (i = 0; i < M->nv; i++)
        if (marks[i]) M->v[i] = nw_add(M->v[i], d);
}

static void transform(float factor, int axis, float angle)
{
    NwVec c = nw_vec(0, 0, 0);
    float s = nw_sin(angle), co = nw_cos(angle);
    int i, n = affected(marks);

    if (!n) { say("Select something first (mode 1 or 2)", 0); return; }
    snapshot();
    for (i = 0; i < M->nv; i++) if (marks[i]) c = nw_add(c, M->v[i]);
    c = nw_mul(c, 1.0f / n);
    for (i = 0; i < M->nv; i++) {
        NwVec p, q;
        if (!marks[i]) continue;
        p = q = nw_mul(nw_sub(M->v[i], c), factor);
        if (axis == 1) { q.x = p.x * co + p.z * s; q.z = p.z * co - p.x * s; }
        if (axis == 0) { q.y = p.y * co - p.z * s; q.z = p.z * co + p.y * s; }
        M->v[i] = nw_add(c, q);
    }
}

static void select_none(void)
{
    int i;
    for (i = 0; i < M->nv; i++) M->vsel[i] = 0;
    for (i = 0; i < M->nf; i++) M->f[i].sel = 0;
}

/* drop vertices no face uses */
static void compact_vertices(void)
{
    static uint16_t map[NW_MAXV];
    int i, k, n = 0;
    for (i = 0; i < M->nv; i++) marks[i] = 0;
    for (i = 0; i < M->nf; i++)
        for (k = 0; k < M->f[i].n; k++) marks[M->f[i].v[k]] = 1;
    for (i = 0; i < M->nv; i++)
        if (marks[i]) { map[i] = (uint16_t)n; M->v[n] = M->v[i]; M->vsel[n] = M->vsel[i]; n++; }
    for (i = 0; i < M->nf; i++)
        for (k = 0; k < M->f[i].n; k++) M->f[i].v[k] = map[M->f[i].v[k]];
    M->nv = n;
}

static void after_topology(void)
{
    if (!nw_unwrap(M)) say("Too many faces for unique UVs: texture kept as it is", 0);
}

static void delete_selection(void)
{
    int i, k, n = 0;
    snapshot();
    for (i = 0; i < M->nf; i++) {
        int gone = mode == MODE_FACE && M->f[i].sel;
        if (mode == MODE_VERTEX)
            for (k = 0; k < M->f[i].n; k++) gone |= M->vsel[M->f[i].v[k]];
        if (!gone) M->f[n++] = M->f[i];
    }
    M->nf = n;
    compact_vertices();
    select_none();
}

static int new_vertex(NwVec p)
{
    M->v[M->nv] = p;
    M->vsel[M->nv] = 0;
    return M->nv++;
}

/* copy of the selected faces on their own vertices; returns the count */
static int duplicate_selected(uint16_t* map)
{
    int i, k, n = 0;
    for (i = 0; i < M->nv; i++) map[i] = 0xFFFF;
    for (i = 0; i < M->nf; i++) {
        if (!M->f[i].sel) continue;
        n++;
        for (k = 0; k < M->f[i].n; k++) {
            int v = M->f[i].v[k];
            if (map[v] == 0xFFFF) {
                if (M->nv >= NW_MAXV) return 0;
                map[v] = (uint16_t)new_vertex(M->v[v]);
            }
        }
    }
    return n;
}

static int selected_faces(void)
{
    int i, n = 0;
    for (i = 0; i < M->nf; i++) n += M->f[i].sel;
    return n;
}

static void extrude(void)
{
    static uint16_t map[NW_MAXV];
    static uint8_t border[NW_MAXF];       /* bit k: edge k has no selected neighbour */
    NwVec normal = nw_vec(0, 0, 0);
    int i, j, k, m, faces = M->nf, sides = 0, old_nv;

    if (mode != MODE_FACE || !selected_faces()) { say("Extrude: select faces (mode 2)", 0); return; }
    for (i = 0; i < faces; i++) {
        border[i] = 0;
        if (!M->f[i].sel) continue;
        normal = nw_add(normal, nw_face_normal(M, i));
        for (k = 0; k < M->f[i].n; k++) {
            int a = M->f[i].v[k], b = M->f[i].v[(k + 1) % M->f[i].n], shared = 0;
            for (j = 0; j < faces && !shared; j++) {
                if (j == i || !M->f[j].sel) continue;
                for (m = 0; m < M->f[j].n; m++) {
                    int c = M->f[j].v[m], d = M->f[j].v[(m + 1) % M->f[j].n];
                    if ((c == a && d == b) || (c == b && d == a)) shared = 1;
                }
            }
            if (!shared) { border[i] |= (uint8_t)(1 << k); sides++; }
        }
    }
    if (faces + sides > NW_MAXF || M->nv * 2 > NW_MAXV) { say("Model is full", 0); return; }
    snapshot();
    old_nv = M->nv;
    if (!duplicate_selected(map)) { M->nv = old_nv; return; }
    normal = nw_norm(normal);
    for (i = old_nv; i < M->nv; i++) M->v[i] = nw_add(M->v[i], nw_mul(normal, 0.5f));
    for (i = 0; i < faces; i++) {
        NwFace old = M->f[i];
        if (!old.sel) continue;
        for (k = 0; k < old.n; k++) {
            int q = (k + 1) % old.n;
            NwFace* s;
            if (!(border[i] & (1 << k))) continue;
            s = &M->f[M->nf++];
            s->n = 4; s->sel = 0;
            s->v[0] = old.v[k]; s->v[1] = old.v[q];
            s->v[2] = map[old.v[q]]; s->v[3] = map[old.v[k]];
            for (m = 0; m < 4; m++) {
                int from = (m == 0 || m == 3) ? k : q;
                s->uv[m][0] = old.uv[from][0];
                s->uv[m][1] = old.uv[from][1];
            }
        }
        for (k = 0; k < old.n; k++) M->f[i].v[k] = map[old.v[k]];
    }
    compact_vertices();
    after_topology();
    say("Extruded: drag or use arrows / PgUp / PgDn to shape it", 0);
}

static void copy_faces(void)
{
    static uint16_t map[NW_MAXV];
    int i, k, faces = M->nf, n = selected_faces(), old_nv;

    if (mode != MODE_FACE || !n) { say("Copy: select faces (mode 2)", 0); return; }
    if (faces + n > NW_MAXF || M->nv * 2 > NW_MAXV) { say("Model is full", 0); return; }
    snapshot();
    old_nv = M->nv;
    if (!duplicate_selected(map)) { M->nv = old_nv; return; }
    for (i = old_nv; i < M->nv; i++) M->v[i] = nw_add(M->v[i], nw_vec(0.5f, 0.5f, 0.5f));
    for (i = 0; i < faces; i++) {
        NwFace f = M->f[i];
        if (!f.sel) continue;
        M->f[i].sel = 0;
        for (k = 0; k < f.n; k++) f.v[k] = map[f.v[k]];
        M->f[M->nf++] = f;
    }
    after_topology();
}

typedef struct { uint16_t a, b, mid; } Edge;

static int midpoint(Edge* e, int* count, int a, int b)
{
    int i, m;
    for (i = 0; i < *count; i++)
        if ((e[i].a == a && e[i].b == b) || (e[i].a == b && e[i].b == a)) return e[i].mid;
    m = new_vertex(nw_mul(nw_add(M->v[a], M->v[b]), 0.5f));
    e[*count].a = (uint16_t)a; e[*count].b = (uint16_t)b; e[*count].mid = (uint16_t)m;
    (*count)++;
    return m;
}

static void set_corner(NwFace* f, int k, int v, float u, float w)
{
    f->v[k] = (uint16_t)v;
    f->uv[k][0] = u;
    f->uv[k][1] = w;
}

static void subdivide(void)
{
    static Edge edges[NW_MAXF * 4];
    int i, k, count = 0, faces = M->nf, n = selected_faces();

    if (mode != MODE_FACE || !n) { say("Subdivide: select faces (mode 2)", 0); return; }
    if (faces + 3 * n > NW_MAXF || M->nv + 5 * n > NW_MAXV) { say("Model is full", 0); return; }
    snapshot();
    for (i = 0; i < faces; i++) {
        NwFace o = M->f[i];
        int mid[4], c = 0;
        float mu[4][2], cu = 0, cv = 0;
        if (!o.sel) continue;
        for (k = 0; k < o.n; k++) {
            int q = (k + 1) % o.n;
            mid[k] = midpoint(edges, &count, o.v[k], o.v[q]);
            mu[k][0] = (o.uv[k][0] + o.uv[q][0]) * 0.5f;
            mu[k][1] = (o.uv[k][1] + o.uv[q][1]) * 0.5f;
            cu += o.uv[k][0] / o.n;
            cv += o.uv[k][1] / o.n;
        }
        if (o.n == 4) {
            NwVec p = nw_add(nw_add(M->v[o.v[0]], M->v[o.v[1]]),
                             nw_add(M->v[o.v[2]], M->v[o.v[3]]));
            c = new_vertex(nw_mul(p, 0.25f));
        }
        for (k = 0; k < 4; k++) {
            NwFace f;
            int p = o.n == 4 ? (k + 3) % 4 : (k + 2) % 3;
            f.sel = 1;
            f.v[3] = 0;
            f.uv[3][0] = f.uv[3][1] = 0;
            if (o.n == 4) {
                f.n = 4;
                set_corner(&f, 0, o.v[k], o.uv[k][0], o.uv[k][1]);
                set_corner(&f, 1, mid[k], mu[k][0], mu[k][1]);
                set_corner(&f, 2, c, cu, cv);
                set_corner(&f, 3, mid[p], mu[p][0], mu[p][1]);
            } else if (k < 3) {
                f.n = 3;
                set_corner(&f, 0, o.v[k], o.uv[k][0], o.uv[k][1]);
                set_corner(&f, 1, mid[k], mu[k][0], mu[k][1]);
                set_corner(&f, 2, mid[p], mu[p][0], mu[p][1]);
            } else {
                f.n = 3;
                set_corner(&f, 0, mid[0], mu[0][0], mu[0][1]);
                set_corner(&f, 1, mid[1], mu[1][0], mu[1][1]);
                set_corner(&f, 2, mid[2], mu[2][0], mu[2][1]);
            }
            if (k == 0) M->f[i] = f;
            else M->f[M->nf++] = f;
        }
    }
    after_topology();
}

/* connect 3 or 4 selected points, front side towards the camera */
static void make_face(void)
{
    int id[4], n = 0, i, k;
    float x[4], y[4], angle[4], cx = 0, cy = 0;
    NwFace* f;

    for (i = 0; i < M->nv; i++)
        if (M->vsel[i]) { if (n == 4) { n = 5; break; } id[n++] = i; }
    if (mode != MODE_VERTEX || n < 3 || n > 4 || M->nf >= NW_MAXF) {
        say("New face: select 3 or 4 points (mode 1, Shift+click)", 0);
        return;
    }
    camera_update();
    for (k = 0; k < n; k++) {
        NwVec c = to_camera(M->v[id[k]]);
        if (!project(c, &x[k], &y[k])) return;
        cx += x[k] / n;
        cy += y[k] / n;
    }
    for (k = 0; k < n; k++) {                     /* pseudo angle, y upwards */
        float dx = x[k] - cx, dy = cy - y[k];
        float s = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        float p = s > 0 ? dx / s : 0;
        angle[k] = dy < 0 ? 3 + p : 1 - p;
    }
    for (i = 0; i < n; i++)
        for (k = i + 1; k < n; k++)
            if (angle[k] < angle[i]) {
                float t = angle[i]; int v = id[i];
                angle[i] = angle[k]; angle[k] = t;
                id[i] = id[k]; id[k] = v;
            }
    snapshot();
    f = &M->f[M->nf++];
    f->n = (uint8_t)n;
    f->sel = 1;
    f->v[3] = 0;
    for (k = 0; k < 4; k++) {
        if (k < n) f->v[k] = (uint16_t)id[k];
        f->uv[k][0] = (k == 1 || k == 2) ? 0.9f : 0.1f;
        f->uv[k][1] = k < 2 ? 0.9f : 0.1f;
    }
    after_topology();
}

static void add_shape(int kind)
{
    snapshot();
    if (!nw_add_primitive(M, kind)) { say("Model is full", 0); return; }
    after_topology();
    if (mode == MODE_PAINT) mode = MODE_FACE;
    say("Added. It is selected: move it with the arrows or drag it", 0);
}

/* ---------------------------------------------------------------- painting */

static void dab_texture(float u, float v, float radius)
{
    int x, y, cx = (int)(u * NW_TEX), cy = (int)(v * NW_TEX), r = (int)radius + 1;
    for (y = cy - r; y <= cy + r; y++)
        for (x = cx - r; x <= cx + r; x++) {
            float dx = x + 0.5f - u * NW_TEX, dy = y + 0.5f - v * NW_TEX;
            if (x >= 0 && y >= 0 && x < NW_TEX && y < NW_TEX &&
                (dx * dx + dy * dy <= radius * radius || (x == cx && y == cy)))
                M->tex[y * NW_TEX + x] = color;
        }
}

/* How far (in barycentric units) a texel may lie outside a UV triangle: one
   texel, which is the free border nw_unwrap leaves around every face. */
static void margins(const float* u, const float* v, float area, float* m)
{
    float twice = area < 0 ? -area : area;
    int k;
    for (k = 0; k < 3; k++) {
        float du = u[(k + 2) % 3] - u[(k + 1) % 3], dv = v[(k + 2) % 3] - v[(k + 1) % 3];
        m[k] = -0.9f * nw_sqrt(du * du + dv * dv) / twice;
    }
}

/* A ball-shaped brush in model space: seamless across neighbouring faces. */
static void dab_model(int vx, int vy)
{
    uint32_t hit;
    float z, radius;
    NwVec p, hn;
    int i, k;

    if (vx < 0 || vy < 0 || vx >= VW || vy >= VH) return;
    hit = B->view_face[vy * VW + vx];
    if (hit == NO_FACE) return;
    z = 1.0f / B->view_depth[vy * VW + vx];
    p = nw_add(cam_pos, nw_add(nw_mul(cam_f, z),
               nw_add(nw_mul(cam_r, (vx + 0.5f - VW * 0.5f) * z / focal),
                      nw_mul(cam_u, (VH * 0.5f - vy - 0.5f) * z / focal))));
    radius = brush * z / focal;
    hn = nw_face_normal(M, (int)hit);

    for (i = 0; i < M->nf; i++) {
        const NwFace* f = &M->f[i];
        if (i != (int)hit && nw_dot(nw_face_normal(M, i), hn) < -0.3f) continue;
        for (k = 1; k + 1 < f->n; k++) {
            int c[3] = { 0, k, k + 1 }, j, x, y, x0, x1, y0, y1;
            NwVec w[3];
            float u[3], v[3], area, lo, hi, out[3];
            int skip = 0;
            for (j = 0; j < 3; j++) {
                w[j] = M->v[f->v[c[j]]];
                u[j] = f->uv[c[j]][0] * NW_TEX;
                v[j] = f->uv[c[j]][1] * NW_TEX;
            }
            for (j = 0; j < 3 && !skip; j++) {        /* bounding box test */
                float a = j == 0 ? w[0].x : j == 1 ? w[0].y : w[0].z;
                float b = j == 0 ? w[1].x : j == 1 ? w[1].y : w[1].z;
                float d = j == 0 ? w[2].x : j == 1 ? w[2].y : w[2].z;
                float q = j == 0 ? p.x : j == 1 ? p.y : p.z;
                lo = a < b ? a : b; if (d < lo) lo = d;
                hi = a > b ? a : b; if (d > hi) hi = d;
                skip = q < lo - radius || q > hi + radius;
            }
            area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
            if (skip || (area > -0.01f && area < 0.01f)) continue;
            margins(u, v, area, out);
            x0 = x1 = (int)u[0]; y0 = y1 = (int)v[0];
            for (j = 1; j < 3; j++) {
                if ((int)u[j] < x0) x0 = (int)u[j];
                if ((int)u[j] > x1) x1 = (int)u[j];
                if ((int)v[j] < y0) y0 = (int)v[j];
                if ((int)v[j] > y1) y1 = (int)v[j];
            }
            for (y = y0 - 1; y <= y1 + 1; y++)
                for (x = x0 - 1; x <= x1 + 1; x++) {
                    float px = x + 0.5f, py = y + 0.5f, wa, wb, wc;
                    NwVec d;
                    if (x < 0 || y < 0 || x >= NW_TEX || y >= NW_TEX) continue;
                    wb = ((px - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (py - v[0])) / area;
                    wc = ((u[1] - u[0]) * (py - v[0]) - (px - u[0]) * (v[1] - v[0])) / area;
                    wa = 1 - wb - wc;
                    if (wa < out[0] || wb < out[1] || wc < out[2]) continue;
                    d = nw_add(nw_mul(w[0], wa), nw_add(nw_mul(w[1], wb), nw_mul(w[2], wc)));
                    d = nw_sub(d, p);
                    if (nw_dot(d, d) <= radius * radius) M->tex[y * NW_TEX + x] = color;
                }
        }
    }
}

static void fill_face(int face)
{
    const NwFace* f;
    int k, x, y;
    if (face < 0 || face >= M->nf) return;
    f = &M->f[face];
    for (k = 1; k + 1 < f->n; k++) {
        int c[3] = { 0, k, k + 1 }, j;
        float u[3], v[3], area, out[3];
        for (j = 0; j < 3; j++) { u[j] = f->uv[c[j]][0] * NW_TEX; v[j] = f->uv[c[j]][1] * NW_TEX; }
        area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]);
        if (area > -0.01f && area < 0.01f) continue;
        margins(u, v, area, out);
        for (y = 0; y < NW_TEX; y++)
            for (x = 0; x < NW_TEX; x++) {
                float px = x + 0.5f, py = y + 0.5f;
                float wb = ((px - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (py - v[0])) / area;
                float wc = ((u[1] - u[0]) * (py - v[0]) - (px - u[0]) * (v[1] - v[0])) / area;
                if (1 - wb - wc >= out[0] && wb >= out[1] && wc >= out[2]) M->tex[y * NW_TEX + x] = color;
            }
    }
}

/* ---------------------------------------------------------------- input */

static void click_select(int vx, int vy, int add)
{
    int i, best = -1;
    if (mode == MODE_VERTEX) {
        float score = 1e30f;
        for (i = 0; i < M->nv; i++) {
            float dx = B->sx[i] - vx, dy = B->sy[i] - vy;
            if (B->sz[i] < 0 || dx * dx + dy * dy > 100) continue;
            if (dx * dx + dy * dy + B->sz[i] * 0.01f < score) {
                score = dx * dx + dy * dy + B->sz[i] * 0.01f;
                best = i;
            }
        }
        if (best >= 0 && M->vsel[best]) { if (add) M->vsel[best] = 0; return; }
        if (!add) select_none();
        if (best >= 0) M->vsel[best] = 1;
    } else {
        uint32_t id = B->view_face[vy * VW + vx];
        if (id != NO_FACE && M->f[id].sel) { if (add) M->f[id].sel = 0; return; }
        if (!add) select_none();
        if (id != NO_FACE) M->f[id].sel = 1;
    }
}

static int hit_selected(int vx, int vy)
{
    int i;
    if (mode == MODE_VERTEX) {
        for (i = 0; i < M->nv; i++) {
            float dx = B->sx[i] - vx, dy = B->sy[i] - vy;
            if (M->vsel[i] && B->sz[i] > 0 && dx * dx + dy * dy <= 100) return 1;
        }
        return 0;
    }
    return B->view_face[vy * VW + vx] != NO_FACE && M->f[B->view_face[vy * VW + vx]].sel;
}

static int save_model(void)
{
    char name[96];
    int n;
    if (!filename[0]) {
        if (!ask("Save as (name or path, .obj is added): ", name, sizeof(name) - 8)) return 0;
        n = (int)strlen(name);
        if (n < 4 || strcmp(name + n - 4, ".obj") != 0) {
            const char* ext = ".obj";
            while (*ext) name[n++] = *ext++;
            name[n] = '\0';
        }
        memcpy(filename, name, (unsigned)n + 1);
    }
    say("Saving...", 0);
    if (!nw_save_obj(M, filename)) {
        say("Save failed (name too long or disk full): ", filename);
        filename[0] = '\0';
        return 0;
    }
    dirty_model = 0;
    say("Saved .obj, .mtl and .png: ", filename);
    return 1;
}

static int open_model(const char* name)
{
    NwModel* tmp = nw_model_new();
    int ok = tmp && nw_load_obj(tmp, name);
    if (ok) {
        unsigned n = strlen(name);
        if (M->nf) snapshot();
        copy_model(M, tmp);
        if (n >= sizeof(filename)) n = sizeof(filename) - 1;
        memcpy(filename, name, n);
        filename[n] = '\0';
        dirty_model = 0;
        center_view();
        say("Opened ", filename);
    } else {
        say("Cannot open ", name);
    }
    nw_model_delete(tmp);
    return ok;
}

/* returns 0 to leave the editor */
static int command(int key, int mx, int my)
{
    char name[96];
    NwVec d = nw_vec(0, 0, 0);
    int vx = mx - VX, vy = my - VY;
    float step = dist * 0.02f;

    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (key != 'q' && key != KEY_ESC && key != 27) quit_armed = 0;

    if (key == 'q' || key == KEY_ESC || key == 27) {
        if (show_help) { show_help = 0; return 1; }
        if (!dirty_model || quit_armed) return 0;
        quit_armed = 1;
        say("Not saved! Press Q again to quit, or S to save", 0);
    }
    else if (key == 'h') show_help = !show_help;
    else if (key >= '1' && key <= '3') { mode = key - '1'; select_none(); }
    else if (key == 'w') wire = !wire;
    else if (key == 'j') yaw -= 0.12f;
    else if (key == 'l') yaw += 0.12f;
    else if (key == 'i') pitch += 0.12f;
    else if (key == ',') pitch -= 0.12f;
    else if (key == '-') dist *= 1.15f;
    else if (key == '=' || key == '+') dist /= 1.15f;
    else if (key == '.') center_view();
    else if (key == 'u' || key == KEY_BACKSPACE || key == 8) undo();
    else if (key == 's') save_model();
    else if (key == 'o') {
        if (ask("Open .obj file: ", name, sizeof(name))) open_model(name);
    }
    else if (key == 'n') {
        snapshot();
        nw_model_clear(M);
        nw_add_primitive(M, NW_PRIM_CUBE);
        nw_unwrap(M);
        select_none();
        filename[0] = '\0';
        center_view();
        say("New model (U brings the old one back)", 0);
    }
    else if (key == 't') {
        if (ask("Texture file (PNG/JPG): ", name, sizeof(name))) {
            snapshot();
            say(nw_load_texture(M, name) ? "Texture loaded: " : "Cannot load ", name);
        }
    }
    else if (key == 'm') { snapshot(); after_topology(); }
    else if (key == 'a') {
        int i, any = 0;
        for (i = 0; i < M->nv; i++) any |= M->vsel[i];
        any |= selected_faces() != 0;
        select_none();
        if (!any) {
            if (mode == MODE_PAINT) mode = MODE_FACE;
            for (i = 0; i < M->nv; i++) M->vsel[i] = mode == MODE_VERTEX;
            for (i = 0; i < M->nf; i++) M->f[i].sel = mode == MODE_FACE;
        }
    }
    else if (key == ACT_CUBE)     add_shape(NW_PRIM_CUBE);
    else if (key == ACT_PLANE)    add_shape(NW_PRIM_PLANE);
    else if (key == ACT_PYRAMID)  add_shape(NW_PRIM_PYRAMID);
    else if (key == ACT_SPHERE)   add_shape(NW_PRIM_SPHERE);
    else if (key == ACT_CYLINDER) add_shape(NW_PRIM_CYLINDER);
    else if (key == 'e') extrude();
    else if (key == 'b') subdivide();
    else if (key == 'c') copy_faces();
    else if (key == 'f') make_face();
    else if (key == KEY_DELETE || key == 'd') {
        if (mode != MODE_PAINT) delete_selection();
    }
    else if (key == '[' || key == ']') {
        if (mode == MODE_PAINT) {
            brush += key == ']' ? 3 : -3;
            if (brush < 1) brush = 1;
            if (brush > 61) brush = 61;
        } else transform(key == ']' ? 1.1f : 1.0f / 1.1f, -1, 0);
    }
    else if (key == ACT_BRUSH_LESS) brush = brush > 3 ? brush - 3 : 1;
    else if (key == ACT_BRUSH_MORE) brush = brush < 58 ? brush + 3 : 61;
    else if (key == 'r') transform(1.0f, 1, 0.2617994f);
    else if (key == 'k') transform(1.0f, 0, 0.2617994f);
    else if (key == 'g' || key == ACT_FILL) {
        /* the face under the pointer, or the selected ones */
        int i;
        snapshot();
        if (selected_faces() && mode == MODE_FACE) {
            for (i = 0; i < M->nf; i++) if (M->f[i].sel) fill_face(i);
        } else if (vx >= 0 && vy >= 0 && vx < VW && vy < VH &&
                   B->view_face[vy * VW + vx] != NO_FACE) {
            fill_face((int)B->view_face[vy * VW + vx]);
        } else say("Fill: point at a face and press G", 0);
    }
    else if (key == 'v') {
        if (vx >= 0 && vy >= 0 && vx < VW && vy < VH && B->view_face[vy * VW + vx] != NO_FACE) {
            /* read the texture itself, not the shaded picture */
            uint32_t shaded = B->view_color[vy * VW + vx];
            int light = nw_face_light(nw_face_normal(M, (int)B->view_face[vy * VW + vx]));
            uint32_t r = (((shaded >> 16) & 255) << 8) / light;
            uint32_t g = (((shaded >> 8) & 255) << 8) / light;
            uint32_t b = ((shaded & 255) << 8) / light;
            int i, best = 1000000, pick = -1;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            color = (r << 16) | (g << 8) | b;
            for (i = 0; i < 32; i++) {       /* snap to a palette colour if close */
                int dr = (int)r - (int)((palette[i] >> 16) & 255);
                int dg = (int)g - (int)((palette[i] >> 8) & 255);
                int db = (int)b - (int)(palette[i] & 255);
                int q = dr * dr + dg * dg + db * db;
                if (q < best) { best = q; pick = i; }
            }
            if (best < 40) color = palette[pick];
        } else if (mx >= RX && mx < RX + TS && my >= TY && my < TY + TS) {
            color = M->tex[((my - TY) * NW_TEX / TS) * NW_TEX + (mx - RX) * NW_TEX / TS];
        } else say("Pick: point at the model or texture and press V", 0);
    }
    else {
        if (key == KEY_LEFT)  d.x = -step;
        if (key == KEY_RIGHT) d.x = step;
        if (key == KEY_UP)    d.z = -step;
        if (key == KEY_DOWN)  d.z = step;
        if (key == KEY_PAGE_UP)   d.y = step;
        if (key == KEY_PAGE_DOWN) d.y = -step;
        if (nw_dot(d, d) > 0) {
            if (affected(marks)) { snapshot(); move_selection(d); }
            else {                           /* nothing selected: orbit */
                if (key == KEY_LEFT) yaw -= 0.12f;
                if (key == KEY_RIGHT) yaw += 0.12f;
                if (key == KEY_UP) pitch += 0.12f;
                if (key == KEY_DOWN) pitch -= 0.12f;
            }
        }
    }
    return 1;
}

static void editor(const char* start, int screen_w, int screen_h)
{
    int drag = DRAG_NONE, last_x = 0, last_y = 0, shown_x = -1, shown_y = -1;
    int old_buttons = 0, redraw_needed = 1, axis = 0, moved = 0;

    mode = MODE_FACE; wire = 0; brush = 10; color = 0xFF2222;
    dirty_model = 0; quit_armed = 0; show_help = 0; undo_count = 0;
    filename[0] = '\0';
    yaw = 0.6f; pitch = 0.45f;

    if (!start || !open_model(start)) {
        nw_add_primitive(M, NW_PRIM_CUBE);
        nw_unwrap(M);
        select_none();
        if (!start) say("H = help.  Click a face, E to extrude, 3 to paint, S to save", 0);
        else {
            unsigned n = strlen(start);
            if (n < sizeof(filename)) memcpy(filename, start, n + 1);
            say("New file: ", start);
        }
    }
    center_view();

    for (;;) {
        int key = keyboard_pollkey();
        /* the graphics window was closed */
        if (desk_in_task() && (nwengine_take_ctrl_c() || key == 3)) return;
        int mx = mouse_x() * SW / screen_w, my = mouse_y() * SH / screen_h;
        int mb = mouse_buttons(), pressed = mb & ~old_buttons;
        int vx = mx - VX, vy = my - VY;
        int in_view = vx >= 0 && vy >= 0 && vx < VW && vy < VH;
        int shift = keyboard_get_modifiers() & (KEY_MOD_LSHIFT | KEY_MOD_RSHIFT);

        if (nwengine_take_ctrl_c()) break;
        if (key == 'x' || key == 'X') { axis = axis == 1 ? 0 : 1; say(axis ? "Drag locked to X" : "Drag free", 0); redraw_needed = 1; }
        else if (key == 'y' || key == 'Y') { axis = axis == 2 ? 0 : 2; say(axis ? "Drag locked to Y" : "Drag free", 0); redraw_needed = 1; }
        else if (key == 'z' || key == 'Z') { axis = axis == 3 ? 0 : 3; say(axis ? "Drag locked to Z" : "Drag free", 0); redraw_needed = 1; }
        else if (key) {
            if (!command(key, mx, my)) break;
            redraw_needed = 1;
        }

        if (pressed & 1) {
            int i, act = 0;
            for (i = 0; i < BUTTONS; i++)
                if (mx >= buttons[i].x && mx < buttons[i].x + buttons[i].w &&
                    my >= buttons[i].y && my < buttons[i].y + 20) act = buttons[i].act;
            if (act) {
                if (!command(act, mx, my)) break;
            } else if (mx >= RX && my >= 372 && my < 492) {
                int c = (mx - RX) / 40 + (my - 372) / 30 * 8;
                if (c >= 0 && c < 32 && mx < RX + 320) color = palette[c];
            } else if (mx >= RX && mx < RX + TS && my >= TY && my < TY + TS) {
                snapshot();
                drag = DRAG_TEXPAINT;
            } else if (in_view && !show_help) {
                if (mode == MODE_PAINT) { snapshot(); drag = DRAG_PAINT; last_x = mx; last_y = my; }
                else {
                    if (shift || !hit_selected(vx, vy)) click_select(vx, vy, shift);
                    if (!shift && affected(marks)) { drag = DRAG_MOVE; moved = 0; }
                }
            }
            if (drag != DRAG_PAINT) { last_x = mx; last_y = my; }
            redraw_needed = 1;
        }
        if ((pressed & 2) && in_view) { drag = DRAG_ORBIT; last_x = mx; last_y = my; }
        if ((pressed & 4) && in_view) { drag = DRAG_PAN; last_x = mx; last_y = my; }

        if (drag == DRAG_PAINT && (mb & 1)) {
            /* dabs along the whole stroke since the last frame */
            int dx = mx - last_x, dy = my - last_y;
            int len = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            int steps = len / (brush / 2 + 1) + 1, i;
            if (len || (pressed & 1)) {
                if (redraw_needed) redraw();   /* pick buffers must be current */
                for (i = 1; i <= steps; i++)
                    dab_model(last_x + dx * i / steps - VX, last_y + dy * i / steps - VY);
                redraw_needed = 1;
            }
            last_x = mx; last_y = my;
        } else if (drag == DRAG_TEXPAINT && (mb & 1)) {
            if ((pressed & 1) || mx != last_x || my != last_y) {
                if (mx >= RX && mx < RX + TS && my >= TY && my < TY + TS)
                    dab_texture((float)(mx - RX) / TS, (float)(my - TY) / TS, brush * 0.4f);
                redraw_needed = 1;
                last_x = mx; last_y = my;
            }
        } else if ((mx != last_x || my != last_y) &&
                   ((drag == DRAG_ORBIT && (mb & 2)) || (drag == DRAG_PAN && (mb & 4)) ||
                    (drag == DRAG_MOVE && (mb & 1)))) {
            int dx = mx - last_x, dy = my - last_y;
            if (drag == DRAG_ORBIT) {
                yaw -= dx * 0.01f;
                pitch += dy * 0.01f;
            } else {
                float k = dist / focal;
                NwVec d = nw_add(nw_mul(cam_r, dx * k), nw_mul(cam_u, -dy * k));
                if (drag == DRAG_PAN) target = nw_sub(target, d);
                else {
                    if (axis == 1) d.y = d.z = 0;
                    if (axis == 2) d.x = d.z = 0;
                    if (axis == 3) d.x = d.y = 0;
                    if (!moved) { snapshot(); moved = 1; }
                    affected(marks);
                    move_selection(d);
                }
            }
            last_x = mx; last_y = my;
            redraw_needed = 1;
        }
        if (!(mb & 7)) drag = DRAG_NONE;
        old_buttons = mb;

        if (pitch > 1.5f) pitch = 1.5f;
        if (pitch < -1.5f) pitch = -1.5f;
        if (dist < 0.3f) dist = 0.3f;
        if (dist > 2000.0f) dist = 2000.0f;

        if (redraw_needed) redraw();
        if (redraw_needed || mx != shown_x || my != shown_y) {
            present(mx, my);
            shown_x = mx;
            shown_y = my;
            redraw_needed = 0;
        }
        sleep(8);
    }
}

void nwengine_run(const char* path)
{
    const unsigned int pages = (sizeof(Buffers) + 4095u) / 4096u;
    uint64_t phys = 0;
    int screen_w, screen_h, i;

    if (!fb_is_available()) { print_error("NwEngine needs a graphics screen.\n"); return; }
    B = (Buffers*)pmm_alloc_dma32(sizeof(Buffers), 4096, &phys);
    M = nw_model_new();
    if (!B || !M) {
        print_error("NwEngine: not enough memory.\n");
    } else {
        if (desk_in_task()) graphics_begin();   /* a window of its own */
        fb_backbuffer_end();
        fb_set_program_mouse(0);
        screen_w = (int)fb_get_width();
        screen_h = (int)fb_get_height();
        mouse_set_bounds(screen_w, screen_h);
        editor(path && path[0] ? path : 0, screen_w, screen_h);
        fb_set_program_mouse(1);
        if (desk_in_task())
            graphics_end();
        else {
            fb_clear(0x000000);
            clear();
        }
    }
    for (i = 0; i < UNDO; i++) { nw_model_delete(undo_stack[i]); undo_stack[i] = 0; }
    undo_count = 0;
    nw_model_delete(M);
    M = 0;
    if (B) pmm_free_pages((uintptr_t)B, pages);
    B = 0;
    for (i = 0; i < 64 && keyboard_pollkey() != 0; i++) { }
}
