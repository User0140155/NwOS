#ifndef NWOS_G3D_OPS_H
#define NWOS_G3D_OPS_H

#define OP_GFX3D         0xF0

#define G3D_MESH_BEGIN   1
#define G3D_MESH_END     2
#define G3D_TRI          3
#define G3D_CAMERA       4
#define G3D_CLEAR        5
#define G3D_DRAW_MESH    6
#define G3D_SHOW         7
#define G3D_CLOSE        8
#define G3D_CAMERA_AT    9
#define G3D_ROTATE       10
#define G3D_MOUSE        11
#define G3D_FOV          12
#define G3D_NE_DRAW      13
#define G3D_NE_FREE      14

#define G3D_KEYDOWN      16
#define G3D_WIDTH        17
#define G3D_HEIGHT       18
#define G3D_BUTTON       19
#define G3D_BTN_WAIT     20
#define G3D_BTN_TAKE     21
#define G3D_FORWARD      22
#define G3D_ARGC         23
#define G3D_ARGSTR       24
#define G3D_FOPEN        25
#define G3D_FBYTE        26
#define G3D_CHR          27
#define G3D_SOUND        28
#define G3D_TIME_MS      29
#define G3D_NE_LOAD      30
/* applications: everything from here returns a value */
#define G3D_APP_FIRST    31
#define G3D_AU_OPEN      31
#define G3D_AU_CTL       32
#define G3D_DIR_OPEN     33
#define G3D_DIR_NAME     34
#define G3D_DIR_SHORT    35
#define G3D_DIR_INDEX    36
#define G3D_IMG_VIEW     37
#define G3D_OPEN_WITH    38
#define G3D_WHEEL        39
#define G3D_PLAY         40
#define G3D_SND_ONA      41
#define G3D_SONG_MUTE    42

#endif
