// Talons - 3D flight game inspired by TempleOS "Talons".
// You are a bird of prey: follow the river, swoop down and snatch 10 fish.
//
// Compile (in this folder): holyc Talons.HC -o bin/Talons.nwo

#include "talons/config.HC"
#include "talons/music.HC"
#include "talons/world.HC"
#include "talons/fish.HC"
#include "talons/bird.HC"
#include "talons/hud.HC"

U0 Frame()
{
    HandleInput();
    Update();
    if (Running == 1)
    {
        DrawScene();
        DrawHUD();
        MusicTick();
        Flush();
    }
    else
        MusicStop();
    Sleep(30);
}

U0 main()
{
    BestSec = 99999;
    Cls();
    GrPrint(580, 350, 0xFFCC33, "TALONS");
    GrPrint(540, 375, 0xFFFFFF, "building the valley...");
    Flush();
    BuildWorld();
    InitGame();
    Title();
    if (Menu() == 0)
    {
        MusicStop();
        Cls();
        return;
    }
    while (1)
    {
        InitGame();
        MusicStart();
        while (Running == 1)
            Frame();
        EndScreen();
        if (Menu() == 0)
        {
            MusicStop();
            Cls();
            return;
        }
    }
}
main;
