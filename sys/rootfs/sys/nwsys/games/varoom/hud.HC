// Varoom: panel, map and menus.

I64 Choice;      // menu answer: 0 none, 1 drive, 2 exit

U0 OnDrive()
{
    Choice = 1;
}

U0 OnExit()
{
    Choice = 2;
}

// the map in its own colours: grey desert, yellow road, cyan you, magenta cars
U0 DrawMap()
{
    I64 left = GrWidth() - 148;
    I64 bottom = PANEL_H + 252;
    I64 i = 0;
    I64 x;
    I64 y;
    GrRect(left, PANEL_H + 12, 136, 240, 0x909090);
    while (i < 90)
    {
        TrackPoint(i * TRACK / 90);
        GrRect(left + 8 + TX / 32 - 2, bottom - 4 - TY / 32 - 2, 5, 5, 0xFFFF40);
        i = i + 1;
    }
    i = 0;
    while (i < GATES)
    {
        if (((Gates >> i) & 1) == 1)
        {
            TrackPoint(i * TRACK / GATES);
            GrRect(left + 8 + TX / 32 - 2, bottom - 4 - TY / 32 - 2, 5, 5, 0x30B030);
        }
        i = i + 1;
    }
    i = 0;
    while (i < CARS)
    {
        TrafficPoint(i);
        GrRect(left + 8 + TX / 32 - 2, bottom - 4 - TY / 32 - 2, 5, 5, 0xFF40FF);
        i = i + 1;
    }
    x = left + 8 + PX / 16 / 32;
    y = bottom - 4 - PY / 16 / 32;
    x = Clamp(x, left + 3, left + 132);
    y = Clamp(y, PANEL_H + 15, bottom - 4);
    GrRect(x - 3, y - 3, 7, 7, 0x00FFFF);
}

U0 DrawPanel()
{
    I64 w = GrWidth();
    I64 step = w / 4;
    GrRect(0, 0, w, PANEL_H, PANEL_BLUE);
    GrRect(0, PANEL_H, w, 3, WHITE);

    GrPrint(24, 14, WHITE, "TIME");
    GrInt(80, 14, YELLOW, Seconds);

    GrPrint(step + 24, 14, WHITE, "BEST");
    if (BestSec < 99999)
        GrInt(step + 80, 14, YELLOW, BestSec);
    else
        GrPrint(step + 80, 14, YELLOW, "-");

    GrPrint(step * 2 + 24, 14, WHITE, "ROAD %");
    GrInt(step * 2 + 96, 14, YELLOW, GateCnt * 100 / GATES);

    GrPrint(step * 3 + 24, 14, WHITE, "SPEED");
    GrInt(step * 3 + 88, 14, YELLOW, Speed * 6);

    GrPrint(24, 36, WHITE, "Up: gas   Down: brake   Left/Right: steer   Space: drift   Esc: quit");
    if (Drift == 1)
        GrPrint(step * 3 + 24, 36, 0xFF60FF, "DRIFT!");
    else if (Road == 0)
        GrPrint(step * 3 + 24, 36, YELLOW, "OFF ROAD");
}

U0 DrawHUD()
{
    DrawPanel();
    DrawMap();
}

U0 Box()
{
    GrRect(GrWidth() / 2 - 220, GrHeight() / 2 - 140, 440, 240, PANEL_BLUE);
}

// wait for a button click, Enter or Esc; 1 = drive
I64 Menu()
{
    I64 k;
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2 + 40;
    I64 shown = 0;
    Choice = 0;
    MouseCursor(1);
    while (Choice == 0)
    {
        GrButton(x - 170, y, 150, 36, OnDrive, 0xFFCC33, "DRIVE (Enter)");
        GrButton(x + 20, y, 150, 36, OnExit, 0xCC3030, "EXIT (Esc)");
        if (shown == 0)
        {
            Flush();
            shown = 1;
        }
        k = PollKey();
        if (k == KEY_ENTER)
            Choice = 1;
        if (k == KEY_ESC)
            Choice = 2;
        Sleep(15);
    }
    MouseCursor(0);
    if (Choice == 1)
        return 1;
    return 0;
}

U0 Title()
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    DrawScene();
    Box();
    GrPrint(x - 24, y - 120, YELLOW, "VAROOM");
    GrPrint(x - 170, y - 86, WHITE, "Drive the whole loop on the road");
    GrPrint(x - 170, y - 64, WHITE, "Do not hit the other cars");
    GrPrint(x - 170, y - 42, WHITE, "Sand does not count and slows you down");
    GrPrint(x - 170, y - 20, WHITE, "Hold Space in a bend to drift");
}

U0 EndScreen()
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    DrawScene();
    Box();
    if (Won == 1)
    {
        GrPrint(x - 52, y - 110, YELLOW, "LAP COMPLETE");
        GrPrint(x - 90, y - 60, WHITE, "Time:");
        GrInt(x - 30, y - 60, WHITE, Seconds);
        GrPrint(x - 90, y - 35, WHITE, "Best:");
        GrInt(x - 30, y - 35, WHITE, BestSec);
    }
    else
    {
        if (Crash == 1)
            GrPrint(x - 28, y - 110, 0xFF8060, "CRASH!");
        else
            GrPrint(x - 24, y - 110, WHITE, "STOPPED");
        GrPrint(x - 90, y - 60, WHITE, "Road %:");
        GrInt(x - 10, y - 60, YELLOW, GateCnt * 100 / GATES);
        GrPrint(x - 90, y - 35, WHITE, "Time:");
        GrInt(x - 30, y - 35, WHITE, Seconds);
    }
}
