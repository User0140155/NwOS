// CastleFrankenstein: the 3D view, texts and the small map.

U0 DrawChest(I64 x, I64 y)
{
    BX = x;
    BY = y;
    BC = 256;
    BS = 0;
    BFront = WOOD;
    BSide = WOOD;
    Box(-24, 24, -15, 15, 0, 22);
    BFront = GOLD;
    BSide = GOLD;
    Box(-18, 18, -11, 11, 22, 30);
}

U0 DrawScene()
{
    I64 i = 0;
    Camera3D(PX / 16, PY / 16, EYE, Ang / 16, 0, 0);
    Clear3D(SKY);
    DrawMesh();
    while (i < CHESTS)
    {
        if (ChestOn[i] == 1)
            DrawChest(ChestX[i], ChestY[i]);
        i = i + 1;
    }
    DrawMonsters(PX / 16, PY / 16);
    Show3D();
}

// seconds with two digits after the point
U0 PrintSecs(I64 x, I64 y, I64 ms)
{
    I64 sec = ms / 1000;
    I64 part = ms / 10 % 100;
    I64 w = 8;
    I64 n = sec;
    while (n >= 10)
    {
        n = n / 10;
        w = w + 8;
    }
    GrInt(x, y, GREEN, sec);
    GrPrint(x + w, y, GREEN, ".");
    if (part < 10)
    {
        GrPrint(x + w + 8, y, GREEN, "0");
        GrInt(x + w + 16, y, GREEN, part);
    }
    else
        GrInt(x + w + 8, y, GREEN, part);
}

U0 Cross()
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    GrLine(x - 9, y, x + 9, y, GREEN);
    GrLine(x, y - 9, x, y + 9, GREEN);
    if (Now < FlashEnd)
    {
        GrLine(x - 40, GrHeight() - 1, x - 3, y + 6, YELLOW);
        GrLine(x + 40, GrHeight() - 1, x + 3, y + 6, YELLOW);
        GrRect(x - 4, y - 4, 9, 9, YELLOW);
    }
}

U0 MapDot(I64 x, I64 y, I64 color)
{
    GrRect(GrWidth() - 148 + x * 6 / CELL - 2, GrHeight() - 4 - y * 6 / CELL - 2, 4, 4, color);
}

U0 MiniMap()
{
    I64 left = GrWidth() - 148;
    I64 cy = 0;
    I64 cx;
    I64 from;
    I64 i;
    GrRect(left - 4, GrHeight() - 152, 152, 152, BLACK);
    while (cy < SIZE)
    {
        cx = 0;
        while (cx < SIZE)
        {
            if (IsOpen(cx, cy) == 1)
            {
                from = cx;
                while (IsOpen(cx, cy) == 1)
                    cx = cx + 1;
                GrRect(left + from * 6, GrHeight() - 10 - cy * 6, (cx - from) * 6, 6, 0x555555);
            }
            cx = cx + 1;
        }
        cy = cy + 1;
    }
    GrRect(left + 74, GrHeight() - 148, 2, 144, 0x0000AA);
    i = 0;
    while (i < TREES)
    {
        MapDot(TreeX[i], TreeY[i], 0x00AA00);
        i = i + 1;
    }
    i = 0;
    while (i < CHESTS)
    {
        if (ChestOn[i] == 1)
            MapDot(ChestX[i], ChestY[i], YELLOW);
        i = i + 1;
    }
    i = 0;
    while (i < MONSTERS)
    {
        if (MHP[i] > 0)
            MapDot(MX[i] / 16, MY[i] / 16, PINK);
        i = i + 1;
    }
    MapDot(PX / 16, PY / 16, CYAN);
    cx = left + PX / 16 * 6 / CELL;
    cy = GrHeight() - 4 - PY / 16 * 6 / CELL;
    GrLine(cx, cy, cx + COSINE(Ang / 16) * 10 / 256, cy - SINE(Ang / 16) * 10 / 256, CYAN);
}

U0 DrawHUD()
{
    I64 w = GrWidth();
    I64 h = GrHeight();
    GrRect(0, 0, w, 20, BLACK);
    GrPrint(4, 6, GREEN, "Enemy:");
    GrInt(52, 6, GREEN, Alive);
    GrPrint(84, 6, GREEN, "Time:");
    PrintSecs(124, 6, Elapsed);
    GrPrint(196, 6, GREEN, "Best:");
    PrintSecs(236, 6, BestMs);
    GrPrint(324, 6, GREEN, "Health:");
    GrInt(380, 6, GREEN, Health);
    Cross();
    MiniMap();
    if (Now < PainEnd)
    {
        GrRect(0, 20, w, 10, RED);
        GrRect(0, h - 10, w, 10, RED);
        GrRect(0, 20, 10, h - 20, RED);
        GrRect(w - 10, 20, 10, h - 20, RED);
    }
}

// a message box over the frozen view; 1 = play, 0 = leave
I64 Dialog(I64 kind)
{
    I64 x = GrWidth() / 2;
    I64 y = GrHeight() / 2;
    I64 k;
    FlashEnd = 0;               // no gunfire or red frame behind the box
    PainEnd = 0;
    DrawScene();
    DrawHUD();
    GrRect(x - 200, y - 110, 400, 220, 0x0000AA);
    if (kind == 0)
    {
        GrPrint(x - 72, y - 90, YELLOW, "CASTLE FRANKENSTEIN");
        GrPrint(x - 180, y - 50, WHITE, "Destroy all 10 monsters as fast as you can.");
        GrPrint(x - 180, y - 20, WHITE, "Up/Down, W/S    walk");
        GrPrint(x - 180, y - 2, WHITE, "Left/Right      turn");
        GrPrint(x - 180, y + 16, WHITE, "A/D             step aside");
        GrPrint(x - 180, y + 34, WHITE, "Space           shoot");
        GrPrint(x - 180, y + 52, WHITE, "Gold chests give health back");
    }
    else
    {
        if (Won == 1)
        {
            GrPrint(x - 56, y - 70, YELLOW, "THE CASTLE IS YOURS");
            GrPrint(x - 72, y - 30, WHITE, "Time:");
            PrintSecs(x - 24, y - 30, Elapsed);
            GrPrint(x - 72, y - 8, WHITE, "Best:");
            PrintSecs(x - 24, y - 8, BestMs);
        }
        else
        {
            GrPrint(x - 32, y - 70, PINK, "YOU DIED");
            GrPrint(x - 72, y - 20, WHITE, "Monsters left:");
            GrInt(x + 48, y - 20, YELLOW, Alive);
        }
    }
    GrPrint(x - 108, y + 84, GREEN, "Enter - play    Esc - exit");
    Flush();
    Sleep(400);
    k = PollKey();
    while (k != 0)              // forget keys pressed during the game
        k = PollKey();
    while (1)
    {
        k = PollKey();
        if (k == KEY_ENTER)
            return 1;
        if (k == KEY_ESC)
            return 0;
        Sleep(15);
    }
    return 0;
}
