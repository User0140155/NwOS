#include <stdint.h>
#include "audio.h"
#include "game_sfx.h"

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

void game_sfx_service(void)
{
    if (!sfx_active) return;
    audio_service();
    if (!audio_is_playing()) sfx_active = 0;
}

void game_sfx_stop(void)
{
    if (!sfx_active) return;
    audio_stop();
    sfx_active = 0;
}
