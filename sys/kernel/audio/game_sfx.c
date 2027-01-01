#include <stdint.h>
#include "audio.h"
#include "game_sfx.h"

extern unsigned long long timer_ms(void);

#define SFX_RATE        22050u
#define SFX_MAX_FRAMES  (SFX_RATE * 7u / 10u)

typedef struct {
    int ms;
    int from, to;       /* tone sweep, Hz */
    int noise;          /* 0..256: share of noise in the mix */
    int steps;          /* > 1: jump between that many notes instead of sliding */
    int note;           /* 1: soft triangle wave with quick attack (musical note) */
} sfx_t;

static const sfx_t sfx_table[] = {
    { 130,  320,   60, 200, 0, 0 },   /* shot   */
    { 110,  520,  240,  60, 0, 0 },   /* hit    */
    { 420,  330,   55,  90, 0, 0 },   /* die    */
    { 220,  150,   90,  50, 0, 0 },   /* hurt   */
    { 180,  660, 1320,   0, 3, 0 },   /* pickup */
    { 650,  440,  880,   0, 4, 0 },   /* win    */
    { 650,  330,  110,   0, 4, 0 },   /* lose   */
    /* Song notes, one octave down: C3 D3 E3 G3 A3 C4 D4 E4 G4 A4 */
    { 150,  131,  131,   0, 0, 1 },
    { 150,  147,  147,   0, 0, 1 },
    { 150,  165,  165,   0, 0, 1 },
    { 150,  196,  196,   0, 0, 1 },
    { 150,  220,  220,   0, 0, 1 },
    { 150,  262,  262,   0, 0, 1 },
    { 150,  294,  294,   0, 0, 1 },
    { 150,  330,  330,   0, 0, 1 },
    { 150,  392,  392,   0, 0, 1 },
    { 150,  440,  440,   0, 0, 1 },
};

/* ---- TempleOS PC-speaker sound ----
   TempleOS drives the PIT as a 50% square wave at
   Ona2Freq(ona) = 440.0/32 * 2^(ona/12), with ona 60 = A440 and 0 = rest.
   Play() strings use the default MusicSettingsRst() values: tempo 2.5
   quarter notes/sec (a quarter note = 400 ms), staccato_factor 0.9,
   octave 4, note_len 1.0. */

#define SONG_MAX_NOTES  512

typedef struct {
    int ona;
    int on_ms;
    int off_ms;
} song_note_t;

static song_note_t song_notes[SONG_MAX_NOTES];
static int song_note_count;
static int song_pos;
static unsigned long long song_next_ms;
static int song_running;
static int song_muted;

/* 65536 * 2^(n/12) for n = 0..11 */
static const unsigned int ona_semi[12] = {
    65536u, 69437u, 73574u, 77974u, 82628u, 87565u,
    92799u, 98356u, 104249u, 110508u, 117172u, 124202u
};

/* Frequency in milli-Hz: 440000 * 2^((ona-60)/12) */
static unsigned int ona_freq_mhz(int ona)
{
    int k, oct, semi;
    unsigned long long f;

    if (ona <= 0 || ona > 127)
        return 0;

    k = ona - 60;
    oct = k / 12;
    semi = k % 12;
    if (semi < 0)
    {
        semi += 12;
        oct--;
    }
    f = (440000ULL * ona_semi[semi]) >> 16;
    if (oct > 0)
        f <<= oct;
    else if (oct < 0)
        f >>= -oct;
    if (f > 10000000ULL)
        f = 10000000ULL;                /* stay below half of SFX_RATE */
    return (unsigned int)f;
}

static uint8_t sfx_wav[44 + SFX_MAX_FRAMES * 2u];
static int sfx_active;

static void put32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static uint32_t sfx_build(const sfx_t* s)
{
    static const char head[] =
        "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data\0\0\0\0";
    uint32_t frames = SFX_RATE * (uint32_t)s->ms / 1000u;
    uint32_t phase = 0, seed = 2463534242u, i;
    uint32_t note_step = (uint32_t)(((uint64_t)(s->from > 0 ? s->from : 1) << 32) / SFX_RATE);
    int noise = 0;

    if (frames > SFX_MAX_FRAMES) frames = SFX_MAX_FRAMES;
    for (i = 0; i < 44; i++) sfx_wav[i] = (uint8_t)head[i];
    put32(sfx_wav + 4, 36u + frames * 2u);
    put32(sfx_wav + 24, SFX_RATE);
    put32(sfx_wav + 28, SFX_RATE * 2u);
    put32(sfx_wav + 40, frames * 2u);

    for (i = 0; i < frames; i++)
    {
        uint32_t pos = i;
        int freq, tone, v;

        if (s->note)
        {
            /* soft triangle note: quick attack, gentle fade, no noise */
            int32_t t = (int32_t)(phase >> 16);             /* 0..65535 */
            int32_t tri = (t < 32768 ? t : 65535 - t) - 16384;
            int32_t attack = i < 110u ? (int32_t)i : 110;

            v = (int)((int64_t)tri * (int)(frames - i) / (int)frames * attack / 110);
            phase += note_step;
        }
        else
        {
            if (s->steps > 1)
                pos = (i * (uint32_t)s->steps / frames) * frames / (uint32_t)(s->steps - 1);
            if (pos > frames) pos = frames;
            freq = s->from + (int)((int64_t)(s->to - s->from) * pos / frames);
            phase += (uint32_t)freq * 65536u / SFX_RATE;
            tone = (phase & 0x8000u) ? 9000 : -9000;        /* square wave */
            if ((i & 3u) == 0)
            {
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                noise = (int)(seed % 24000u) - 12000;
            }
            v = (tone * (256 - s->noise) + noise * s->noise) / 256;
            v = v * (int)(frames - i) / (int)frames;        /* fade out */
        }
        sfx_wav[44 + i * 2] = (uint8_t)v;
        sfx_wav[45 + i * 2] = (uint8_t)(v >> 8);
    }
    return 44u + frames * 2u;
}

/* One PC-speaker square-wave note, ms milliseconds long. */
static uint32_t sfx_tone_build(int ona, int ms)
{
    static const char head[] =
        "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data\0\0\0\0";
    uint32_t frames = SFX_RATE * (uint32_t)ms / 1000u;
    uint32_t step, phase = 0, i;
    unsigned int freq_mhz = ona_freq_mhz(ona);
    int fade = (int)(SFX_RATE / 2000u);      /* 0.5 ms anti-click ramp */

    if (!freq_mhz) return 0;
    if (frames > SFX_MAX_FRAMES) frames = SFX_MAX_FRAMES;
    step = (uint32_t)(((uint64_t)freq_mhz * 65536ULL) / (SFX_RATE * 1000ULL));
    if (step == 0) step = 1;

    for (i = 0; i < 44; i++) sfx_wav[i] = (uint8_t)head[i];
    put32(sfx_wav + 4, 36u + frames * 2u);
    put32(sfx_wav + 24, SFX_RATE);
    put32(sfx_wav + 28, SFX_RATE * 2u);
    put32(sfx_wav + 40, frames * 2u);

    for (i = 0; i < frames; i++)
    {
        int amp = 9000;
        int v;

        if ((int)i < fade) amp = amp * (int)i / fade;
        else if ((int)(frames - 1 - i) < fade)
            amp = amp * (int)(frames - 1 - i) / fade;
        v = (phase < 32768u) ? amp : -amp;
        sfx_wav[44 + i * 2] = (uint8_t)v;
        sfx_wav[45 + i * 2] = (uint8_t)(v >> 8);
        phase += step;
        if (phase >= 65536u) phase -= 65536u;
    }
    return 44u + frames * 2u;
}

/* Silence the current note without touching the song queue. */
static void sfx_silence(void)
{
    if (!sfx_active) return;
    audio_stop();
    sfx_active = 0;
}

static int sfx_tone(int ona, int ms)
{
    uint32_t size;

    if (ona <= 0)
    {
        sfx_silence();
        return 0;
    }
    if (audio_player_active())          /* do not cut off the user's music */
        return 0;
    size = sfx_tone_build(ona, ms);
    if (!size) return 0;
    sfx_active = audio_play_wav(sfx_wav, size);
    return sfx_active;
}

int game_sfx_play(int id)
{
    uint32_t size;

    if (id == SFX_STOP)
    {
        game_sfx_stop();
        return 0;
    }
    if (id < 1 || id > (int)(sizeof(sfx_table) / sizeof(sfx_table[0])))
        return 0;
    if (audio_player_active())          /* do not cut off the user's music */
        return 0;
    size = sfx_build(&sfx_table[id - 1]);
    sfx_active = audio_play_wav(sfx_wav, size);
    return sfx_active;
}

/* TempleOS Snd(ona): holds the note until Snd(0) / another SndOna() call. */
int game_sfx_ona(int ona)
{
    return sfx_tone(ona, 700);
}

static void song_add(int ona, int on_ms, int off_ms)
{
    if (song_note_count >= SONG_MAX_NOTES)
        return;
    song_notes[song_note_count].ona = ona;
    song_notes[song_note_count].on_ms = on_ms;
    song_notes[song_note_count].off_ms = off_ms;
    song_note_count++;
}

/* TempleOS Play() notation parser (see Adam/Snd/SndMusic.HC).
   Octave digits and w/h/q/e/s/t/. durations persist across notes. */
static void song_parse(const char* st)
{
    static const int note_map[7] = { 0, 2, 3, 5, 7, 8, 10 }; /* A..G */
    int octave = 4;
    int note_len = 1000;            /* thousandths of a quarter note */
    int tie = 0;

    while (*st)
    {
        char ch = *st;

        if (ch == '(')
        {
            tie = 1;
            st++;
            continue;
        }
        if (ch == 'M')              /* meter, e.g. M3/4 */
        {
            st++;
            while (*st == 'M') st++;
            if (*st >= '0' && *st <= '9') st++;
            if (*st == '/') st++;
            if (*st >= '0' && *st <= '9') st++;
            continue;
        }
        if (ch >= '0' && ch <= '9')
        {
            while (*st >= '0' && *st <= '9')
            {
                octave = *st - '0';
                st++;
            }
            continue;
        }
        if (ch == 'w' || ch == 'h' || ch == 'q' ||
            ch == 'e' || ch == 's' || ch == 't' || ch == '.')
        {
            switch (*st++)
            {
                case 'w': note_len = 4000; break;
                case 'h': note_len = 2000; break;
                case 'q': note_len = 1000; break;
                case 'e': note_len = 500; break;
                case 's': note_len = 250; break;
                case 't': note_len = 2 * note_len / 3; break;
                case '.': note_len = 3 * note_len / 2; break;
            }
            continue;
        }

        {
            int ona = 0;
            int d_ms, on_ms, off_ms;

            if (ch >= 'A' && ch <= 'G')
            {
                int note = note_map[ch - 'A'];
                int oct = octave;
                st++;
                if (*st == 'b')
                {
                    note--;
                    if (note == 2) oct--;
                    st++;
                }
                else if (*st == '#')
                {
                    note++;
                    if (note == 3) oct++;
                    st++;
                }
                ona = (note < 3) ? (oct + 1) * 12 + note : oct * 12 + note;
                if (ona < 1 || ona > 127) ona = 0;
            }
            else
            {
                st++;               /* R or unknown character: rest */
            }

            /* 400 ms per quarter note at tempo 2.5, 90% staccato */
            d_ms = note_len * 2 / 5;
            if (d_ms < 10) d_ms = 10;
            if (tie)
            {
                on_ms = d_ms;
                off_ms = 0;
                tie = 0;
            }
            else
            {
                on_ms = d_ms * 9 / 10;
                off_ms = d_ms - on_ms;
            }
            song_add(ona, on_ms, off_ms);
        }
    }
}

/* Queue one Play() phrase; repeats the whole queue forever.
   An empty/zero argument stops the song. */
int game_sfx_phrase(const char* notation)
{
    if (!notation || !*notation)
    {
        game_sfx_stop();
        return 0;
    }
    if (!song_running)
    {
        song_note_count = 0;
        song_pos = 0;
    }
    song_parse(notation);
    if (!song_note_count) return 0;
    if (!song_running)
    {
        song_running = 1;
        song_muted = 0;
        song_next_ms = timer_ms();
    }
    return 1;
}

/* TempleOS music.mute: skips song notes without touching one-shot SndOna() SFX. */
void game_sfx_mute(int mute)
{
    song_muted = mute != 0;
}

void game_sfx_service(void)
{
    if (song_running && song_note_count > 0)
    {
        unsigned long long now = timer_ms();

        if (now > song_next_ms + 2000ULL)
            song_next_ms = now;
        while (now >= song_next_ms)
        {
            song_note_t* n = &song_notes[song_pos];
            if (!song_muted)
                sfx_tone(n->ona, n->on_ms);
            song_next_ms += (unsigned)(n->on_ms + n->off_ms);
            song_pos++;
            if (song_pos >= song_note_count)
                song_pos = 0;
        }
    }
    if (!sfx_active) return;
    audio_service();
    if (!audio_is_playing()) sfx_active = 0;
}

void game_sfx_stop(void)
{
    song_running = 0;
    song_muted = 0;
    song_note_count = 0;
    song_pos = 0;
    sfx_silence();
}
