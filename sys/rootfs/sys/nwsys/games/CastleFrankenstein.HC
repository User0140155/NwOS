// CastleFrankenstein - first person shooter in the spirit of the TempleOS
// game. Find and destroy the 10 pink monsters hiding in the castle.
//
// Compile (in this folder): holyc CastleFrankenstein.HC -o bin/CastleFrankenstein.nwo

#include "castle/config.HC"
#include "castle/map.HC"
#include "castle/monsters.HC"
#include "castle/player.HC"
#include "castle/hud.HC"

U0 Frame()
{
    Update();
    if (Running == 1)
    {
        DrawScene();
        DrawHUD();
        Flush();
    }
    Sleep(10);
}

U0 main()
{
    I64 again;
    BestMs = 9999000;
    MouseCursor(0);
    Cls();
    GrPrint(GrWidth() / 2 - 100, GrHeight() / 2, GREEN, "building the castle...");
    Flush();
    BuildCastle();
    InitGame();
    again = Dialog(0);
    while (again == 1)
    {
        InitGame();
        while (Running == 1)
            Frame();
        again = 0;
        if (Won == 1 || Health == 0)
            again = Dialog(1);
    }
    Snd(SND_STOP);
    Cls();
}
main;
