/* F7 random words and the Shift+F7 song, in the spirit of TempleOS. */
#include "nwos_internal.h"
#include "audio/audio.h"
#include "words_data.h"
#include "music_data.h"
#include "godkeys.h"

#define SONG_RATE    22050u
#define SONG_TONE_MS 450u
#define SONG_SAMPLES (SONG_RATE * SONG_TONE_MS / 1000u)

unsigned long long timer_ms(void);

static uint8_t song_wav[44u + SONG_SAMPLES * 2u];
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

/* a soft triangle wave that fades out, as a mono 16-bit WAV */
static void song_make_tone(uint32_t freq)
{
    uint32_t data = SONG_SAMPLES * 2u;
    uint32_t phase = 0, step = (uint32_t)(((uint64_t)freq << 32) / SONG_RATE);
    uint32_t i;
    const char* tags = "RIFF....WAVEfmt ";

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

    for (i = 0; i < SONG_SAMPLES; i++)
    {
        int32_t t = (int32_t)(phase >> 16);                 /* 0..65535 */
        int32_t tri = (t < 32768 ? t : 65535 - t) - 16384;  /* -16384..16383 */
        int32_t fade = (int32_t)(SONG_SAMPLES - i);
        int32_t attack = i < 200u ? (int32_t)i : 200;
        int32_t v = (int32_t)((int64_t)tri * fade / (int32_t)SONG_SAMPLES * attack / 200);

        put_le(song_wav + 44 + i * 2u, (uint32_t)v & 0xFFFFu, 2);
        phase += step;
    }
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

void godkeys_song(void)
{
    int column = 0;

    audio_player_stop();
    print("~ NwOS song (press any key to stop) ~\n");

    for (;;)
    {
        const char* line = nw_song_lines[god_random((uint32_t)NWOS_SONG_LINES)];
        uint32_t freq = nw_song_notes[god_random((uint32_t)NWOS_SONG_NOTES)];
        uint32_t beat = 500u + god_random(501u);     /* 0.5 - 1 second */
        uint64_t start = timer_ms();
        int speaker = 0, len = 0, stop = 0;

        song_make_tone(freq);
        if (!audio_play_wav(song_wav, (uint32_t)sizeof(song_wav)))
        {
            speaker_on(freq);
            speaker = 1;
        }

        while (line[len]) len++;
        if (column && column + len + 2 > 64)
        {
            print("\n");
            column = 0;
        }
        print(line);
        print("  ");
        column += len + 2;
        terminal_flush_output();

        while (timer_ms() - start < beat)
        {
            int key = keyboard_pollkey();

            if (key != KEY_NONE || keyboard_take_ctrl_c())
            {
                stop = 1;
                break;
            }
            audio_service();
            if (speaker && timer_ms() - start >= SONG_TONE_MS)
            {
                speaker_off();
                speaker = 0;
            }
            __asm__ volatile ("pause");
        }

        if (speaker)
            speaker_off();
        if (stop)
            break;
    }

    audio_stop();
    print("\n");
}
