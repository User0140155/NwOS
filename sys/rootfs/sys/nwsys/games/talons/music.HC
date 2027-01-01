U0 MusicStart()
{
    Play(0);
    Play("5eCGFsD4A5e.C4sG5eGDqCDeGsGG4qG");
    Play("5eCGFsD4A5e.C4sG5eGDqCDeGsGG4qG");
    Play("5eGECGC4A5FCsC4B5C4B5e.GsG4qGB");
    Play("5eGECGC4A5FCsC4B5C4B5e.GsG4qGB");
}

U0 MusicStop()
{
    Play(0);
}
U0 SndFish()
{
    SongMute(1);
    SndOna(ONA_FISH);
    Sleep(200);
    SndOna(ONA_REST);
    SongMute(0);
}

U0 SndCrash()
{
    SongMute(1);
    SndOna(ONA_BEEP);
    Sleep(500);
    SndOna(ONA_REST);
    Sleep(200);
    SongMute(0);
}
