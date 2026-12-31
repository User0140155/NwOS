/*
 * CPU rasterizer used by HolyC (Tri3D, Camera3D, DrawMesh, Show3D ...).
 * Renders at 640x360 and stretches the image to the screen.
 * Colors are 0xRRGGBB; adding 0x1000000 gives a speckled surface (foliage),
 * adding 0x2000000 switches the sun shading off.
 */
#include <stdint.h>
#include "gfx3d.h"
#include "engine/nw3d.h"

#define G3D_W        640
#define G3D_H        360
#define G3D_MAX_TRI  8192
/* Horizontal field of view is adjustable from 60 to 120 degrees. */
#define G3D_NEAR     4.0f
#define G3D_SPECKLE  0x1000000u
#define G3D_FLAT     0x2000000u /* keep the colour as given, no sun shading */

extern void fb_blit_scaled(const uint32_t* src, int w, int h);

typedef struct { float x, y, z; } V3;
typedef struct { V3 p[3]; uint32_t color; } Tri;   /* color already shaded */

static uint32_t g3d_color[G3D_W * G3D_H];
static float    g3d_depth[G3D_W * G3D_H];          /* 1/z, larger = closer */
static Tri      g3d_mesh[G3D_MAX_TRI];
static int      g3d_mesh_count;
static int      g3d_recording;

static V3 cam_pos;
static V3 cam_r = { 0, -1, 0 }, cam_u = { 0, 0, 1 }, cam_f = { 1, 0, 0 };
static float g3d_focal = 330.0f;

static float g3d_sin(int deg)
{
    float x, x2;
    deg %= 360;
    if (deg < 0) deg += 360;
    if (deg > 180) return -g3d_sin(deg - 180);
    if (deg > 90) deg = 180 - deg;
    x = (float)deg * 0.01745329252f;
    x2 = x * x;
    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f *
               (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}

static float g3d_cos(int deg) { return g3d_sin(deg % 360 + 90); }

void g3d_set_fov(int degrees)
{
    float half_sin, half_cos;

    if (degrees < 60) degrees = 60;
    if (degrees > 120) degrees = 120;

    half_sin = g3d_sin(degrees / 2);
    half_cos = g3d_cos(degrees / 2);
    if (half_sin < 0.01f)
        half_sin = 0.01f;
    g3d_focal = (G3D_W * 0.5f) * half_cos / half_sin;
}

static float g3d_inv_sqrt(float v)
{
    union { float f; uint32_t i; } u;
    float h = 0.5f * v;
    u.f = v;
    u.i = 0x5f3759dfu - (u.i >> 1);
    u.f *= 1.5f - h * u.f * u.f;
    u.f *= 1.5f - h * u.f * u.f;
    return u.f;
}

/* One fixed sun: the more a face points at it, the brighter it is. */
static uint32_t g3d_shade(const V3* p, uint32_t color)
{
    float ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, az = p[1].z - p[0].z;
    float bx = p[2].x - p[0].x, by = p[2].y - p[0].y, bz = p[2].z - p[0].z;
    float nx = ay * bz - az * by;
    float ny = az * bx - ax * bz;
    float nz = ax * by - ay * bx;
    float len = nx * nx + ny * ny + nz * nz;
    float d, k;
    uint32_t r, g, b;

    if (color & G3D_FLAT) return color & ~G3D_FLAT;
    if (len <= 0.0f) return color;
    if (nz < 0.0f) { nx = -nx; ny = -ny; nz = -nz; }   /* two sided */
    d = (nx * -0.50f + ny * 0.33f + nz * 0.80f) * g3d_inv_sqrt(len);
    if (d < 0.0f) d = 0.0f;
    k = 0.42f + 0.72f * d;
    r = (uint32_t)(((color >> 16) & 255) * k);
    g = (uint32_t)(((color >> 8) & 255) * k);
    b = (uint32_t)((color & 255) * k);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (color & G3D_SPECKLE) | (r << 16) | (g << 8) | b;
}

/* Screen triangle: x, y in pixels, z holds 1/depth. */
static void g3d_raster(V3 a, V3 b, V3 c, uint32_t color)
{
    V3 t;
    float area, dzdx, dzdy, miny, maxy;
    int y, y0, y1;
    int speckle = (color & G3D_SPECKLE) != 0;
    uint32_t rgb = color & 0xFFFFFF;
    uint32_t dark = (rgb >> 1) & 0x7F7F7F;

    if (b.y < a.y) { t = a; a = b; b = t; }
    if (c.y < a.y) { t = a; a = c; c = t; }
    if (c.y < b.y) { t = b; b = c; c = t; }

    area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (area > -0.0001f && area < 0.0001f) return;
    dzdx = ((b.z - a.z) * (c.y - a.y) - (c.z - a.z) * (b.y - a.y)) / area;
    dzdy = ((c.z - a.z) * (b.x - a.x) - (b.z - a.z) * (c.x - a.x)) / area;

    miny = a.y;
    maxy = c.y;
    if (maxy < 0.0f || miny >= (float)G3D_H) return;
    y0 = miny <= 0.0f ? 0 : (int)(miny + 0.5f);
    y1 = maxy >= (float)G3D_H ? G3D_H : (int)(maxy + 0.5f);

    for (y = y0; y < y1; y++) {
        float py = (float)y + 0.5f;
        float xl = a.x + (c.x - a.x) * (py - a.y) / (c.y - a.y);
        float xr, z, s;
        int x, x0, x1;
        uint32_t* out;
        float* depth;

        if (py < b.y)
            xr = a.x + (b.x - a.x) * (py - a.y) / (b.y - a.y);
        else if (c.y > b.y)
            xr = b.x + (c.x - b.x) * (py - b.y) / (c.y - b.y);
        else
            xr = b.x;
        if (xr < xl) { s = xl; xl = xr; xr = s; }
        if (xr <= 0.0f || xl >= (float)G3D_W) continue;
        x0 = xl <= 0.0f ? 0 : (int)(xl + 0.5f);
        x1 = xr >= (float)G3D_W ? G3D_W : (int)(xr + 0.5f);

        z = a.z + dzdx * ((float)x0 + 0.5f - a.x) + dzdy * (py - a.y);
        out = g3d_color + y * G3D_W;
        depth = g3d_depth + y * G3D_W;
        for (x = x0; x < x1; x++, z += dzdx) {
            if (z <= depth[x]) continue;
            depth[x] = z;
            if (speckle && (((uint32_t)x * 7u + (uint32_t)y * 13u) % 11u) < 4u)
                out[x] = dark;
            else
                out[x] = rgb;
        }
    }
}

static V3 g3d_to_camera(V3 p)
{
    V3 d, o;
    d.x = p.x - cam_pos.x;
    d.y = p.y - cam_pos.y;
    d.z = p.z - cam_pos.z;
    o.x = d.x * cam_r.x + d.y * cam_r.y + d.z * cam_r.z;
    o.y = d.x * cam_u.x + d.y * cam_u.y + d.z * cam_u.z;
    o.z = d.x * cam_f.x + d.y * cam_f.y + d.z * cam_f.z;
    return o;
}

static V3 g3d_project(V3 p)
{
    V3 o;
    float iz = 1.0f / p.z;
    o.x = G3D_W * 0.5f + p.x * g3d_focal * iz;
    o.y = G3D_H * 0.5f - p.y * g3d_focal * iz;
    o.z = iz;
    return o;
}

static void g3d_draw_world(const V3* world, uint32_t color)
{
    V3 v[3], clip[4];
    int i, n = 0;

    for (i = 0; i < 3; i++) v[i] = g3d_to_camera(world[i]);

    /* quick reject: whole triangle beyond one side of the view */
    if (v[0].x > v[0].z && v[1].x > v[1].z && v[2].x > v[2].z) return;
    if (-v[0].x > v[0].z && -v[1].x > v[1].z && -v[2].x > v[2].z) return;

    /* clip against the near plane */
    for (i = 0; i < 3; i++) {
        V3 a = v[i], b = v[(i + 1) % 3];
        int ain = a.z >= G3D_NEAR, bin = b.z >= G3D_NEAR;
        if (ain) clip[n++] = a;
        if (ain != bin) {
            float k = (G3D_NEAR - a.z) / (b.z - a.z);
            V3 m;
            m.x = a.x + (b.x - a.x) * k;
            m.y = a.y + (b.y - a.y) * k;
            m.z = G3D_NEAR;
            clip[n++] = m;
        }
    }
    if (n < 3) return;
    for (i = 0; i < n; i++) clip[i] = g3d_project(clip[i]);
    g3d_raster(clip[0], clip[1], clip[2], color);
    if (n == 4) g3d_raster(clip[0], clip[2], clip[3], color);
}

void g3d_textured_tri(float corners[3][5], const uint32_t* tex, int light)
{
    NwTarget target = { g3d_color, g3d_depth, 0, G3D_W, G3D_H };
    V3 v[3], clip[4];
    float u[3], t[3], cu[4], ct[4];
    NwScreenVertex s[4];
    int i, n = 0;

    for (i = 0; i < 3; i++) {
        V3 p = { corners[i][0], corners[i][1], corners[i][2] };
        v[i] = g3d_to_camera(p);
        u[i] = corners[i][3];
        t[i] = corners[i][4];
    }
    for (i = 0; i < 3; i++) {          /* near plane, texture coords follow */
        int j = (i + 1) % 3;
        V3 a = v[i], b = v[j];
        int ain = a.z >= G3D_NEAR, bin = b.z >= G3D_NEAR;
        if (ain) { clip[n] = a; cu[n] = u[i]; ct[n] = t[i]; n++; }
        if (ain != bin) {
            float k = (G3D_NEAR - a.z) / (b.z - a.z);
            clip[n].x = a.x + (b.x - a.x) * k;
            clip[n].y = a.y + (b.y - a.y) * k;
            clip[n].z = G3D_NEAR;
            cu[n] = u[i] + (u[j] - u[i]) * k;
            ct[n] = t[i] + (t[j] - t[i]) * k;
            n++;
        }
    }
    if (n < 3) return;
    for (i = 0; i < n; i++) {
        V3 p = g3d_project(clip[i]);
        s[i].x = p.x; s[i].y = p.y; s[i].iz = p.z;
        s[i].u = cu[i]; s[i].v = ct[i];
    }
    nw_raster(&target, &s[0], &s[1], &s[2], tex, light, 0);
    if (n == 4) nw_raster(&target, &s[0], &s[2], &s[3], tex, light, 0);
}

void g3d_mesh_begin(void) { g3d_mesh_count = 0; g3d_recording = 1; }
void g3d_mesh_end(void)   { g3d_recording = 0; }

void g3d_tri(const int* xyz9, unsigned int color)
{
    V3 p[3];
    int i;
    uint32_t shaded;

    for (i = 0; i < 3; i++) {
        p[i].x = (float)xyz9[i * 3];
        p[i].y = (float)xyz9[i * 3 + 1];
        p[i].z = (float)xyz9[i * 3 + 2];
    }
    shaded = g3d_shade(p, color);
    if (g3d_recording) {
        if (g3d_mesh_count < G3D_MAX_TRI) {
            for (i = 0; i < 3; i++) g3d_mesh[g3d_mesh_count].p[i] = p[i];
            g3d_mesh[g3d_mesh_count].color = shaded;
            g3d_mesh_count++;
        }
        return;
    }
    g3d_draw_world(p, shaded);
}

void g3d_camera(int x, int y, int z, int yaw, int pitch, int roll)
{
    float cy = g3d_cos(yaw), sy = g3d_sin(yaw);
    float cp = g3d_cos(pitch), sp = g3d_sin(pitch);
    float cr = g3d_cos(roll), sr = g3d_sin(roll);
    V3 f, r, u;

    cam_pos.x = (float)x;
    cam_pos.y = (float)y;
    cam_pos.z = (float)z;
    f.x = cy * cp; f.y = sy * cp; f.z = sp;
    r.x = sy;      r.y = -cy;     r.z = 0.0f;
    u.x = r.y * f.z - r.z * f.y;
    u.y = r.z * f.x - r.x * f.z;
    u.z = r.x * f.y - r.y * f.x;
    cam_f = f;
    cam_r.x = r.x * cr + u.x * sr;
    cam_r.y = r.y * cr + u.y * sr;
    cam_r.z = r.z * cr + u.z * sr;
    cam_u.x = u.x * cr - r.x * sr;
    cam_u.y = u.y * cr - r.y * sr;
    cam_u.z = u.z * cr - r.z * sr;
}

static void g3d_small_sincos(int deg16, float* s, float* c)
{
    float x, x2;
    if (deg16 > 45 * 16) deg16 = 45 * 16;
    if (deg16 < -45 * 16) deg16 = -45 * 16;
    x = (float)deg16 * (0.01745329252f / 16.0f);
    x2 = x * x;
    *s = x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f));
    *c = 1.0f - x2 / 2.0f * (1.0f - x2 / 12.0f * (1.0f - x2 / 30.0f));
}

/* turn the pair (a, b): a moves towards b */
static void g3d_turn(V3* a, V3* b, int deg16)
{
    float s, c;
    V3 na, nb;
    g3d_small_sincos(deg16, &s, &c);
    na.x = a->x * c + b->x * s; na.y = a->y * c + b->y * s; na.z = a->z * c + b->z * s;
    nb.x = b->x * c - a->x * s; nb.y = b->y * c - a->y * s; nb.z = b->z * c - a->z * s;
    *a = na;
    *b = nb;
}

static void g3d_unit(V3* v)
{
    float len = v->x * v->x + v->y * v->y + v->z * v->z;
    float k;
    if (len <= 0.0f) return;
    k = g3d_inv_sqrt(len);
    v->x *= k; v->y *= k; v->z *= k;
}

void g3d_camera_at(int x, int y, int z)
{
    cam_pos.x = (float)x;
    cam_pos.y = (float)y;
    cam_pos.z = (float)z;
}

void g3d_rotate(int pitch, int roll, int yaw)
{
    float d;

    g3d_turn(&cam_f, &cam_u, pitch);
    g3d_turn(&cam_u, &cam_r, roll);      /* up leans right: right wing down */
    if (yaw) {
        /* "left" stays left on screen when flying upside down */
        float s, c;
        V3* axis[3];
        int i;
        g3d_small_sincos(cam_u.z >= 0.0f ? yaw : -yaw, &s, &c);
        axis[0] = &cam_f; axis[1] = &cam_r; axis[2] = &cam_u;
        for (i = 0; i < 3; i++) {
            float ox = axis[i]->x, oy = axis[i]->y;
            axis[i]->x = ox * c - oy * s;
            axis[i]->y = ox * s + oy * c;
        }
    }
    /* keep the three axes unit length and at right angles */
    g3d_unit(&cam_f);
    d = cam_f.x * cam_u.x + cam_f.y * cam_u.y + cam_f.z * cam_u.z;
    cam_u.x -= cam_f.x * d; cam_u.y -= cam_f.y * d; cam_u.z -= cam_f.z * d;
    g3d_unit(&cam_u);
    cam_r.x = cam_f.y * cam_u.z - cam_f.z * cam_u.y;
    cam_r.y = cam_f.z * cam_u.x - cam_f.x * cam_u.z;
    cam_r.z = cam_f.x * cam_u.y - cam_f.y * cam_u.x;
}

int g3d_forward(int axis)
{
    float v = axis == 0 ? cam_f.x : axis == 1 ? cam_f.y : cam_f.z;
    return (int)(v * 1024.0f);
}

void g3d_clear(unsigned int sky)
{
    int i;
    for (i = 0; i < G3D_W * G3D_H; i++) {
        g3d_color[i] = sky & 0xFFFFFF;
        g3d_depth[i] = 0.0f;
    }
}

void g3d_draw_mesh(void)
{
    int i;
    for (i = 0; i < g3d_mesh_count; i++)
        g3d_draw_world(g3d_mesh[i].p, g3d_mesh[i].color);
}

void g3d_show(void)
{
    fb_blit_scaled(g3d_color, G3D_W, G3D_H);
}
