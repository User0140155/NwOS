// Talons - flight game inspired by TempleOS "Talons".
// You are a bird of prey. Fly low and snatch 10 fish; the best time is kept.
// Red tiles = ground that is too high for your current altitude.
//
// NwOS HolyC notes: Sin()/Cos() take integer degrees and return value * 256,
// so all maths here is integer / fixed point.
//
// NOTE: graphics colors are 24-bit RGB (0xRRGGBB); small numbers like 15 are
// almost black.
//
// Compile: holyc Talons.HC -o bin/Talons.nwo

I64 PX;       // bird position * 16 (fixed point), world is 640 x 480
I64 PY;
I64 Heading;  // degrees, 0 = east
I64 Alt;      // altitude
I64 Ground;   // terrain height under the bird
I64 Agl;      // altitude above ground
I64 Caught;   // bit mask of caught fish
I64 FishCnt;
I64 Ticks;    // frames since start
I64 BestTicks;
I64 Running;
I64 Won;
I64 Key;

I64 Ang(I64 a)
{
    a = a % 360;
    if (a < 0)
        a = a + 360;
    return a;
}

I64 Elevation(I64 x, I64 y)
{
    I64 e = 0;
    e = e + Sin(Ang(x * 7 / 10 + y * 3 / 10)) * 42 / 256;
    e = e + Cos(Ang(y / 2 - x / 5)) * 34 / 256;
    e = e + Sin(Ang((x + y) * 13 / 100)) * 66 / 256;
    e = e + Cos(Ang((x - y) * 21 / 100)) * 18 / 256;
    return e - 30;
}

I64 FishX(I64 i)
{
    return 80 + i * 55 + Sin(Ang(i * 29)) * 30 / 256;
}

I64 FishY(I64 i)
{
    return 60 + i * 38 + Cos(Ang(i * 19)) * 20 / 256;
}

I64 TileColor(I64 e)
{
    if (e < 0)
        return 0x103A70;
    if (e < 25)
        return 0x2E8B4A;
    if (e < 55)
        return 0x1E6B3A;
    if (e < 85)
        return 0x777777;
    return 0xE8F0FF;
}

U0 InitGame()
{
    PX = 320 * 16;
    PY = 240 * 16;
    Heading = 0;
    Alt = Elevation(320, 240) + 60;
    Agl = 60;
    Caught = 0;
    FishCnt = 0;
    Ticks = 0;
    Won = 0;
    Running = 1;
}

U0 DrawWorld()
{
    I64 bx = PX / 16;
    I64 by = PY / 16;
    I64 tx;
    I64 ty = 0;
    I64 wx;
    I64 wy;
    I64 e;
    I64 col;
    while (ty < 12)
    {
        tx = 0;
        while (tx < 20)
        {
            wx = bx + (tx - 10) * 32 + 16;
            wy = by + (ty - 6) * 32 + 16;
            e = Elevation(wx, wy);
            col = TileColor(e);
            if (e >= Alt - 8)
                col = 0xB02020;
            GrRect(tx * 32, 84 + ty * 32, 32, 32, col);
            tx = tx + 1;
        }
        ty = ty + 1;
    }
}

U0 DrawFish()
{
    I64 i = 0;
    I64 dx;
    I64 dy;
    I64 sx;
    I64 sy;
    I64 bx = PX / 16;
    I64 by = PY / 16;
    while (i < 10)
    {
        if (((Caught >> i) & 1) == 0)
        {
            dx = FishX(i) - bx;
            dy = FishY(i) - by;
            sx = 320 + dx;
            sy = 276 + dy;
            if (sx > 8)
            {
                if (sx < 632)
                {
                    if (sy > 90)
                    {
                        if (sy < 474)
                        {
                            GrCircle(sx, sy, 7, 0xFFCC33);
                            GrCircle(sx, sy, 3, 0xFFCC33);
                            GrLine(sx - 14, sy - 5, sx - 7, sy, 0xFFCC33);
                            GrLine(sx - 14, sy + 5, sx - 7, sy, 0xFFCC33);
                        }
                    }
                }
            }
        }
        i = i + 1;
    }
}

U0 DrawBird()
{
    I64 nx = 320 + Cos(Heading) * 16 / 256;
    I64 ny = 276 + Sin(Heading) * 16 / 256;
    I64 lx = 320 + Cos(Ang(Heading + 140)) * 13 / 256;
    I64 ly = 276 + Sin(Ang(Heading + 140)) * 13 / 256;
    I64 rx = 320 + Cos(Ang(Heading - 140)) * 13 / 256;
    I64 ry = 276 + Sin(Ang(Heading - 140)) * 13 / 256;
    GrTri(nx, ny, lx, ly, rx, ry, 0xFF3010);
    GrCircle(320, 276, 3, 0xFFFFFF);
}

U0 DrawHUD()
{
    GrRect(0, 0, 640, 80, 0x0A1020);
    GrPrint(10, 10, 0xFFFFFF, "Fish:");
    GrInt(60, 10, 0xFFFFFF, FishCnt);
    GrPrint(100, 10, 0xFFFFFF, "Time:");
    GrInt(150, 10, 0xFFFFFF, Ticks / 25);
    GrPrint(200, 10, 0xFFFFFF, "Best:");
    if (BestTicks < 99999)
        GrInt(250, 10, 0xFFFFFF, BestTicks / 25);
    GrPrint(320, 10, 0xFFFFFF, "Altitude:");
    GrInt(400, 10, 0xFFFFFF, Alt);
    GrPrint(450, 10, 0xFFFFFF, "Above ground:");
    GrInt(550, 10, 0xFFFFFF, Agl);
    GrPrint(10, 40, 0xFFFFFF, "Up/Down altitude  Left/Right turn  Esc quit");
    if (Agl < 25)
        GrPrint(10, 58, 0xFFCC33, "LOW - snatch the fish now!");
}

U0 HandleInput()
{
    Key = PollKey();
    if (Key == 259)
        Alt = Alt + 4;
    if (Key == 260)
        Alt = Alt - 4;
    if (Key == 261)
        Heading = Ang(Heading - 9);
    if (Key == 262)
        Heading = Ang(Heading + 9);
    if (Key == 255)
        Running = 0;
}

U0 Update()
{
    I64 i = 0;
    I64 dx;
    I64 dy;
    PX = PX + Cos(Heading) * 3 / 16;
    PY = PY + Sin(Heading) * 3 / 16;
    PX = Clamp(PX, 0, 639 * 16);
    PY = Clamp(PY, 0, 479 * 16);
    Alt = Clamp(Alt, 5, 220);
    Ticks = Ticks + 1;
    Ground = Elevation(PX / 16, PY / 16);
    Agl = Alt - Ground;
    if (Agl < 3)
    {
        Running = 0;
        return;
    }
    if (Agl < 25)
    {
        while (i < 10)
        {
            if (((Caught >> i) & 1) == 0)
            {
                dx = FishX(i) - PX / 16;
                dy = FishY(i) - PY / 16;
                if (Abs(dx) < 20)
                {
                    if (Abs(dy) < 20)
                    {
                        Caught = Caught | (1 << i);
                        FishCnt = FishCnt + 1;
                    }
                }
            }
            i = i + 1;
        }
    }
    if (FishCnt >= 10)
    {
        Running = 0;
        Won = 1;
        if (Ticks < BestTicks)
            BestTicks = Ticks;
    }
}

I64 WaitEnter()
{
    I64 k;
    while (1)
    {
        k = PollKey();
        if (k == 256)
            return 1;
        if (k == 255)
            return 0;
        Sleep(20);
    }
    return 0;
}

U0 Title()
{
    Cls();
    GrPrint(270, 120, 0xFFCC33, "TALONS");
    GrPrint(190, 170, 0xFFFFFF, "Catch 10 fish from the air");
    GrPrint(190, 195, 0xFFFFFF, "Up/Down: altitude   Left/Right: turn");
    GrPrint(190, 220, 0xFFFFFF, "Fly low (above ground < 25) over a fish");
    GrPrint(190, 245, 0xFFFFFF, "Red ground is too high - do not crash!");
    GrPrint(190, 290, 0xFFFFFF, "Enter: fly   Esc: exit");
    Flush();
}

U0 EndScreen()
{
    Cls();
    if (Won == 1)
    {
        GrPrint(240, 180, 0xFFCC33, "ALL FISH CAUGHT");
        GrPrint(240, 210, 0xFFFFFF, "Time:");
        GrInt(300, 210, 0xFFFFFF, Ticks / 25);
        GrPrint(240, 235, 0xFFFFFF, "Best:");
        GrInt(300, 235, 0xFFFFFF, BestTicks / 25);
    }
    else
    {
        GrPrint(270, 180, 0xFF3010, "CRASHED");
        GrPrint(240, 210, 0xFFFFFF, "Fish caught:");
        GrInt(350, 210, 0xFFFFFF, FishCnt);
    }
    GrPrint(210, 280, 0xFFFFFF, "Enter: fly again   Esc: exit");
    Flush();
}

U0 Frame()
{
    HandleInput();
    Update();
    if (Running == 1)
    {
        DrawWorld();
        DrawFish();
        DrawBird();
        DrawHUD();
        Flush();
    }
    Sleep(40);
}

U0 main()
{
    BestTicks = 99999;
    InitGame();
    Title();
    if (WaitEnter() == 0)
    {
        Cls();
        return;
    }
    while (1)
    {
        InitGame();
        Cls();
        while (Running == 1)
            Frame();
        EndScreen();
        if (WaitEnter() == 0)
        {
            Cls();
            return;
        }
    }
}
main;
