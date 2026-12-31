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

#define FOV_MIN      60
#define FOV_MAX      120
#define FOV_DEFAULT  120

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

// Snd() ids: 0 = silence, 8..17 = low C major pentatonic notes (C3..A4)
#define SOUND_REST   0
#define SOUND_ONE    8
#define SOUND_TWO    9
#define SOUND_THREE  10
#define SOUND_FOUR   11
#define SOUND_FIVE   12
#define SOUND_SIX    13
#define SOUND_SEVEN  14
#define SOUND_EIGHT  15
#define SOUND_NINE   16
#define SOUND_TEN    17
#define SOUND_COUNT  10

#define MUSIC_GAP_MIN 90         // ms between random notes
#define MUSIC_GAP_VAR 61         // + 0..60 -> 90..150 ms

// talons (legs) appear while swooping down toward the river
#define LEG_ALT      220         // start showing below this altitude
#define LEG_SIZE     240         // sprite size on screen (at 480p)
#define LEG_LEFT     "/sys/nwsys/games/talons/LEG_TALONS_LEFT.png"
#define LEG_RIGHT    "/sys/nwsys/games/talons/LEG_TALONS_RIGHT.png"

#define SINE(a)      (Sin(Wrap(a)))
#define COSINE(a)    (Cos(Wrap(a)))

I64 Wrap(I64 a)
{
    a = a % 360;
    if (a < 0)
        a = a + 360;
    return a;
}
