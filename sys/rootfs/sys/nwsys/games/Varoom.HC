// Varoom - desert racing in 3D.
// Drive the whole loop on the road without hitting the other cars.
//
// Compile (in this folder): holyc Varoom.HC -o bin/Varoom.nwo

#include "varoom/config.HC"
#include "varoom/track.HC"
#include "varoom/world.HC"
#include "varoom/car.HC"
#include "varoom/traffic.HC"
#include "varoom/player.HC"
#include "varoom/hud.HC"

U0 Frame()
{
    Update();
    if (Running == 1)
    {
        DrawScene();
        DrawHUD();
        Flush();
    }
    Sleep(20);
}

U0 main()
{
    BestSec = 99999;
    Cls();
    GrPrint(580, 350, YELLOW, "VAROOM");
    GrPrint(540, 375, WHITE, "building the desert...");
    Flush();
    BuildWorld();
    InitGame();
    Title();
    if (Menu() == 0)
    {
        Cls();
        return;
    }
    while (1)
    {
        InitGame();
        while (Running == 1)
            Frame();
        EndScreen();
        if (Menu() == 0)
        {
            Cls();
            return;
        }
    }
}
main;
