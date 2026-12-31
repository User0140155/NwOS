/* NwEngine core: models, OBJ/MTL/PNG files, textured rasterizer. */
#include "../nwos_internal.h"
#include "../memory/pmm.h"
#undef NW_IMAGE_MAX_WIDTH     /* nwos_internal.h has older limits */
#undef NW_IMAGE_MAX_HEIGHT
#undef NW_IMAGE_MAX_PIXELS
#include "../image/img_decoder.h"
#include "../gfx3d.h"
#include "nw3d.h"

unsigned int strlen(const char* s);

/* ---------------------------------------------------------------- math */

float nw_sqrt(float v)
{
    float r;
    if (v <= 0.0f) return 0.0f;
    __asm__ volatile("sqrtss %1, %0" : "=x"(r) : "x"(v));
    return r;
}

float nw_sin(float a)
{
    const float pi = 3.14159265f, two = 6.28318531f;
    float x2;
    int turns = (int)(a / two);
    a -= (float)turns * two;
    if (a > pi) a -= two;
    if (a < -pi) a += two;
    if (a > pi * 0.5f) a = pi - a;
    if (a < -pi * 0.5f) a = -pi - a;
    x2 = a * a;
    return a * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f *
               (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}

float nw_cos(float a) { return nw_sin(a + 1.57079633f); }

NwVec nw_vec(float x, float y, float z) { NwVec r = { x, y, z }; return r; }
NwVec nw_add(NwVec a, NwVec b) { return nw_vec(a.x + b.x, a.y + b.y, a.z + b.z); }
NwVec nw_sub(NwVec a, NwVec b) { return nw_vec(a.x - b.x, a.y - b.y, a.z - b.z); }
NwVec nw_mul(NwVec a, float k) { return nw_vec(a.x * k, a.y * k, a.z * k); }
float nw_dot(NwVec a, NwVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
NwVec nw_cross(NwVec a, NwVec b)
{
    return nw_vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                  a.x * b.y - a.y * b.x);
}
NwVec nw_norm(NwVec a)
{
    float l = nw_sqrt(nw_dot(a, a));
    return l > 0.000001f ? nw_mul(a, 1.0f / l) : nw_vec(0, 0, 0);
}

/* ---------------------------------------------------------------- memory */

static void* nw_alloc(unsigned int bytes)
{
    uint64_t phys = 0;
    return pmm_alloc_dma32(bytes, 4096, &phys);
}

static void nw_release(void* p, unsigned int bytes)
{
    if (p) pmm_free_pages((uintptr_t)p, (bytes + 4095u) / 4096u);
}

void nw_model_clear(NwModel* m)
{
    int i;
    m->nv = m->nf = 0;
    for (i = 0; i < NW_MAXV; i++) m->vsel[i] = 0;
    for (i = 0; i < NW_TEX * NW_TEX; i++) m->tex[i] = 0xD6D7D6;   /* survives RGB565 unchanged */
}

NwModel* nw_model_new(void)
{
    NwModel* m = (NwModel*)nw_alloc(sizeof(NwModel));
    if (m) nw_model_clear(m);
    return m;
}

void nw_model_delete(NwModel* m) { nw_release(m, sizeof(NwModel)); }

NwVec nw_face_normal(const NwModel* m, int i)
{
    const NwFace* f = &m->f[i];
    NwVec a = m->v[f->v[0]], b = m->v[f->v[1]], c = m->v[f->v[2]];
    if (f->n == 4) {                         /* diagonals: fine for bent quads */
        NwVec d = m->v[f->v[3]];
        return nw_norm(nw_cross(nw_sub(c, a), nw_sub(d, b)));
    }
    return nw_norm(nw_cross(nw_sub(b, a), nw_sub(c, a)));
}

int nw_face_light(NwVec n)
{
    float d = n.x * 0.35f + n.y * 0.80f + n.z * 0.49f;
    if (d < 0.0f) d = -d * 0.55f;
    return 140 + (int)(128.0f * d);
}

/* ---------------------------------------------------------------- raster */

void nw_raster(const NwTarget* t, const NwScreenVertex* a,
               const NwScreenVertex* b, const NwScreenVertex* c,
               const uint32_t* tex, int light, uint32_t face_id)
{
    float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    float inv, miny, maxy, minx, maxx;
    float au, av, bu, bv, cu, cv;
    int x, y, x0, x1, y0, y1;

    if (area > -0.001f && area < 0.001f) return;
    inv = 1.0f / area;

    miny = maxy = a->y; minx = maxx = a->x;
    if (b->y < miny) miny = b->y;
    if (b->y > maxy) maxy = b->y;
    if (c->y < miny) miny = c->y;
    if (c->y > maxy) maxy = c->y;
    if (b->x < minx) minx = b->x;
    if (b->x > maxx) maxx = b->x;
    if (c->x < minx) minx = c->x;
    if (c->x > maxx) maxx = c->x;
    if (maxx < 0 || maxy < 0 || minx >= t->w || miny >= t->h) return;
    x0 = minx < 0 ? 0 : (int)minx;
    y0 = miny < 0 ? 0 : (int)miny;
    x1 = maxx >= t->w - 1 ? t->w - 1 : (int)maxx + 1;
    y1 = maxy >= t->h - 1 ? t->h - 1 : (int)maxy + 1;

    /* u/z and v/z are linear on the screen: perspective correct texturing */
    au = a->u * a->iz; av = a->v * a->iz;
    bu = b->u * b->iz; bv = b->v * b->iz;
    cu = c->u * c->iz; cv = c->v * c->iz;

    for (y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f;
        uint32_t* out = t->color + y * t->w;
        float* depth = t->depth + y * t->w;
        int inside = 0;

        for (x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f;
            float wb = ((px - a->x) * (c->y - a->y) - (c->x - a->x) * (py - a->y)) * inv;
            float wc = ((b->x - a->x) * (py - a->y) - (px - a->x) * (b->y - a->y)) * inv;
            float wa = 1.0f - wb - wc;
            float iz, z;
            uint32_t col, r, g, bl;
            int tu, tv;

            if (wa < -0.0005f || wb < -0.0005f || wc < -0.0005f) {
                if (inside) break;
                continue;
            }
            inside = 1;
            iz = wa * a->iz + wb * b->iz + wc * c->iz;
            if (iz <= depth[x]) continue;
            depth[x] = iz;
            z = 1.0f / iz;
            tu = (int)((wa * au + wb * bu + wc * cu) * z);
            tv = (int)((wa * av + wb * bv + wc * cv) * z);
            col = tex[((unsigned)tv & (NW_TEX - 1)) * NW_TEX + ((unsigned)tu & (NW_TEX - 1))];
            r = ((col >> 16) & 255) * (unsigned)light >> 8;
            g = ((col >> 8) & 255) * (unsigned)light >> 8;
            bl = (col & 255) * (unsigned)light >> 8;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (bl > 255) bl = 255;
            out[x] = (r << 16) | (g << 8) | bl;
            if (t->face) t->face[y * t->w + x] = face_id;
        }
    }
}

/* ---------------------------------------------------------------- shapes */

static int add_vertex(NwModel* m, float x, float y, float z)
{
    if (m->nv >= NW_MAXV) return -1;
    m->v[m->nv] = nw_vec(x, y, z);
    m->vsel[m->nv] = 1;
    return m->nv++;
}

/* corners counter-clockwise seen from outside, d < 0 for a triangle */
static void add_face(NwModel* m, int a, int b, int c, int d)
{
    static const float quv[4][2] = { {0,1}, {1,1}, {1,0}, {0,0} };
    NwFace* f;
    int i;
    if (m->nf >= NW_MAXF || a < 0 || b < 0 || c < 0) return;
    f = &m->f[m->nf++];
    f->v[0] = (uint16_t)a; f->v[1] = (uint16_t)b; f->v[2] = (uint16_t)c;
    f->v[3] = (uint16_t)(d < 0 ? 0 : d);
    f->n = d < 0 ? 3 : 4;
    f->sel = 1;
    for (i = 0; i < 4; i++) { f->uv[i][0] = quv[i][0]; f->uv[i][1] = quv[i][1]; }
}

int nw_add_primitive(NwModel* m, int kind)
{
    int i, j, b = m->nv;

    if (m->nv + 120 > NW_MAXV || m->nf + 120 > NW_MAXF) return 0;
    for (i = 0; i < m->nv; i++) m->vsel[i] = 0;
    for (i = 0; i < m->nf; i++) m->f[i].sel = 0;

    if (kind == NW_PRIM_CUBE) {
        static const int q[6][4] = {
            {4,5,6,7}, {1,0,3,2}, {5,1,2,6}, {0,4,7,3}, {7,6,2,3}, {0,1,5,4} };
        for (i = 0; i < 8; i++)
            add_vertex(m, ((i & 3) == 1 || (i & 3) == 2) ? 1.0f : -1.0f,
                       (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f);
        for (i = 0; i < 6; i++)
            add_face(m, b + q[i][0], b + q[i][1], b + q[i][2], b + q[i][3]);
    } else if (kind == NW_PRIM_PLANE) {
        add_vertex(m, -1, 0,  1); add_vertex(m,  1, 0,  1);
        add_vertex(m,  1, 0, -1); add_vertex(m, -1, 0, -1);
        add_face(m, b, b + 1, b + 2, b + 3);
    } else if (kind == NW_PRIM_PYRAMID) {
        add_vertex(m, -1, -1,  1); add_vertex(m,  1, -1,  1);
        add_vertex(m,  1, -1, -1); add_vertex(m, -1, -1, -1);
        add_vertex(m,  0,  1,  0);
        for (i = 0; i < 4; i++) add_face(m, b + i, b + ((i + 1) & 3), b + 4, -1);
        add_face(m, b + 3, b + 2, b + 1, b);
    } else if (kind == NW_PRIM_SPHERE) {
        const int S = 12, R = 8;
        int top, bottom;
        for (j = 1; j < R; j++) {
            float lat = 3.14159265f * (float)j / R;
            for (i = 0; i < S; i++) {
                float lon = 6.28318531f * (float)i / S;
                add_vertex(m, nw_sin(lat) * nw_sin(lon), nw_cos(lat),
                           nw_sin(lat) * nw_cos(lon));
            }
        }
        top = add_vertex(m, 0, 1, 0);
        bottom = add_vertex(m, 0, -1, 0);
        for (i = 0; i < S; i++) {
            int n = (i + 1) % S;
            add_face(m, top, b + i, b + n, -1);
            for (j = 0; j < R - 2; j++)
                add_face(m, b + (j + 1) * S + i, b + (j + 1) * S + n,
                         b + j * S + n, b + j * S + i);
            add_face(m, b + (R - 2) * S + n, b + (R - 2) * S + i, bottom, -1);
        }
    } else {
        const int S = 12;
        int top, bottom;
        for (i = 0; i < S; i++) {
            float a = 6.28318531f * (float)i / S;
            add_vertex(m, nw_sin(a), -1, nw_cos(a));
            add_vertex(m, nw_sin(a),  1, nw_cos(a));
        }
        top = add_vertex(m, 0, 1, 0);
        bottom = add_vertex(m, 0, -1, 0);
        for (i = 0; i < S; i++) {
            int n = (i + 1) % S;
            add_face(m, b + 2 * i, b + 2 * n, b + 2 * n + 1, b + 2 * i + 1);
            add_face(m, top, b + 2 * i + 1, b + 2 * n + 1, -1);
            add_face(m, bottom, b + 2 * n, b + 2 * i, -1);
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- unwrap */

int nw_unwrap(NwModel* m)
{
    static const float corner4[4][2] = { {0,1}, {1,1}, {1,0}, {0,0} };
    static const float corner3[3][2] = { {0,1}, {1,1}, {0,0} };
    uint32_t* old;
    int cols = 1, cell, i, k, tx, ty;

    if (m->nf == 0) return 1;
    while (cols * cols < m->nf) cols++;
    cell = NW_TEX / cols;
    if (cell < 3) return 0;                  /* too many faces for the texture */
    old = (uint32_t*)nw_alloc(sizeof(m->tex));
    if (!old) return 0;
    for (i = 0; i < NW_TEX * NW_TEX; i++) old[i] = m->tex[i];

    for (i = 0; i < m->nf; i++) {
        NwFace* f = &m->f[i];
        int cx = (i % cols) * cell, cy = (i / cols) * cell;
        float span = (float)(cell - 2);

        for (ty = 0; ty < cell; ty++) {
            float t = ((float)ty - 0.5f) / span;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            for (tx = 0; tx < cell; tx++) {
                float s = ((float)tx - 0.5f) / span;
                float u, v;
                if (s < 0) s = 0;
                if (s > 1) s = 1;
                if (f->n == 4) {             /* bilinear between old corners */
                    float w0 = (1 - s) * t, w1 = s * t;
                    float w2 = s * (1 - t), w3 = (1 - s) * (1 - t);
                    u = w0 * f->uv[0][0] + w1 * f->uv[1][0] + w2 * f->uv[2][0] + w3 * f->uv[3][0];
                    v = w0 * f->uv[0][1] + w1 * f->uv[1][1] + w2 * f->uv[2][1] + w3 * f->uv[3][1];
                } else {
                    float wb = s, wc = 1 - t, wa;
                    if (wb + wc > 1) { float e = (wb + wc - 1) * 0.5f; wb -= e; wc -= e; }
                    wa = 1 - wb - wc;
                    u = wa * f->uv[0][0] + wb * f->uv[1][0] + wc * f->uv[2][0];
                    v = wa * f->uv[0][1] + wb * f->uv[1][1] + wc * f->uv[2][1];
                }
                {
                    int ou = (int)(u * (NW_TEX - 0.01f)), ov = (int)(v * (NW_TEX - 0.01f));
                    m->tex[(cy + ty) * NW_TEX + cx + tx] =
                        old[((unsigned)ov & (NW_TEX - 1)) * NW_TEX + ((unsigned)ou & (NW_TEX - 1))];
                }
            }
        }
        for (k = 0; k < f->n; k++) {
            const float* c = f->n == 4 ? corner4[k] : corner3[k];
            f->uv[k][0] = ((float)cx + 1.0f + c[0] * span) / NW_TEX;
            f->uv[k][1] = ((float)cy + 1.0f + c[1] * span) / NW_TEX;
        }
    }
    nw_release(old, sizeof(m->tex));
    return 1;
}

/* ---------------------------------------------------------------- files */

#define NW_TEXT_MAX (1024u * 1024u)
#define NW_PNG_MAX  (NW_TEX * (NW_TEX * 3 + 1) + 1024)

static int nw_abs_path(const char* path, char* out, int cap)
{
    int n = 0, i = 0;
    if (!path || !path[0]) return 0;
    if (path[0] != '/' && !(path[0] && path[1] == ':')) {
        const char* cwd = fs_current_path();
        while (cwd[n] && n < cap - 2) { out[n] = cwd[n]; n++; }
        if (n == 0 || out[n - 1] != '/') out[n++] = '/';
    }
    while (path[i] && n < cap - 1) out[n++] = path[i++];
    out[n] = '\0';
    return path[i] == '\0';
}

/* "dir/name.obj" + ".png" -> "dir/name.png" */
static int nw_with_ext(const char* path, const char* ext, char* out, int cap)
{
    int n = 0, dot = -1, i;
    while (path[n] && n < cap - 8) { out[n] = path[n]; n++; }
    if (path[n]) return 0;
    for (i = 0; i < n; i++) {
        if (out[i] == '/') dot = -1;
        else if (out[i] == '.') dot = i;
    }
    if (dot >= 0) n = dot;
    for (i = 0; ext[i]; i++) out[n++] = ext[i];
    out[n] = '\0';
    return 1;
}

/* name (relative to the folder of base) -> path */
static void nw_sibling(const char* base, const char* name, char* out, int cap)
{
    int n = 0, slash = 0, i;
    if (name[0] != '/') {
        for (i = 0; base[i]; i++) if (base[i] == '/') slash = i + 1;
        while (n < slash && n < cap - 1) { out[n] = base[n]; n++; }
    }
    for (i = 0; name[i] && n < cap - 1; i++) out[n++] = name[i];
    out[n] = '\0';
}

typedef struct { char* p; unsigned int n, cap; int full; } NwText;

static void put(NwText* t, const char* s)
{
    while (*s) {
        if (t->n >= t->cap) { t->full = 1; return; }
        t->p[t->n++] = *s++;
    }
}

static void put_int(NwText* t, int v)
{
    char d[16];
    int n = 15;
    unsigned int u = v < 0 ? (unsigned)(-v) : (unsigned)v;
    d[n] = '\0';
    do { d[--n] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) d[--n] = '-';
    put(t, d + n);
}

static void put_num(NwText* t, float v)
{
    char frac[8];
    long long x;
    int i;
    if (v < 0) { put(t, "-"); v = -v; }
    if (v > 1000000.0f) v = 1000000.0f;
    x = (long long)((double)v * 100000.0 + 0.5);
    put_int(t, (int)(x / 100000));
    x %= 100000;
    frac[0] = '.';
    for (i = 5; i >= 1; i--) { frac[i] = (char)('0' + x % 10); x /= 10; }
    frac[6] = '\0';
    put(t, frac);
}

static uint32_t png_crc(const unsigned char* p, unsigned int n)
{
    uint32_t c = 0xFFFFFFFFu;
    unsigned int i;
    int k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static void be32(unsigned char* p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}

static unsigned int png_close_chunk(unsigned char* out, unsigned int at, unsigned int len)
{
    be32(out + at, len);
    be32(out + at + 8 + len, png_crc(out + at + 4, len + 4));
    return at + 12 + len;
}

/* True colour PNG with stored (uncompressed) blocks: no colour is lost. */
static unsigned int png_texture(const uint32_t* tex, unsigned char* out)
{
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    unsigned int n = 0, z, i, x, y, a1 = 1, a2 = 0;
    const unsigned int row = NW_TEX * 3 + 1;

    for (i = 0; i < 8; i++) out[n++] = sig[i];
    memcpy(out + n + 4, "IHDR", 4);
    be32(out + n + 8, NW_TEX);
    be32(out + n + 12, NW_TEX);
    out[n + 16] = 8; out[n + 17] = 2; out[n + 18] = 0; out[n + 19] = 0; out[n + 20] = 0;
    n = png_close_chunk(out, n, 13);

    memcpy(out + n + 4, "IDAT", 4);
    z = n + 8;
    out[z++] = 0x78; out[z++] = 0x01;
    for (y = 0; y < NW_TEX; y++) {
        out[z++] = (y == NW_TEX - 1);              /* one block per row */
        out[z++] = (unsigned char)row; out[z++] = (unsigned char)(row >> 8);
        out[z++] = (unsigned char)~row; out[z++] = (unsigned char)(~row >> 8);
        for (x = 0; x < row; x++) {
            unsigned char b = 0;
            if (x) {
                uint32_t c = tex[y * NW_TEX + (x - 1) / 3];
                b = (unsigned char)(c >> (16 - 8 * ((x - 1) % 3)));
            }
            out[z++] = b;
            a1 = (a1 + b) % 65521u;
            a2 = (a2 + a1) % 65521u;
        }
    }
    be32(out + z, (a2 << 16) | a1);
    z += 4;
    n = png_close_chunk(out, n, z - (n + 8));

    memcpy(out + n + 4, "IEND", 4);
    return png_close_chunk(out, n, 0);
}

int nw_save_obj(const NwModel* m, const char* path)
{
    char obj[256], mtl[256], png[256];
    const char *mtl_name, *png_name;
    char* buf;
    unsigned char* img;
    NwText t;
    int i, k, vt = 1, ok = 0;

    if (!nw_abs_path(path, obj, sizeof(obj)) ||
        !nw_with_ext(obj, ".mtl", mtl, sizeof(mtl)) ||
        !nw_with_ext(obj, ".png", png, sizeof(png)))
        return 0;
    mtl_name = mtl;
    png_name = png;
    for (i = 0; mtl[i]; i++) if (mtl[i] == '/') mtl_name = mtl + i + 1;
    for (i = 0; png[i]; i++) if (png[i] == '/') png_name = png + i + 1;
    if (strlen(mtl_name) >= MAX_FILENAME) return 0;

    buf = (char*)nw_alloc(NW_TEXT_MAX);
    img = (unsigned char*)nw_alloc(NW_PNG_MAX);
    if (!buf || !img) goto out;

    t.p = buf; t.cap = NW_TEXT_MAX; t.n = 0; t.full = 0;
    put(&t, "# NwEngine model\nmtllib "); put(&t, mtl_name); put(&t, "\n");
    for (i = 0; i < m->nv; i++) {
        put(&t, "v ");  put_num(&t, m->v[i].x);
        put(&t, " ");   put_num(&t, m->v[i].y);
        put(&t, " ");   put_num(&t, m->v[i].z);
        put(&t, "\n");
    }
    for (i = 0; i < m->nf; i++)
        for (k = 0; k < m->f[i].n; k++) {
            put(&t, "vt "); put_num(&t, m->f[i].uv[k][0]);
            put(&t, " ");   put_num(&t, 1.0f - m->f[i].uv[k][1]);
            put(&t, "\n");
        }
    put(&t, "usemtl nwmat\n");
    for (i = 0; i < m->nf; i++) {
        put(&t, "f");
        for (k = 0; k < m->f[i].n; k++) {
            put(&t, " "); put_int(&t, m->f[i].v[k] + 1);
            put(&t, "/"); put_int(&t, vt++);
        }
        put(&t, "\n");
    }
    if (t.full || !fs_write_binary_path(obj, (const unsigned char*)buf, t.n)) goto out;

    t.n = 0;
    put(&t, "newmtl nwmat\nKd 1 1 1\nmap_Kd "); put(&t, png_name); put(&t, "\n");
    if (!fs_write_binary_path(mtl, (const unsigned char*)buf, t.n)) goto out;

    ok = fs_write_binary_path(png, img, png_texture(m->tex, img));
out:
    nw_release(buf, NW_TEXT_MAX);
    nw_release(img, NW_PNG_MAX);
    return ok;
}

int nw_load_texture(NwModel* m, const char* path)
{
    const unsigned int file_max = 1024u * 1024u;
    const unsigned int pix_bytes = NW_IMAGE_MAX_PIXELS * 2u;
    unsigned char* file = (unsigned char*)nw_alloc(file_max);
    uint16_t* pix = (uint16_t*)nw_alloc(pix_bytes);
    unsigned int size = 0, w = 0, h = 0, x, y;
    int ok = 0;

    if (file && pix && fs_read_binary_path(path, file, file_max, &size) && size &&
        nw_image_decode(file, size, pix, NW_IMAGE_MAX_PIXELS, &w, &h) == 0 && w && h) {
        for (y = 0; y < NW_TEX; y++)
            for (x = 0; x < NW_TEX; x++) {
                uint16_t c = pix[(y * h / NW_TEX) * w + x * w / NW_TEX];
                uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
                m->tex[y * NW_TEX + x] = ((r << 3 | r >> 2) << 16) |
                                         ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
            }
        ok = 1;
    }
    nw_release(file, file_max);
    nw_release(pix, pix_bytes);
    return ok;
}

static const char* skip_blank(const char* p)
{
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static const char* nw_read_int(const char* p, int* out)
{
    int v = 0, neg = 0;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    while (*p >= '0' && *p <= '9') { if (v < 100000000) v = v * 10 + (*p - '0'); p++; }
    *out = neg ? -v : v;
    return p;
}

static const char* read_num(const char* p, float* out)
{
    double v = 0, scale = 1;
    int neg = 0, e = 0;
    p = skip_blank(p);
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') { scale *= 0.1; v += (*p++ - '0') * scale; }
    }
    if (*p == 'e' || *p == 'E') {
        p = nw_read_int(p + 1, &e);
        if (e > 30) e = 30;
        if (e < -30) e = -30;
        for (; e > 0; e--) v *= 10;
        for (; e < 0; e++) v *= 0.1;
    }
    if (v > 1000000.0) v = 1000000.0;
    *out = (float)(neg ? -v : v);
    return p;
}

static int word_is(const char** p, const char* w)
{
    const char* s = *p;
    while (*w) if (*s++ != *w++) return 0;
    if (*s != ' ' && *s != '\t') return 0;
    *p = skip_blank(s);
    return 1;
}

static void line_word(const char* p, char* out, int cap)
{
    int n = 0;
    while (*p && *p != '\n' && *p != '\r' && n < cap - 1) out[n++] = *p++;
    while (n && (out[n - 1] == ' ' || out[n - 1] == '\t')) n--;
    out[n] = '\0';
}

/* the texture named by "map_Kd" in the material file */
static void load_material(NwModel* m, const char* mtl, char* buf, unsigned int cap)
{
    unsigned int size = 0;
    const char* p;
    if (!fs_read_binary_path(mtl, (unsigned char*)buf, cap - 1, &size)) return;
    buf[size] = '\0';
    for (p = buf; *p; ) {
        const char* s = skip_blank(p);
        if (word_is(&s, "map_Kd")) {
            char name[96], tex[256];
            line_word(s, name, sizeof(name));
            nw_sibling(mtl, name, tex, sizeof(tex));
            nw_load_texture(m, tex);
            return;
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
}

int nw_load_obj(NwModel* m, const char* path)
{
    const unsigned int uv_bytes = 2u * 4u * NW_MAXF * sizeof(float);
    char abs[256], mtl[256];
    char* buf;
    float* uv;
    const char* p;
    unsigned int size = 0;
    int nuv = 0, missing_uv = 0, ok = 0, i;

    if (!nw_abs_path(path, abs, sizeof(abs))) return 0;
    buf = (char*)nw_alloc(NW_TEXT_MAX);
    uv = (float*)nw_alloc(uv_bytes);
    if (!buf || !uv) goto out;
    if (!fs_read_binary_path(abs, (unsigned char*)buf, NW_TEXT_MAX - 1, &size) || !size) goto out;
    if (size >= NW_TEXT_MAX - 1) goto out;         /* too big, do not cut it */
    buf[size] = '\0';
    nw_model_clear(m);
    mtl[0] = '\0';

    for (p = buf; *p; ) {
        const char* s = skip_blank(p);
        if (word_is(&s, "v")) {
            float x, y, z;
            s = read_num(s, &x); s = read_num(s, &y); read_num(s, &z);
            if (m->nv >= NW_MAXV) goto out;
            m->v[m->nv++] = nw_vec(x, y, z);
        } else if (word_is(&s, "vt")) {
            float u, v;
            s = read_num(s, &u); read_num(s, &v);
            if (nuv < 4 * NW_MAXF) { uv[nuv * 2] = u; uv[nuv * 2 + 1] = 1.0f - v; nuv++; }
        } else if (word_is(&s, "f")) {
            int vi[32], ti[32], n = 0;
            while (n < 32 && (*s == '-' || (*s >= '0' && *s <= '9'))) {
                int a = 0, b = 0, dummy;
                s = nw_read_int(s, &a);
                if (*s == '/') { s = nw_read_int(s + 1, &b); if (*s == '/') s = nw_read_int(s + 1, &dummy); }
                a = a < 0 ? m->nv + a : a - 1;
                b = b < 0 ? nuv + b : b - 1;
                if (a < 0 || a >= m->nv) goto out;
                vi[n] = a;
                ti[n] = (b >= 0 && b < nuv) ? b : -1;
                n++;
                s = skip_blank(s);
            }
            /* triangles and quads stay, larger polygons become a fan */
            for (i = 1; i + 1 < n; i += (n == 4 ? 3 : 1)) {
                int idx[4] = { 0, i, i + 1, 3 };
                int k, corners = n == 4 ? 4 : 3;
                NwFace* f;
                if (corners == 4) { idx[1] = 1; idx[2] = 2; }
                if (m->nf >= NW_MAXF) goto out;
                f = &m->f[m->nf++];
                f->n = (uint8_t)corners;
                f->sel = 0;
                f->v[3] = 0;
                for (k = 0; k < corners; k++) {
                    int t = ti[idx[k]];
                    f->v[k] = (uint16_t)vi[idx[k]];
                    f->uv[k][0] = t >= 0 ? uv[t * 2] : 0;
                    f->uv[k][1] = t >= 0 ? uv[t * 2 + 1] : 0;
                    if (t < 0) missing_uv = 1;
                }
            }
        } else if (word_is(&s, "mtllib")) {
            char name[96];
            line_word(s, name, sizeof(name));
            nw_sibling(abs, name, mtl, sizeof(mtl));
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    if (mtl[0]) load_material(m, mtl, buf, NW_TEXT_MAX);
    if (missing_uv) nw_unwrap(m);
    ok = m->nv > 0;
out:
    nw_release(buf, NW_TEXT_MAX);
    nw_release(uv, uv_bytes);
    return ok;
}

/* ---------------------------------------------------------------- HolyC */

#define NW_GAME_MODELS 16
static NwModel* game_model[NW_GAME_MODELS];

int nw_game_load(const char* path)
{
    int h;
    for (h = 0; h < NW_GAME_MODELS; h++)
        if (!game_model[h]) break;
    if (h == NW_GAME_MODELS) return -1;
    game_model[h] = nw_model_new();
    if (!game_model[h]) return -1;
    if (!nw_load_obj(game_model[h], path)) {
        nw_game_free(h);
        return -1;
    }
    return h;
}

void nw_game_free(int h)
{
    if (h < 0 || h >= NW_GAME_MODELS || !game_model[h]) return;
    nw_model_delete(game_model[h]);
    game_model[h] = 0;
}

void nw_game_reset(void)
{
    int h;
    for (h = 0; h < NW_GAME_MODELS; h++) nw_game_free(h);
}

void nw_game_draw(int h, int x, int y, int z, int yaw, int scale)
{
    const NwModel* m;
    float c, s;
    int i, k, j;

    if (h < 0 || h >= NW_GAME_MODELS || !game_model[h]) return;
    m = game_model[h];
    c = nw_cos((float)yaw * 0.01745329252f);
    s = nw_sin((float)yaw * 0.01745329252f);

    for (i = 0; i < m->nf; i++) {
        const NwFace* f = &m->f[i];
        float w[4][3];
        NwVec n;
        int light;

        for (k = 0; k < f->n; k++) {
            NwVec p = nw_mul(m->v[f->v[k]], (float)scale);
            /* model (x, y up, z) -> HolyC world (x, y, z = altitude) */
            float mx = p.x, my = -p.z;
            w[k][0] = (float)x + mx * c - my * s;
            w[k][1] = (float)y + mx * s + my * c;
            w[k][2] = (float)z + p.y;
        }
        n = nw_face_normal(m, i);
        light = nw_face_light(n);
        for (k = 1; k + 1 < f->n; k++) {
            int corner[3] = { 0, k, k + 1 };
            float tri[3][5];
            for (j = 0; j < 3; j++) {
                int q = corner[j];
                tri[j][0] = w[q][0]; tri[j][1] = w[q][1]; tri[j][2] = w[q][2];
                tri[j][3] = f->uv[q][0] * (NW_TEX - 0.01f);
                tri[j][4] = f->uv[q][1] * (NW_TEX - 0.01f);
            }
            g3d_textured_tri(tri, m->tex, light);
        }
    }
}
