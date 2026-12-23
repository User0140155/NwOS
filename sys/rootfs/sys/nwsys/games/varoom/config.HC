// Varoom: settings. World units; x east, y north, z up.
// The map is the drawing 104x185 pixels, one pixel = 40 units.

#define TRACK        16877       // length of the road loop
#define ROAD_HALF    130
#define RADIUS       784         // all road bends have this radius
#define GATES        32          // checkpoints around the loop
#define CARS         7           // other cars
#define TREES        300

#define MAX_SPEED    30          // units per frame on the road
#define SAND_SPEED   14

#define KEY_ESC      255
#define KEY_ENTER    256
#define KEY_UP       259
#define KEY_DOWN     260
#define KEY_LEFT     261
#define KEY_RIGHT    262

#define PANEL_BLUE   0x0000AA
#define PANEL_H      56
#define WHITE        0xFFFFFF
#define YELLOW       0xFFCC33

#define SKY          0x99DDFF
#define SAND         0xD9B36C
#define SAND_DARK    0xCFA75F
#define ASPHALT      0x505058
#define ROADLINE     0xFFD830
#define LEAVES       (0x1000000 + 0x2E9E40)
#define TRUNK        0x7A5230
#define CAR_BLUE     0x2090FF
#define CAR_GLASS    0x103060
#define TYRE         0x181818

I64 Wrap(I64 a)
{
    a = a % 360;
    if (a < 0)
        a = a + 360;
    return a;
}

#define SINE(a)      (Sin(Wrap(a)))
#define COSINE(a)    (Cos(Wrap(a)))
