#include "nwos_internal.h"
#include "audio/audio.h"
#include "audio/game_sfx.h"

void cmd_audio(void)
{
    print("Supported audio drivers:\n");
    print("  Intel/AMD High Definition Audio (ThinkPad T14s Gen 1: Realtek ALC3287)\n");
    print("  AC'97\n");
    print("  Ensoniq ES1370\n");
    print("  Sound Blaster 16\n\n");

    if (!audio_init())
    {
        print_error("No supported audio device detected.\n");
        return;
    }

    print_success("Active audio backend: ");
    print(audio_backend_name());
    print("\n");
    const char* codec = audio_codec_name();
    if (codec)
    {
        print("Codec: ");
        print(codec);
        print("\n");
    }

    print("Volume: ");
    print_int(audio_volume());
    print("%\n");

    print("State: ");
    if (audio_player_active())
        print(audio_player_paused() ? "background paused\n" : "background playing\n");
    else
        print(audio_is_playing() ? "playing\n" : "idle\n");
}

void cmd_soundvolume(const char* args)
{
    while (*args == ' ' || *args == '\t') args++;

    if (*args == '\0')
    {
        print("Usage: soundvolume <0-100> (default ");
        print_int(AUDIO_VOLUME_DEFAULT);
        print(")\n");
        print("Current volume: ");
        print_int(audio_volume());
        print("%\n");
        return;
    }

    int value = atoi_simple(args);
    if (value < 0 || value > 100)
    {
        print_error("Invalid volume. Use a number from 0 to 100.\n");
        return;
    }

    audio_set_volume(value);
    print_success("Sound volume: ");
    print_int(value);
    print("%\n");

    if (!audio_init())
    {
        print_error("No supported audio device detected.\n");
        return;
    }

    audio_player_stop();
    if (!game_sfx_play(5))
        print_error("Could not play the test sound.\n");
}
