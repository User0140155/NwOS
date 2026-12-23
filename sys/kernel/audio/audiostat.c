#include "nwos_internal.h"
#include "audio/audio.h"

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

    print("State: ");
    if (audio_player_active())
        print(audio_player_paused() ? "background paused\n" : "background playing\n");
    else
        print(audio_is_playing() ? "playing\n" : "idle\n");
}
