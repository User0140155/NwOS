// CastleFrankenstein: settings.
// World: x east, y north, z up. The castle is 24x24 cells of 128 units.

#define CELL         128
#define SIZE         24
#define WALL_H       128
#define EYE          68

#define MONSTERS     10
#define CHESTS       5
#define TREES        9

#define MOVE_SPEED   260        // units per second
#define TURN_SPEED   120        // degrees per second
#define MON_SPEED    75
#define BODY         20         // player radius
#define SHOT_DELAY   300        // ms between shots
#define BITE_DELAY   1400       // ms between monster hits
#define BITE         6          // health lost per hit

#define KEY_ESC      255
#define KEY_ENTER    256
#define KEY_UP       259
#define KEY_DOWN     260
#define KEY_LEFT     261
#define KEY_RIGHT    262

// +0x2000000: no sun shading, +0x1000000: speckled
#define FLAT         0x2000000
#define SPECKLE      0x3000000
#define SKY          0x000000
#define FLOOR        (FLAT + 0x555555)
#define WALL_X       (FLAT + 0xAAAAAA)
#define WALL_Y       (FLAT + 0xFFFFFF)
#define RIVER        (FLAT + 0x0000AA)
#define GRASS        (FLAT + 0x00AA00)
#define LEAVES       (SPECKLE + 0x55FF55)
#define TRUNK        (SPECKLE + 0xFFCC33)
#define SKIN         (SPECKLE + 0xFF33EE)
#define SHADE        (SPECKLE + 0x3333FF)
#define HURT         (SPECKLE + 0xFF3333)
#define GOLD         (SPECKLE + 0xFFDD33)
#define WOOD         (SPECKLE + 0xCC7711)

#define WHITE        0xFFFFFF
#define BLACK        0x000000
#define GREEN        0x55FF55
#define YELLOW       0xFFFF55
#define RED          0xDD2222
#define PINK         0xFF55FF
#define CYAN         0x55FFFF

// sound effects, see Snd()
#define SND_STOP     0
#define SND_SHOT     1
#define SND_HIT      2
#define SND_DIE      3
#define SND_HURT     4
#define SND_PICKUP   5
#define SND_WIN      6
#define SND_LOSE     7

I64 Wrap(I64 a)
{
    a = a % 360;
    if (a < 0)
        a = a + 360;
    return a;
}

#define SINE(a)      (Sin(Wrap(a)))
#define COSINE(a)    (Cos(Wrap(a)))
