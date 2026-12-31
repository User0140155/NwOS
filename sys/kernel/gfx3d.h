#ifndef NWOS_GFX3D_H
#define NWOS_GFX3D_H

#include <stdint.h>

/* Small CPU 3D renderer: flat shaded triangles with a z-buffer.
   World: x, y on the ground, z is altitude. Angles are in degrees. */
void g3d_mesh_begin(void);
void g3d_mesh_end(void);
void g3d_tri(const int* xyz9, unsigned int color);
void g3d_camera(int x, int y, int z, int yaw, int pitch, int roll);
void g3d_clear(unsigned int sky);
void g3d_camera_at(int x, int y, int z);
void g3d_set_fov(int degrees);
/* turn relative to the current view, 1/16 degree: nose up, roll clockwise,
   yaw left (flat, around the vertical) */
void g3d_rotate(int pitch, int roll, int yaw);
int  g3d_forward(int axis);
void g3d_draw_mesh(void);
void g3d_show(void);
/* corners: world x, y, z and texture u, v (in texels) - used by NwEngine */
void g3d_textured_tri(float corners[3][5], const uint32_t* tex, int light);

#endif
