#ifndef NWOS_NW3D_H
#define NWOS_NW3D_H

#include <stdint.h>

#define NW_MAXV   4096
#define NW_MAXF   4096
#define NW_TEX    256

typedef struct { float x, y, z; } NwVec;

typedef struct {
    uint16_t v[4];
    float    uv[4][2];         /* 0..1, v grows downwards (image order) */
    uint8_t  n;                /* 3 or 4 corners */
    uint8_t  sel;
} NwFace;

typedef struct {
    int      nv, nf;
    NwVec    v[NW_MAXV];
    uint8_t  vsel[NW_MAXV];
    NwFace   f[NW_MAXF];
    uint32_t tex[NW_TEX * NW_TEX];   /* 0xRRGGBB */
} NwModel;

typedef struct {
    uint32_t* color;
    float*    depth;
    uint32_t* face;
    int       w, h;
} NwTarget;

typedef struct { float x, y, iz, u, v; } NwScreenVertex;   /* u, v in texels */

void nw_raster(const NwTarget* t, const NwScreenVertex* a,
               const NwScreenVertex* b, const NwScreenVertex* c,
               const uint32_t* tex, int light /* 256 = as is */,
               uint32_t face_id);

float nw_sqrt(float v);
float nw_sin(float radians);
float nw_cos(float radians);
NwVec nw_vec(float x, float y, float z);
NwVec nw_add(NwVec a, NwVec b);
NwVec nw_sub(NwVec a, NwVec b);
NwVec nw_mul(NwVec a, float k);
float nw_dot(NwVec a, NwVec b);
NwVec nw_cross(NwVec a, NwVec b);
NwVec nw_norm(NwVec a);

NwModel* nw_model_new(void);             /* empty, white texture; 0 = no memory */
void     nw_model_delete(NwModel* m);
void     nw_model_clear(NwModel* m);
NwVec    nw_face_normal(const NwModel* m, int face);
int      nw_face_light(NwVec normal);    /* fixed sun, 256 = as is */

enum { NW_PRIM_CUBE, NW_PRIM_PLANE, NW_PRIM_PYRAMID, NW_PRIM_SPHERE,
       NW_PRIM_CYLINDER };
int  nw_add_primitive(NwModel* m, int kind);      /* new faces come selected */
/* Give every face its own square of the texture, keeping the painted picture. */
int  nw_unwrap(NwModel* m);

/* Paths may be relative to the current directory. */
int  nw_load_obj(NwModel* m, const char* path);
int  nw_save_obj(const NwModel* m, const char* path);  /* + .mtl and .png */
int  nw_load_texture(NwModel* m, const char* path);    /* PNG or JPG */

/* HolyC: NeLoad, NeDraw, NeFree. */
int  nw_game_load(const char* path);
void nw_game_draw(int handle, int x, int y, int z, int yaw, int scale);
void nw_game_free(int handle);
void nw_game_reset(void);

#endif
