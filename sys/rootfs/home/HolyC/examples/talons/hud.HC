// Talons: text, cursor, radar and menus.

I64 Choice;      // menu answer: 0 none, 1 fly, 2 exit

U0 OnFly()
{
    Choice = 1;
}

U0 OnExit()
{
    Choice = 2;
}

U0 DrawCursor()
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    GrLine(x, y, x + 12, y + 12, WHITE);
    GrLine(x, y, x + 8, y + 1, WHITE);
    GrLine(x, y, x + 1, y + 8, WHITE);
}

// small map: white = you, orange = fish
U0 DrawRadar()
{
    I64 i = 0;
    I64 left = GrWidth() - 160;
    I64 bottom = PANEL_H + 156;
    I64 x;
    I64 y;
    GrRect(left, PANEL_H + 12, 144, 144, 0x003040);
    while (i < FISH)
    {
        if (IsCaught(i) == 0)
            GrRect(left + FishX(i) * 144 / WORLD - 2,
                   bottom - FishY(i) * 144 / WORLD - 2, 5, 5, FISH_COLOR);
        i = i + 1;
    }
    x = left + PX / 16 * 144 / WORLD;
    y = bottom - PY / 16 * 144 / WORLD;
    GrRect(x - 3, y - 3, 7, 7, WHITE);
    GrLine(x, y, x + Forward3D(0) * 14 / 1024, y - Forward3D(1) * 14 / 1024, WHITE);
}

// the blue statistics bar across the whole screen
U0 DrawPanel()
{
    I64 w = GrWidth();
    I64 step = w / 5;
    GrRect(0, 0, w, PANEL_H, PANEL_BLUE);
    GrRect(0, PANEL_H, w, 3, WHITE);

    GrPrint(24, 14, WHITE, "FISH");
    GrInt(80, 14, YELLOW, FishCnt);
    GrPrint(104, 14, YELLOW, "/ 10");

    GrPrint(step + 24, 14, WHITE, "TIME");
    GrInt(step + 80, 14, YELLOW, Seconds);

    GrPrint(step * 2 + 24, 14, WHITE, "BEST");
    if (BestSec < 99999)
        GrInt(step * 2 + 80, 14, YELLOW, BestSec);
    else
        GrPrint(step * 2 + 80, 14, YELLOW, "-");

    GrPrint(step * 3 + 24, 14, WHITE, "ALTITUDE");
    GrInt(step * 3 + 112, 14, YELLOW, PZ / 16);

    GrPrint(step * 4 + 24, 14, WHITE, "SPEED");
    GrInt(step * 4 + 88, 14, YELLOW, SPEED);

    GrPrint(24, 36, WHITE, "Down: nose up   Up: nose down   Left/Right: roll");
    GrPrint(step * 4 + 24, 36, YELLOW, "FOV");
    GrInt(step * 4 + 64, 36, YELLOW, FOV);
    if (PZ / 16 < 110)
        GrPrint(step * 3 + 24, 36, YELLOW, "FISHING HEIGHT");
}

// TempleOS-style talons: the two transparent PNG legs drop into view
// as the bird swoops down to snatch a fish.
U0 DrawLegs()
{
    I64 alt = PZ / 16;
    I64 h = GrHeight();
    I64 size = LEG_SIZE * h / 480;
    I64 cx = GrWidth() / 2;
    I64 gap = size * 2 / 5;
    I64 t;
    I64 y;
    if (alt >= LEG_ALT)
        return;
    t = (LEG_ALT - alt) * 100 / (LEG_ALT - 40);
    if (t > 100)
        t = 100;
    y = (h + 10) + ((h - size + 16) - (h + 10)) * t / 100;

    GrImage(LEG_LEFT,  cx - gap - size / 2, y, size, size);
    GrImage(LEG_RIGHT, cx + gap - size / 2, y, size, size);
}

U0 DrawHUD()
{
    DrawLegs();
    DrawCursor();
    DrawPanel();
    DrawRadar();
}

U0 Box()
{
    GrRect(GrWidth() / 2 - 220, GrHeight() / 2 - 120, 440, 240, PANEL_BLUE);
}

// wait for a button click, Enter or Esc; 1 = fly
I64 Menu()
{
    I64 k;
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2 + 60;
    I64 shown = 0;
    Choice = 0;
    MouseCursor(1);
    while (Choice == 0)
    {
        GrButton(x - 170, y, 150, 36, OnFly, 0xFFCC33, "FLY (Enter)");
        GrButton(x + 20, y, 150, 36, OnExit, 0xCC3030, "EXIT (Esc)");
        if (shown == 0)
        {
            Flush();    // once: copying the screen every time makes the mouse blink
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
    GrPrint(x - 24, y - 100, YELLOW, "TALONS");
    GrPrint(x - 170, y - 66, WHITE, "Catch 10 fish in the river");
    GrPrint(x - 170, y - 44, WHITE, "Down: nose up, Up: nose down    A/D: turn flat");
    GrPrint(x - 170, y - 22, YELLOW, "FOV: [ ] adjust from 60 to 120 degrees");
    GrPrint(x - 170, y + 2, WHITE, "Swoop low (altitude < 110) over a fish");
    GrPrint(x - 170, y + 24, WHITE, "Trees are soft, hills are not!");
}

U0 EndScreen()
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    DrawScene();
    Box();
    if (Won == 1)
    {
        GrPrint(x - 60, y - 90, YELLOW, "ALL FISH CAUGHT");
        GrPrint(x - 90, y - 40, WHITE, "Time:");
        GrInt(x - 30, y - 40, WHITE, Seconds);
        GrPrint(x - 90, y - 15, WHITE, "Best:");
        GrInt(x - 30, y - 15, WHITE, BestSec);
    }
    else
    {
        if (Crash == 1)
            GrPrint(x - 28, y - 90, 0xFF8060, "CRASHED");
        if (Crash == 0)
            GrPrint(x - 24, y - 90, WHITE, "LANDED");
        GrPrint(x - 90, y - 40, WHITE, "Fish caught:");
        GrInt(x + 20, y - 40, YELLOW, FishCnt);
    }
}
