// Talons: settings. World units: x, y on the ground, z is altitude.
#define WORLD        6000
#define CENTER       3000
#define CELL         150
#define CELLS        40
#define RIVER_R      1700
#define RIVER_HALF   300
#define TREES        240
#define FISH         10
#define SPEED        18
#define MAX_ALT      900
#define PITCH_RATE   4          // degrees per frame
#define ROLL_RATE    5
#define YAW_RATE     4

#define PANEL_BLUE   0x0000AA
#define PANEL_H      56

#define SKY          0x66FFFF
#define WATER        0x000099
#define GRASS        0x44EE44
#define GRASS_LOW    0x33CC55
#define ROCK         0x66DD55
#define LEAVES       (0x1000000 + 0x36B448)
#define FISH_COLOR   0xFF9010
#define WHITE        0xFFFFFF
#define YELLOW       0xFFCC33

#define KEY_ESC      255
#define KEY_ENTER    256
#define KEY_UP       259
#define KEY_DOWN     260
#define KEY_LEFT     261
#define KEY_RIGHT    262

#define SINE(a)      (Sin(Wrap(a)))
#define COSINE(a)    (Cos(Wrap(a)))

I64 Wrap(I64 a)
{
    a = a % 360;
    if (a < 0)
        a = a + 360;
    return a;
}
