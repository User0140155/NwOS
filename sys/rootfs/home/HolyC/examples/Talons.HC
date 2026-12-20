F64 BirdW;
F64 BirdY;
F64 BirdH;
F64 BirdAlt;
F64 BirdSpeed;
F64 BirdRoll;
F64 GameTime;
F64 BestTime;
I64 FishCount;
I64 Running;
I64 Won;
I64 Key;

F64 Wrap(F64 v, F64 m)
{
    while (v < 0)
        v = v + m;
    while (v >= m)
        v = v - m;
    return v;
}

I64 Elevation(F64 x, F64 y)
{
    F64 e = 0;
    e = e + Sin(x * 0.7 + y * 0.3) * 42;
    e = e + Cos(y * 0.5 - x * 0.2) * 34;
    e = e + Sin((x + y) * 0.13) * 66;
    e = e + Cos((x - y) * 0.21) * 18;
    return ToI64(e);
}

I64 TerrainColor(I64 e)
{
    if (e < 10)
        return 0x103A70;
    if (e < 35)
        return 0x1E6B3A;
    if (e < 70)
        return 0x777777;
    return 0xE8F0FF;
}

F64 FishX(I64 i)
{
    return Wrap(80 + i * 57 + Sin(i * 29) * 35, 640);
}

F64 FishY(I64 i)
{
    return Wrap(80 + i * 43 + Cos(i * 19) * 25, 480);
}

U0 InitGame()
{
    BirdW = 320;
    BirdY = 240;
    BirdH = 0;
    BirdAlt = 80;
    BirdSpeed = 2.5;
    BirdRoll = 0;
    GameTime = 0;
    FishCount = 0;
    Won = 0;
    Running = 1;
}

U0 DrawWorld()
{
    I64 sy = 80;
    F64 band;
    F64 wx;
    F64 wy;
    I64 e;
    I64 col;
    Cls();
    GrRect(0, 0, 640, 80, 0x0A1020);
    while (sy < 480)
    {
        band = (sy - 80) / 20;
        wx = BirdW + (band - 0.5) * 90 * Cos(BirdH);
        wy = BirdY + (band - 0.5) * 90 * Sin(BirdH);
        e = Elevation(wx, wy);
        col = TerrainColor(e);
        GrRect(0, sy, 640, 20, col);
        if (e > 50)
            GrLine(0, sy, 640, sy, 0x202020);
        sy = sy + 20;
    }
}

U0 DrawFish()
{
    I64 i;
    F64 dx;
    F64 dy;
    I64 sx;
    I64 sy;
    if (FishCount >= 10)
        return;
    i = FishCount;
    while (i < 10)
    {
        dx = FishX(i) - BirdW;
        dy = FishY(i) - BirdY;
        while (dx > 320)
            dx = dx - 640;
        while (dx < -320)
            dx = dx + 640;
        while (dy > 240)
            dy = dy - 480;
        while (dy < -240)
            dy = dy + 480;
        sx = ToI64(320 + dx);
        sy = ToI64(240 + dy);
        if (sx > 10)
        {
            if (sx < 630)
            {
                if (sy > 80)
                {
                    if (sy < 470)
                    {
                        GrCircle(sx, sy, 6, 0xFFCC33);
                        GrLine(sx - 12, sy, sx - 5, sy - 3, 0xFFCC33);
                        GrLine(sx - 12, sy, sx - 5, sy + 3, 0xFFCC33);
                    }
                }
            }
        }
        i = i + 1;
    }
}

U0 DrawBird()
{
    I64 c = 0xFF3010;
    GrTri(320, 228, 310, 248, 330, 248, c);
    GrLine(310, 248, 320, 256, c);
    GrLine(330, 248, 320, 256, c);
    GrCircle(320, 240, 3, 0xFFFFFF);
}

U0 DrawHUD()
{
    GrPrint(10, 10, 15, "Fish:");
    GrInt(50, 10, 15, FishCount);
    GrPrint(90, 10, 15, "Time:");
    GrInt(140, 10, 15, ToI64(GameTime));
    GrPrint(200, 10, 15, "Best:");
    GrInt(250, 10, 15, ToI64(BestTime));
    GrPrint(320, 10, 15, "Alt:");
    GrInt(360, 10, 15, ToI64(BirdAlt));
    GrPrint(420, 10, 15, "Up/Down alt  Left/Right turn  Esc quit");
}

U0 HandleInput()
{
    Key = PollKey();
    if (Key == 259)
        BirdAlt = BirdAlt + 3;
    if (Key == 260)
        BirdAlt = BirdAlt - 3;
    if (Key == 261)
        BirdRoll = BirdRoll - 8;
    if (Key == 262)
        BirdRoll = BirdRoll + 8;
    if (Key == 255)
        Running = 0;
}

U0 Update()
{
    F64 ground;
    F64 dx;
    F64 dy;
    BirdH = Wrap(BirdH + BirdRoll * 0.35, 360);
    BirdRoll = BirdRoll * 0.94;
    BirdW = Wrap(BirdW + Cos(BirdH) * BirdSpeed, 640);
    BirdY = Wrap(BirdY + Sin(BirdH) * BirdSpeed, 480);
    BirdAlt = Clamp(BirdAlt, 5, 150);
    GameTime = GameTime + 0.05;
    ground = Elevation(BirdW, BirdY);
    if (FishCount < 10)
    {
        dx = FishX(FishCount) - BirdW;
        dy = FishY(FishCount) - BirdY;
        while (dx > 320)
            dx = dx - 640;
        while (dx < -320)
            dx = dx + 640;
        while (dy > 240)
            dy = dy - 480;
        while (dy < -240)
            dy = dy + 480;
        if (Abs(dx) < 14)
        {
            if (Abs(dy) < 14)
            {
                if (BirdAlt < 28)
                {
                    if (ground < 20)
                        FishCount = FishCount + 1;
                }
            }
        }
    }
    if (ground >= BirdAlt)
        Running = 0;
    if (FishCount >= 10)
    {
        Running = 0;
        Won = 1;
        if (GameTime < BestTime)
            BestTime = GameTime;
    }
}

U0 Title()
{
    Cls();
    GrPrint(220, 150, 0xFFCC33, "TALONS");
    GrPrint(170, 200, 15, "Catch 10 fish from the air");
    GrPrint(170, 225, 15, "Up/Down: altitude  Left/Right: turn");
    GrPrint(170, 250, 15, "Enter: fly  Esc: exit");
    Flush();
    while (Running == 0)
    {
        Key = PollKey();
        if (Key == 256)
            Running = 1;
        if (Key == 255)
            return;
        Sleep(20);
    }
}

U0 EndScreen()
{
    Cls();
    if (Won == 1)
    {
        GrPrint(200, 180, 0xFFCC33, "ALL FISH CAUGHT");
        GrPrint(220, 210, 15, "Best time:");
        GrInt(310, 210, 15, ToI64(BestTime));
    }
    else
    {
        GrPrint(220, 180, 0xFF3010, "CRASHED");
        GrPrint(200, 210, 15, "Fish caught:");
        GrInt(295, 210, 15, FishCount);
    }
    GrPrint(180, 250, 15, "Enter: fly again  Esc: exit");
    Flush();
    while (Running == 0)
    {
        Key = PollKey();
        if (Key == 256)
            InitGame();
        if (Key == 255)
            return;
        Sleep(20);
    }
}

U0 main()
{
    BestTime = 9999;
    Running = 0;
    Title();
    if (Running == 0)
        return;
    while (Running == 1)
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
    while (Running == 0)
    {
        EndScreen();
        if (Running == 0)
            return;
        while (Running == 1)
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
    }
}
main;
