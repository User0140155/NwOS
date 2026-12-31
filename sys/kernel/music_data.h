#ifndef NWOS_MUSIC_DATA_H
#define NWOS_MUSIC_DATA_H

static const char* const nw_song_lines[] =
{
    "here is",
    "oh my kernel",
    "boot me up",
    "in the night",
    "the cursor blinks",
    "sing with me",
    "bytes are flying",
    "over the desert",
    "catch the fish",
    "one more time",
    "shine on, pixel",
    "hey, compiler",
    "no more panic",
    "free as memory",
    "boy kiss",
    "round and round",
    "hold on",
    "my little system",
    "yeah yeah",
    "last fish",
    "then today",
    "we gonna do this",
    "together we"
};

/* frequencies in Hz: C major pentatonic, two octaves */
static const unsigned short nw_song_notes[] =
{
    262, 294, 330, 392, 440, 523, 587, 659, 784, 880
};

#define NWOS_SONG_LINES ((int)(sizeof(nw_song_lines) / sizeof(nw_song_lines[0])))
#define NWOS_SONG_NOTES ((int)(sizeof(nw_song_notes) / sizeof(nw_song_notes[0])))

#endif
