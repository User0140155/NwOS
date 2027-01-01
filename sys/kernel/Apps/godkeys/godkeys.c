#include "nwos_internal.h"
#include "audio/audio.h"
#include "words_data.h"
#include "music_data.h"
#include "godkeys.h"

#define SONG_RATE    22050u
#define NOTE_MAX_MS  400u
#define NOTE_SAMPLES (SONG_RATE * NOTE_MAX_MS / 1000u)
#define TICKS_BEAT   12        /* a quarter note; divides by 2, 3 and 4 */
#define MEASURE_MAX  (8 * 4)   /* 8 beats of sixteenths */
/* TempleOS tempo: 2.5 quarters a second, so a tick is 100/3 ms */
#define TICKS_MS(t)  ((uint32_t)(t) * 100u / 3u)

unsigned long long timer_ms(void);

static uint8_t song_wav[44u + NOTE_SAMPLES * 2u];
static uint32_t god_state = 0x2545F491u;

/* The moment of the key press is the source of randomness. */
static uint32_t god_random(uint32_t bound)
{
    uint32_t lo, hi;

    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    god_state ^= lo + (hi << 7) + (uint32_t)timer_ms();
    god_state ^= god_state << 13;
    god_state ^= god_state >> 17;
    god_state ^= god_state << 5;
    if (god_state == 0)
        god_state = 0x2545F491u;
    return bound ? god_state % bound : 0;
}

int godkeys_kind(int key, uint8_t modifiers)
{
    int shift = (modifiers & (KEY_MOD_LSHIFT | KEY_MOD_RSHIFT)) != 0;
    int alt = (modifiers & (KEY_MOD_LALT | KEY_MOD_RALT)) != 0;

    if (key == KEY_F7)
        return shift ? GODKEY_SONG : GODKEY_WORDS;
    if (alt && (key == '7' || key == '&'))
        return GODKEY_WORDS;
    if (alt && (key == '8' || key == '*'))
        return GODKEY_SONG;
    return GODKEY_NONE;
}

void godkeys_phrase(char* out, int cap)
{
    int fragments = 2 + (int)god_random(2);
    int n = 0, i;

    if (cap <= 1)
    {
        if (cap == 1) out[0] = '\0';
        return;
    }
    for (i = 0; i < fragments && NWOS_WORD_COUNT > 0; i++)
    {
        const char* w = nw_words[god_random((uint32_t)NWOS_WORD_COUNT)];
        int len = 0;

        while (w[len]) len++;
        if (n + len + 1 >= cap)        /* only whole fragments */
            break;
        while (*w) out[n++] = *w++;
        out[n++] = ' ';
    }
    out[n] = '\0';
}

static void put_le(uint8_t* at, uint32_t value, int bytes)
{
    int i;
    for (i = 0; i < bytes; i++)
        at[i] = (uint8_t)(value >> (8 * i));
}

/* A square wave, which is what the TempleOS PC speaker plays. */
static uint32_t song_make_tone(uint32_t freq_x16, uint32_t ms)
{
    uint32_t samples = SONG_RATE * ms / 1000u;
    uint32_t data, phase = 0, step, i;
    const char* tags = "RIFF....WAVEfmt ";

    if (samples > NOTE_SAMPLES) samples = NOTE_SAMPLES;
    data = samples * 2u;
    step = (uint32_t)(((uint64_t)freq_x16 << 28) / SONG_RATE);

    for (i = 0; i < 16u; i++) song_wav[i] = (uint8_t)tags[i];
    put_le(song_wav + 4, 36u + data, 4);
    put_le(song_wav + 16, 16u, 4);
    put_le(song_wav + 20, 1u, 2);               /* PCM */
    put_le(song_wav + 22, 1u, 2);               /* mono */
    put_le(song_wav + 24, SONG_RATE, 4);
    put_le(song_wav + 28, SONG_RATE * 2u, 4);
    put_le(song_wav + 32, 2u, 2);
    put_le(song_wav + 34, 16u, 2);
    song_wav[36] = 'd'; song_wav[37] = 'a'; song_wav[38] = 't'; song_wav[39] = 'a';
    put_le(song_wav + 40, data, 4);

    for (i = 0; i < samples; i++)
    {
        int32_t v = (phase & 0x80000000u) ? -5000 : 5000;

        put_le(song_wav + 44 + i * 2u, (uint32_t)v & 0xFFFFu, 2);
        phase += step;
    }
    return 44u + data;
}

/* PC speaker, for machines without a supported sound card */
static void speaker_on(uint32_t freq)
{
    uint32_t div = 1193182u / freq;

    port_outb(0x43, 0xB6);
    port_outb(0x42, (unsigned char)(div & 0xFF));
    port_outb(0x42, (unsigned char)(div >> 8));
    port_outb(0x61, (unsigned char)(port_inb(0x61) | 3));
}

static void speaker_off(void)
{
    port_outb(0x61, (unsigned char)(port_inb(0x61) & ~3));
}

typedef struct
{
    uint16_t freq_x16;   /* Hz * 16 */
    uint8_t  ticks;
} god_note_t;

/* k/2 = 0..7: G4 A4 B4 C5 D5 E5 F5 G5 */
static const uint16_t god_scale_x16[8] =
{
    6272, 7040, 7902, 8372, 9397, 10548, 11175, 12544
};

static void god_note(god_note_t* out, int* n, uint8_t ticks)
{
    out[*n].freq_x16 = god_scale_x16[god_random(16u) / 2u];
    out[*n].ticks = ticks;
    (*n)++;
}

static int god_measure(god_note_t* out)
{
    int n = 0, beat, i;

    for (beat = 0; beat < 8; beat++)
    {
        /* {q, q, e e, triplet, s s s s}: god_normal_songs */
        switch (god_random(5u))
        {
            case 2:
                for (i = 0; i < 2; i++) god_note(out, &n, TICKS_BEAT / 2);
                break;
            case 3:
                for (i = 0; i < 3; i++) god_note(out, &n, TICKS_BEAT / 3);
                break;
            case 4:
            {
                int first = n;

                god_note(out, &n, TICKS_BEAT / 4);
                god_note(out, &n, TICKS_BEAT / 4);
                out[n++] = out[first];          /* k k2 k k2 */
                out[n++] = out[first + 1];
                break;
            }
            default:
                god_note(out, &n, TICKS_BEAT);
                break;
        }
    }
    return n;
}

/* Waits until `until` (ms); 1 = a key was pressed. */
static int song_wait(uint64_t until)
{
    while (timer_ms() < until)
    {
        if (keyboard_pollkey() != KEY_NONE || keyboard_take_ctrl_c())
            return 1;
        audio_service();
        __asm__ volatile ("pause");
    }
    return 0;
}

void godkeys_song(void)
{
    god_note_t notes[2][MEASURE_MAX];
    const char* words[2][4];
    int count[2], part, i, w, stop = 0;
    uint8_t old_color = text_color;
    uint64_t start;
    uint32_t ticks = 0;

    audio_player_stop();
    for (part = 0; part < 2; part++)
    {
        count[part] = god_measure(notes[part]);
        for (w = 0; w < 4; w++)
            words[part][w] = nw_song_lines[god_random((uint32_t)NWOS_SONG_LINES)];
    }

    set_color(TERM_COLOR_LIGHT_GREEN);
    print("<Song>  (press any key to stop)\n");
    terminal_flush_output();
    (void)audio_init();                 /* do not count card setup as music */
    start = timer_ms();

    for (part = 0; part < 4 && !stop; part++)
    {
        int m = part / 2;               /* A A B B */
        uint32_t measure_ticks = 0;

        w = 0;
        for (i = 0; i < count[m] && !stop; i++)
        {
            const god_note_t* note = &notes[m][i];
            uint32_t on_ms = TICKS_MS(note->ticks) * 9u / 10u;
            uint32_t freq = note->freq_x16 / 16u;
            int speaker = 0;

            if (measure_ticks >= (uint32_t)w * 2u * TICKS_BEAT && w < 4)
            {
                print(words[m][w]);     /* a phrase every two beats */
                print(w == 3 ? "\n" : "  ");
                terminal_flush_output();
                w++;
            }

            if (!audio_play_wav(song_wav, song_make_tone(note->freq_x16, on_ms)))
            {
                speaker_on(freq);
                speaker = 1;
            }
            stop = song_wait(start + TICKS_MS(ticks) + on_ms);
            if (speaker)
                speaker_off();

            ticks += note->ticks;
            measure_ticks += note->ticks;
            if (!stop)
                stop = song_wait(start + TICKS_MS(ticks));
        }
    }

    audio_stop();
    print("\n");
    set_color(old_color);
}
